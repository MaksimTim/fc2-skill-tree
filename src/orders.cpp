#include "orders.h"

#include "engine.h"
#include "fcse_api.h"
#include "skills.h"
#include "tally.h"
#include "verbose.h"

#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>

namespace SkillTree::Orders {

namespace {
    using ObeyFn = bool(__fastcall*)(void* agent, void* unused, uint8_t* order);
    using FreeFn = void(__fastcall*)(void* order, void* unused);

    // The mind's answer to CEventMercCommandSetArmyMemberState. It uses up one count of the order.
    FCSE::Relocation<ObeyFn> g_obeySite{FCSE::Uplay(0x00968C40)};
    ObeyFn g_obey = nullptr;

    // His answers to CEventMercCommandCombatTarget, which sends him at the squad's target, and to
    // CEventMercCommandMacheteKill, by which he tells the squad where the player is.
    FCSE::Relocation<ObeyFn> g_attackSite{FCSE::Uplay(0x0096B6A0)};
    FCSE::Relocation<ObeyFn> g_avengeSite{FCSE::Uplay(0x009616D0)};
    ObeyFn g_attack = nullptr;
    ObeyFn g_avenge = nullptr;

    using ReportFn = bool(__fastcall*)(void* lieutenant, void* unused, uint8_t* report);

    // The lieutenant's answer to CEventMercReportMacheteKillEvent: whoever stands about near a soldier the
    // machete has struck goes for the player, whether he has noticed anything or not. It uses up a count too.
    FCSE::Relocation<ReportFn> g_reportSite{FCSE::Uplay(0x9365d0)};
    ReportFn g_report = nullptr;

    constexpr ptrdiff_t kOrderCount = 0x04;
    constexpr ptrdiff_t kOrderState = 0x10;
    constexpr ptrdiff_t kOrderTarget = 0x24;  // three floats: where the enemy is, for kFight
    constexpr int kFreeSlot = 1;

    constexpr ptrdiff_t kAgentHolder = 0x04;
    constexpr ptrdiff_t kAgentArmy = 0x26C;
    constexpr int kLastEnemyArmy = 1;  // the two factions; buddies and civilians come after
    constexpr ptrdiff_t kAgentState = 0x274;
    constexpr int kAtEase = 1;
    constexpr int kAlerted = 2;
    constexpr int kFight = 3;  // up to kLastFight, all of them fighting
    constexpr int kLastFight = 5;

    constexpr uint64_t kKnowsForMs = 10'000;
    constexpr uint64_t kOrderLastsMs = 60'000;

    void* g_player = nullptr;
    bool g_selfReliant = false;

    struct Soldier {
        uint64_t learntAt = 0;
        uint8_t* order = nullptr;  // kept from him; counted
        int state = 0;
        uint64_t orderedAt = 0;
        uint8_t* attack = nullptr;  // CombatTarget, kept from him; counted
        uint64_t attackAt = 0;
    };

    // Under the lock.
    bool Unaware(const void* agent, const Soldier& soldier, uint64_t now) {
        const bool knows = soldier.learntAt != 0 && now - soldier.learntAt <= kKnowsForMs;
        return g_selfReliant && g_player != nullptr && !knows &&
               Engine::Read<uint32_t>(agent, kAgentArmy) <= kLastEnemyArmy &&
               Engine::Read<int>(agent, kAgentState) <= kAlerted;
    }

    std::mutex g_lock;
    // By the soldier's mind, which is only followed when the game itself is at work on it.
    std::unordered_map<const void*, Soldier> g_soldiers;

    void Drop(uint8_t* order) {
        if (order != nullptr && --*reinterpret_cast<int*>(order + kOrderCount) == 0) {
            reinterpret_cast<FreeFn>(Engine::Read<const uintptr_t*>(order, 0)[kFreeSlot])(order, nullptr);
        }
    }

    void Tell(const char* what, const void* agent, int state) {
        if (!g_verbose) {
            return;
        }
        void* entity = Engine::HeldEntity(Engine::Read<const void*>(agent, kAgentHolder));
        if (entity != nullptr) {
            FCSE::Logf("ORDER %d %s: '%s', %.0f m from the player", state, what, Engine::EntityName(entity).c_str(),
                       Engine::DistanceBetween(entity, g_player));
        }
    }

