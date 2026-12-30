#include "alarm.h"

#include "engine.h"
#include "fcse_api.h"
#include "orders.h"
#include "verbose.h"

#include <windows.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>

namespace SkillTree::Alarm {

namespace {
    using SetMoodFn = void(__fastcall*)(uint8_t* agent, void* unused, int mood, int lowered);

    // CPawnAgent::SetVisibilityValues, which every brain of a soldier calls as it takes over.
    FCSE::Relocation<SetMoodFn> g_setMoodSite{FCSE::Uplay(0x00961F40)};
    SetMoodFn g_setMood = nullptr;

    constexpr ptrdiff_t kAgentHolder = 0x04;
    constexpr ptrdiff_t kAgentFlags = 0x190;
    constexpr ptrdiff_t kAgentState = 0x274;
    // What visibility he notices something at, and makes the player out at.
    constexpr ptrdiff_t kAgentFaint = 0x868;
    constexpr ptrdiff_t kAgentClear = 0x86C;

    constexpr int kAlert = 2;
    constexpr int kCombat = 3;

    struct Soldier {
        int mood = -1;
        uint64_t lookedAt = 0;
        float distance = 0.0f;
        float visibility = 0.0f;
        bool inView = false;
        uint64_t heardAt = 0;
        int heardType = 0;
        uint32_t heardDetail = 0;
        bool heardPlayer = false;
    };

    std::mutex g_lock;
    // By the soldier's mind, which is only compared with, never followed.
    std::unordered_map<const void*, Soldier> g_soldiers;
    void* g_player = nullptr;
    uint64_t g_killedAt = 0;
    std::array<float, 3> g_killedPlace{};

    std::string Ago(uint64_t at, uint64_t now) {
        return at == 0 ? "never" : std::to_string(now - at) + " ms ago";
    }

    float FromKill(const void* entity) {
        float sum = 0.0f;
        for (int axis = 0; axis < 3; ++axis) {
            const float apart = Engine::Read<float>(entity, Engine::kEntityPosition + axis * 4) - g_killedPlace[axis];
            sum += apart * apart;
        }
        return std::sqrt(sum);
    }

    void Tell(const uint8_t* agent, void* entity, int before, const Soldier& soldier, uint64_t now) {
        char text[512];
        std::snprintf(text, sizeof text,
                      "ALARM: '%s' %d -> %d (state %d, flags %08X%08X), %.0f m from the player; looked %s: visibility %.2f "
                      "from %.0f m%s, notices above %.2f, makes out above %.2f; heard %s: type %d, detail %08X%s; "
                      "last kill %s, %.0f m from him",
                      Engine::EntityName(entity).c_str(), before, soldier.mood, Engine::Read<int>(agent, kAgentState),
                      Engine::Read<uint32_t>(agent, kAgentFlags + 4), Engine::Read<uint32_t>(agent, kAgentFlags),
                      Engine::DistanceBetween(entity, g_player), Ago(soldier.lookedAt, now).c_str(), soldier.visibility,
                      soldier.distance, soldier.inView ? " in plain view" : " out of his view", Engine::Read<float>(agent, kAgentFaint), Engine::Read<float>(agent, kAgentClear),
                      Ago(soldier.heardAt, now).c_str(), soldier.heardType, soldier.heardDetail,
                      soldier.heardPlayer ? " (the player)" : "", Ago(g_killedAt, now).c_str(),
                      g_killedAt != 0 ? FromKill(entity) : -1.0f);
        FCSE::Logf("%s", text);
        FCSE::Logf("ALARM: last sent to him: %s", Orders::LastSent(agent).c_str());
    }

    void __fastcall SetMoodDetour(uint8_t* agent, void* unused, int mood, int lowered) {
        g_setMood(agent, unused, mood, lowered);
        if (!g_verbose) {
            return;
        }
        const std::scoped_lock guard(g_lock);
        void* entity = Engine::HeldEntity(Engine::Read<const void*>(agent, kAgentHolder));
        if (g_player == nullptr || entity == nullptr || entity == g_player) {
            return;
        }
        Soldier& soldier = g_soldiers[agent];
        const int before = soldier.mood;
        soldier.mood = mood;
        if (mood != before && (mood == kAlert || mood == kCombat)) {
            Tell(agent, entity, before, soldier, GetTickCount64());
        }
    }
}

void Install() {
    if (!g_setMoodSite ||
        !FCSE::ApiPointer()->Hook(reinterpret_cast<void*>(g_setMoodSite.address()),
                                  reinterpret_cast<void*>(&SetMoodDetour), reinterpret_cast<void**>(&g_setMood))) {
        FCSE::Logf("alarms: not told of on this build");
    }
}

void Follow(void* player) {
    const std::scoped_lock guard(g_lock);
    if (player != g_player) {
        g_player = player;
        g_soldiers.clear();
        g_killedAt = 0;
    }
}

void Looked(const void* agent, float distance, float visibility, bool inView) {
    if (!g_verbose) {
        return;
    }
    const std::scoped_lock guard(g_lock);
    Soldier& soldier = g_soldiers[agent];
    soldier.lookedAt = GetTickCount64();
    soldier.distance = distance;
    soldier.visibility = visibility;
    soldier.inView = inView;
}

void Heard(const void* agent, const void* stim) {
    if (!g_verbose) {
        return;
    }
    const std::scoped_lock guard(g_lock);
    if (g_player == nullptr) {
        return;
    }
    const void* from = Engine::Instigator(stim);
    Soldier& soldier = g_soldiers[agent];
    soldier.heardAt = GetTickCount64();
    soldier.heardType = Engine::StimType(stim);
    soldier.heardDetail = Engine::StimDetail(stim);
    soldier.heardPlayer = (from != nullptr ? from : Engine::Sender(stim)) == g_player;
}

void Killed(void* entity) {
    if (!g_verbose || entity == nullptr) {
        return;
    }
    const std::scoped_lock guard(g_lock);
    g_killedAt = GetTickCount64();
    for (int axis = 0; axis < 3; ++axis) {
        g_killedPlace[axis] = Engine::Read<float>(entity, Engine::kEntityPosition + axis * 4);
    }
}

}
