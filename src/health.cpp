// The game's values are changed only while its function runs, so nothing of ours is left in them.
#include "health.h"

#include "fcse_api.h"
#include "tally.h"
#include "verbose.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace SkillTree::Health {

namespace {
    using ModifierFn = void(__fastcall*)(void* counters, void* unused, const void* stim, float* damage);
    using UpdateFn = void(__fastcall*)(uint8_t* counters, void* unused, float seconds);
    using HealFn = void(__fastcall*)(uint8_t* counters, void* unused);
    using MalariaFn = void(__fastcall*)(uint8_t* counters, void* unused, float seconds);
    using LandingFn = uintptr_t(__fastcall*)(void* counters, void* unused, const float* speed, uint32_t forced);

    // CFCXCountersComponentPlayer: ApplyDamageModifierFromStim, UpdateHealth, ProcessHeal; its single-player
    // child: the update of malaria; and
    // CFCXCountersComponent: ApplyLandingDamage, which deals its stim before it returns.
    FCSE::Relocation<ModifierFn> g_modifierSite{FCSE::Uplay(0x006A0920)};
    FCSE::Relocation<UpdateFn> g_updateSite{FCSE::Uplay(0x006A0E40)};
    FCSE::Relocation<HealFn> g_healSite{FCSE::Uplay(0x006A00E0)};
    FCSE::Relocation<LandingFn> g_landingSite{FCSE::Uplay(0x007111E0)};
    FCSE::Relocation<MalariaFn> g_malariaSite{FCSE::Uplay(0x006A9130)};
    ModifierFn g_modifier = nullptr;
    MalariaFn g_malaria = nullptr;
    UpdateFn g_update = nullptr;
    HealFn g_heal = nullptr;
    LandingFn g_landing = nullptr;

    // Of the same component: the stamina counter, one bar's worth of health, and from gamemodesconfig.xml
    // HealthRegenDelay and CriticalRegenHealthBars.
    constexpr ptrdiff_t kHealth = 0x44;
    constexpr ptrdiff_t kStaminaCounter = 0x64;
    constexpr ptrdiff_t kBar = 0x6C;
    constexpr ptrdiff_t kRegenDelay = 0x74;
    constexpr ptrdiff_t kSurgeryBars = 0x84;
    constexpr float kUsualBars = 5.0f;
    // The attack under way, 0 for none; the seconds since the last one, which bring on the next.
    constexpr ptrdiff_t kMalariaState = 0xE8;
    constexpr ptrdiff_t kSinceAttack = 0xF4;
    constexpr ptrdiff_t kFirstAttackAfter = 0x104;
    constexpr ptrdiff_t kNextAttackAfter = 0x10C;
    constexpr uint64_t kMalariaLogEveryMs = 60'000;

    constexpr uint32_t kExplosion = 0x7197611C;  // the CRC-32 of "explosion"
    constexpr uint32_t kGeneric = 0x59F2984F;    // and of "Generic", which the game sets counters with

    constexpr uint64_t kSecondWindEveryMs = 600'000;
    // Or the fire or the burst that would have killed goes on to.
    constexpr uint64_t kSecondWindGuardMs = 2'000;

    constexpr uint64_t kBurnLogEveryMs = 1'000;
    constexpr uint64_t kFuryMs = 2'000;


    // The game thread's own from here on.
    Effects g_effects;
    void* g_counters = nullptr;  // the player's, as of this frame's health update
    bool g_falling = false;
    bool g_saved = false;
    uint64_t g_secondWindAt = 0;
    uint64_t g_guardedUntil = 0;
    uint64_t g_furyUntil = 0;
    uint64_t g_hitAt = 0;

    float BarOf(const void* counters, float most) {
        const float bar = Engine::Read<float>(counters, kBar);
        return bar > 0.0f && bar <= most ? bar : most / kUsualBars;
    }