    bool __fastcall ObeyDetour(void* agent, void* unused, uint8_t* order) {
        if (order == nullptr) {
            return g_obey(agent, unused, order);
        }
        int& state = *reinterpret_cast<int*>(order + kOrderState);
        const int asked = state;
        const bool toFight = asked >= kFight && asked <= kLastFight;
        const uint64_t now = GetTickCount64();
        uint8_t* old = nullptr;
        bool keep = false;
        bool first = false;
        {
            const std::scoped_lock guard(g_lock);
            Soldier& soldier = g_soldiers[agent];
            keep = toFight && Unaware(agent, soldier, now);
            if (keep || toFight || asked <= kAtEase) {
                old = std::exchange(soldier.order, nullptr);
            }
            if (keep) {
                first = old == nullptr;
                ++*reinterpret_cast<int*>(order + kOrderCount);
                soldier.order = order;
                soldier.state = asked;
                soldier.orderedAt = now;
            }
        }
        Drop(old);
        if (!keep) {
            if (toFight && Engine::Read<int>(agent, kAgentState) <= kAlerted) {
                Tell("let through", agent, asked);
            }
            return g_obey(agent, unused, order);
        }
        if (first) {
            Tell("kept back, only alerted", agent, asked);
            Tally::Worked(kSilentKill);
        }
        state = kAlerted;
        const bool result = g_obey(agent, unused, order);
        state = asked;
        return result;
    }

    bool __fastcall AttackDetour(void* agent, void* unused, uint8_t* order) {
        uint8_t* old = nullptr;
        bool keep = false;
        {
            const std::scoped_lock guard(g_lock);
            Soldier& soldier = g_soldiers[agent];
            const uint64_t now = GetTickCount64();
            keep = order != nullptr && Unaware(agent, soldier, now);
            old = std::exchange(soldier.attack, keep ? order : nullptr);  // the count passes to it
            soldier.attackAt = now;
        }
        Drop(old);
        if (keep) {
            if (old == nullptr) {
                Tell("to attack kept back", agent, 0);
                Tally::Worked(kSilentKill);
            }
            return true;
        }
        if (Engine::Read<int>(agent, kAgentState) <= kAlerted) {
            Tell("to attack let through", agent, 0);
        }
        return g_attack(agent, unused, order);
    }

    bool __fastcall AvengeDetour(void* agent, void* unused, uint8_t* order) {
        bool keep = false;
        {
            const std::scoped_lock guard(g_lock);
            keep = order != nullptr && Unaware(agent, g_soldiers[agent], GetTickCount64());
        }
        Tell(keep ? "over a machete attack dropped" : "over a machete attack let through", agent, 0);
        if (keep) {
            Drop(order);
            return true;
        }
        return g_avenge(agent, unused, order);
    }

    // For the log: what was last sent to whom, by the queue it was put in.
    using SendFn = void(__fastcall*)(void* queue, void* unused, uint8_t* event);
    FCSE::Relocation<SendFn> g_sendSite{FCSE::Uplay(0x327130)};
    SendFn g_send = nullptr;
    constexpr ptrdiff_t kEventId = 0x0C;
    constexpr ptrdiff_t kAgentQueue = 0x6C;
    constexpr size_t kMostSent = 8;
    struct Sent {
        std::array<uint32_t, kMostSent> ids{};
        std::array<uint64_t, kMostSent> at{};
        size_t next = 0;
    };
    std::mutex g_sentLock;
    std::unordered_map<const void*, Sent> g_sent;

    void __fastcall SendDetour(void* queue, void* unused, uint8_t* event) {
        if (g_verbose && event != nullptr) {
            const std::scoped_lock guard(g_sentLock);
            Sent& sent = g_sent[queue];
            sent.ids[sent.next % kMostSent] = Engine::Read<uint32_t>(event, kEventId);
            sent.at[sent.next % kMostSent] = GetTickCount64();
            ++sent.next;
        }
        g_send(queue, unused, event);
    }

    bool Hook(const FCSE::Relocation<ObeyFn>& site, ObeyFn detour, ObeyFn* original) {
        return site && FCSE::ApiPointer()->Hook(reinterpret_cast<void*>(site.address()),
                                                reinterpret_cast<void*>(detour), reinterpret_cast<void**>(original));
    }

    bool __fastcall ReportDetour(void* lieutenant, void* unused, uint8_t* report) {
        bool silent = false;
        {
            const std::scoped_lock guard(g_lock);
            silent = g_selfReliant && report != nullptr;
        }
        if (g_verbose) {
            FCSE::Logf("REPORT of a machete attack: %s", silent ? "kept from the squad" : "let through");
        }
        if (!silent) {
            return g_report(lieutenant, unused, report);
        }
        Tally::Worked(kSilentKill);
        Drop(report);
        return true;
    }
}

void Install() {
    if (!g_obeySite ||
        !FCSE::ApiPointer()->Hook(reinterpret_cast<void*>(g_obeySite.address()), reinterpret_cast<void*>(&ObeyDetour),
                                  reinterpret_cast<void**>(&g_obey))) {
        g_obey = nullptr;
        FCSE::Logf("squad orders: not available on this build");
    }
    if (!Hook(g_attackSite, &AttackDetour, &g_attack) || !Hook(g_avengeSite, &AvengeDetour, &g_avenge)) {
        FCSE::Logf("squad attacks: not available on this build");
    }
    if (!g_sendSite || !FCSE::ApiPointer()->Hook(reinterpret_cast<void*>(g_sendSite.address()),
                                                 reinterpret_cast<void*>(&SendDetour),
                                                 reinterpret_cast<void**>(&g_send))) {
        FCSE::Logf("orders sent: not told of on this build");
    }
    if (!g_reportSite || !FCSE::ApiPointer()->Hook(reinterpret_cast<void*>(g_reportSite.address()),
                                                   reinterpret_cast<void*>(&ReportDetour),
                                                   reinterpret_cast<void**>(&g_report))) {
        FCSE::Logf("silent machete: not available on this build");
    }
}

std::string LastSent(const void* agent) {
    std::string text;
    const uint64_t now = GetTickCount64();
    const std::scoped_lock guard(g_sentLock);
    const auto found = g_sent.find(Engine::Read<const void*>(agent, kAgentQueue));
    if (found == g_sent.end()) {
        return "nothing";
    }
    const Sent& sent = found->second;
    for (size_t back = 1; back <= kMostSent && back <= sent.next; ++back) {
        const size_t at = (sent.next - back) % kMostSent;
        char one[48];
        std::snprintf(one, sizeof one, "%s%08X %u ms ago", back > 1 ? ", " : "", sent.ids[at],
                      static_cast<unsigned>(now - sent.at[at]));
        text += one;
    }
    return text;
}

void Follow(void* player, bool selfReliant) {
    const std::scoped_lock guard(g_lock);
    if (player != g_player) {
        // The orders kept are left where they are: the world they came from may be gone already.
        g_soldiers.clear();
        const std::scoped_lock sentGuard(g_sentLock);
        g_sent.clear();
    }
    g_player = player;
    g_selfReliant = selfReliant;
}

void Learnt(const void* agent) {
    if (agent == nullptr) {
        return;
    }
    const std::scoped_lock guard(g_lock);
    g_soldiers[agent].learntAt = GetTickCount64();
}

void Deliver(void* agent) {
    uint8_t* attack = nullptr;
    bool stale = false;
    {
        const std::scoped_lock guard(g_lock);
        const auto found = g_soldiers.find(agent);
        if (found != g_soldiers.end() && found->second.attack != nullptr) {
            Soldier& soldier = found->second;
            stale = GetTickCount64() - soldier.attackAt > kOrderLastsMs;
            if (stale || !g_selfReliant || soldier.learntAt >= soldier.attackAt) {
                attack = std::exchange(soldier.attack, nullptr);
            }
        }
    }
    if (attack != nullptr) {
        if (stale || g_attack == nullptr) {
            Drop(attack);
        } else {
            Tell("to attack given after all", agent, 0);
            g_attack(agent, nullptr, attack);
        }
    }

    uint8_t* order = nullptr;
    int state = 0;
    {
        const std::scoped_lock guard(g_lock);
        const auto found = g_soldiers.find(agent);
        if (g_obey == nullptr || found == g_soldiers.end() || found->second.order == nullptr) {
            return;
        }
        const uint64_t now = GetTickCount64();
        Soldier& soldier = found->second;
        const bool old = now - soldier.orderedAt > kOrderLastsMs;
        if (!old && g_selfReliant && (soldier.learntAt < soldier.orderedAt || soldier.learntAt == 0)) {
            return;
        }
        order = std::exchange(soldier.order, nullptr);
        state = soldier.state;
        if (old) {
            state = 0;
        }
    }
    if (state == 0 || Engine::Read<int>(agent, kAgentState) > kAlerted) {
        Drop(order);
        return;
    }
    if (state == kFight && g_player != nullptr) {
        for (int axis = 0; axis < 3; ++axis) {
            *reinterpret_cast<float*>(order + kOrderTarget + axis * 4) =
                Engine::Read<float>(g_player, Engine::kEntityPosition + axis * 4);
        }
    }
    Tell("given after all", agent, state);
    g_obey(agent, nullptr, order);
}

}