    void __fastcall ModifierDetour(void* counters, void* unused, const void* stim, float* damage) {
        g_modifier(counters, unused, stim, damage);
        const int type = Engine::StimType(stim);
        const uint32_t detail = Engine::StimDetail(stim);
        const void* pawn = Engine::PawnOf(Engine::EntityOf(counters));
        const bool moves = !g_falling && Engine::RunsOrSlides(pawn);
        const bool furious = !g_falling && g_effects.fury < 1.0f && GetTickCount64() < g_furyUntil;
        float share = g_effects.damage;
        if (g_falling) {
            share *= g_effects.fall;
        } else {
            if (type == Engine::kBurn) {
                share *= g_effects.burn;
            } else if (type == Engine::kCrush && detail == kExplosion) {
                share *= g_effects.blast;
            }
            if (moves) {
                share *= g_effects.moving;
            }
            if (furious) {
                share *= g_effects.fury;
            }
        }
        if (*damage > 0.0f) {
            g_hitAt = GetTickCount64();
            const auto count = [](bool applies, float part, int skill) {
                if (applies && part < 1.0f) {
                    Tally::Worked(skill);
                }
            };
            count(true, g_effects.damage, kVitality);
            count(g_falling, g_effects.fall, kLanding);
            count(!g_falling && type == Engine::kBurn, g_effects.burn, kFireproof);
            count(!g_falling && type == Engine::kCrush && detail == kExplosion, g_effects.blast, kBlastproof);
            count(moves, g_effects.moving, kMovingTarget);
            count(furious, g_effects.fury, kFury);
        }
        if (*damage > 0.0f && g_verbose) {
            // Fire hits every frame.
            static uint64_t burntAt = 0;
            const uint64_t now = GetTickCount64();
            if (type != Engine::kBurn || now - burntAt > kBurnLogEveryMs) {
                const void* health = Engine::Read<const void*>(counters, kHealth);
                FCSE::Logf("player hit: %.2f, %.2f after skills, health %.0f of %.0f, type %d, detail %08X%s%s%s", *damage,
                           *damage * share, health != nullptr ? Engine::CounterValue(health) : 0.0f,
                           health != nullptr ? Engine::CounterMax(health) : 0.0f, type, detail, g_falling ? ", fall" : "",
                           !moves ? "" : Engine::Slides(pawn) ? ", sliding" : ", sprinting", furious ? ", fury" : "");
                burntAt = type == Engine::kBurn ? now : burntAt;
            }
        }
        *damage *= share;
    }

    uintptr_t __fastcall LandingDetour(void* counters, void* unused, const float* speed, uint32_t forced) {
        const bool outer = std::exchange(g_falling, true);
        const uintptr_t result = g_landing(counters, unused, speed, forced);
        g_falling = outer;
        return result;
    }

    void __fastcall UpdateDetour(uint8_t* counters, void* unused, float seconds) {
        g_counters = counters;
        if (seconds <= 0.0f) {
            return;  // 0 / 0 in the refill would make the health not a number
        }
        auto& delay = *reinterpret_cast<float*>(counters + kRegenDelay);
        const float before = delay;
        delay = before * g_effects.regenDelay;
        const void* health = Engine::Read<const void*>(counters, kHealth);
        const float had = health != nullptr ? Engine::CounterValue(health) : 0.0f;
        g_update(counters, unused, seconds);
        delay = before;
        // Refilling when the game alone would still have waited.
        if (health != nullptr && g_effects.regenDelay < 1.0f && Engine::CounterValue(health) > had &&
            static_cast<float>(GetTickCount64() - g_hitAt) < before * 1000.0f) {
            Tally::Worked(kRecovery);
        }
    }

    void __fastcall MalariaDetour(uint8_t* counters, void* unused, float seconds) {
        auto& since = *reinterpret_cast<float*>(counters + kSinceAttack);
        const int state = Engine::Read<int>(counters, kMalariaState);
        const float before = since;
        g_malaria(counters, unused, seconds);
        // Only the wait between attacks, and only while it goes on.
        if (state == 0 && Engine::Read<int>(counters, kMalariaState) == 0 && since > before) {
            since = before + (since - before) * g_effects.malaria;
            if (g_effects.malaria < 1.0f) {
                Tally::Worked(kImmunity);
            }
        }
        static uint64_t toldAt = 0;
        static int toldState = 0;
        const int now = Engine::Read<int>(counters, kMalariaState);
        if (const uint64_t time = GetTickCount64(); g_verbose && (now != toldState || time - toldAt > kMalariaLogEveryMs)) {
            toldAt = time;
            toldState = now;
            FCSE::Logf("malaria: state %d, %.1f s since the last attack, first after %.0f s, next after %.0f s, pace %.2f",
                       now, since, Engine::Read<float>(counters, kFirstAttackAfter),
                       Engine::Read<float>(counters, kNextAttackAfter), g_effects.malaria);
        }
    }

    void __fastcall HealDetour(uint8_t* counters, void* unused) {
        auto& bars = *reinterpret_cast<float*>(counters + kSurgeryBars);
        const float before = bars;
        bars = before + g_effects.surgeryBars;
        const void* health = Engine::Read<const void*>(counters, kHealth);
        const float had = health != nullptr ? Engine::CounterValue(health) : 0.0f;
        g_heal(counters, unused);
        bars = before;
        if (health == nullptr) {
            return;
        }
        const float has = Engine::CounterValue(health);
        if (g_verbose && has != had) {
            FCSE::Logf("healed: health %.0f to %.0f of %.0f, surgery leaves %.0f bars, %.0f by skill", had, has,
                       Engine::CounterMax(health), before + g_effects.surgeryBars, g_effects.surgeryBars);
        }
        // A syringe fills it all; surgery does not.
        if (g_effects.surgeryBars > 0.0f && has > had && has < 0.95f * Engine::CounterMax(health)) {
            Tally::Worked(kSurgeon);
        }
    }

    template <class Fn>
    void Hook(const char* skill, const FCSE::Relocation<Fn>& site, Fn detour, Fn* original) {
        if (!site || !FCSE::ApiPointer()->Hook(reinterpret_cast<void*>(site.address()),
                                               reinterpret_cast<void*>(detour),
                                               reinterpret_cast<void**>(original))) {
            FCSE::Logf("skill '%s' has no effect on this build", skill);
        }
    }

    void Raise(int skill, const char* what, void* counter, float value, Engine::SetCounterFn set) {
        const float to = std::min(value, Engine::CounterMax(counter));
        const float from = Engine::CounterValue(counter);
        if (to > from) {
            if (g_verbose) {
                FCSE::Logf("%s for a kill: %.1f to %.1f of %.1f", what, from, to, Engine::CounterMax(counter));
            }
            static const uint32_t tag = kGeneric;
            set(counter, nullptr, to, 0xFFFFFFFF, 0xFFFFFFFF, &tag);
            Tally::Worked(skill);
        }
    }
}

void Install() {
    Hook("vitality", g_modifierSite, &ModifierDetour, &g_modifier);
    Hook("recovery", g_updateSite, &UpdateDetour, &g_update);
    Hook("surgeon", g_healSite, &HealDetour, &g_heal);
    Hook("immunity", g_malariaSite, &MalariaDetour, &g_malaria);
    Hook("landing", g_landingSite, &LandingDetour, &g_landing);
}

bool SafeToStopTime() { return g_update != nullptr; }

void Apply(const Effects& effects) { g_effects = effects; }

bool Adjust(void* player, const void* counter, float& value) {
    const void* owner = Engine::OwnerOf(counter);
    if (player == nullptr || owner == nullptr || Engine::EntityOf(owner) != player) {
        return true;
    }
    const float now = Engine::CounterValue(counter);
    const float most = Engine::CounterMax(counter);
    if (now > most) {
        return true;  // its most has just been lowered
    }
    if (Engine::Read<const void*>(owner, kHealth) == counter) {
        if (value >= now) {
            return true;
        }
        const uint64_t time = GetTickCount64();
        if (time < g_guardedUntil) {
            return false;  // falls, bleeding and whatever else is not a hit
        }
        if (value <= 0.0f && g_effects.secondWind && time >= g_secondWindAt) {
            value = BarOf(owner, most);
            g_secondWindAt = time + kSecondWindEveryMs;
            g_guardedUntil = time + kSecondWindGuardMs;
            g_saved = true;
            Tally::Worked(kSecondWind);
        }
    } else if (Engine::Read<const void*>(owner, kStaminaCounter) == counter) {
        // The last of it goes as the game has it, or a share of ever less would never come to 0.
        if (value < now && now > 0.01f * most) {
            value = now + (value - now) * g_effects.staminaDrain;
            if (g_effects.staminaDrain < 1.0f) {
                Tally::Worked(kStamina);
            }
        } else if (value > now) {
            if (g_effects.staminaGain > 1.0f && now < most) {
                Tally::Worked(kRest);
            }
            value = std::min(now + (value - now) * g_effects.staminaGain, std::max(value, most));
        }
    }
    return true;
}

bool TookSecondWind() { return std::exchange(g_saved, false); }

void OnKill(void* player, Engine::SetCounterFn set, bool headshot, bool machete) {
    if (set == nullptr || g_counters == nullptr || Engine::EntityOf(g_counters) != player) {
        return;
    }
    if (void* stamina = Engine::Read<void*>(g_counters, kStaminaCounter); stamina != nullptr && g_effects.killStamina > 0.0f) {
        Raise(kAdrenaline, "stamina", stamina, Engine::CounterValue(stamina) + g_effects.killStamina * Engine::CounterMax(stamina), set);
    }
    void* health = Engine::Read<void*>(g_counters, kHealth);
    if (health == nullptr || Engine::CounterValue(health) <= 0.0f) {
        return;
    }
    const float most = Engine::CounterMax(health);
    const float bar = BarOf(g_counters, most);
    if (machete) {
        g_furyUntil = GetTickCount64() + kFuryMs;
    }
    if (headshot && g_effects.headshotRefill > 0.0f) {
        Raise(kColdBlood, "health", health, RefillBar(Engine::CounterValue(health), bar, most, g_effects.headshotRefill), set);
    }
    if (machete && g_effects.macheteBars > 0) {
        Raise(kButcher, "health", health, Engine::CounterValue(health) + bar * static_cast<float>(g_effects.macheteBars), set);
    }
}

void Forget() {
    g_counters = nullptr;
    g_saved = false;
    g_secondWindAt = g_guardedUntil = g_furyUntil = g_hitAt = 0;
}

}
