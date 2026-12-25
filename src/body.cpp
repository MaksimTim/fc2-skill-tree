#include "body.h"

#include "engine.h"
#include "fcse_api.h"
#include "tally.h"
#include "verbose.h"

#include <windows.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace SkillTree::Body {

namespace {
    using WearFn = float(__fastcall*)(const uint8_t* gun, void* unused, const void* pawn);
    using MoveFn = uintptr_t(__fastcall*)(uint8_t* pawn, void* unused, const float* move, const float* turn);
    using AddTargetFn = uintptr_t(__fastcall*)(void* senses, void* unused, const void* target, void* context);
    using EvaluateFn = float(__fastcall*)(void* evaluator, void* unused, const uint8_t* context, bool* seen);

    // The pawn's step, which hands the physics its jump height; CSensorySystem::AddTargetDataToKB, and
    // CVisibilityEvaluator::Evaluate, which it calls.
    FCSE::Relocation<MoveFn> g_moveSite{FCSE::Uplay(0x000847C0)};
    FCSE::Relocation<AddTargetFn> g_addTargetSite{FCSE::Uplay(0x00A03120)};
    FCSE::Relocation<EvaluateFn> g_evaluateSite{FCSE::Uplay(0x00A1D8A0)};
    // What a shot of the pawn takes off its gun.
    FCSE::Relocation<WearFn> g_wearSite{FCSE::Uplay(0x0012FFA0)};
    WearFn g_wear = nullptr;
    MoveFn g_move = nullptr;
    AddTargetFn g_addTarget = nullptr;
    EvaluateFn g_evaluate = nullptr;

    constexpr ptrdiff_t kPawnData = 0x10;
    constexpr ptrdiff_t kJumpHeight = 0x4B0;

    constexpr ptrdiff_t kTargetAgent = 0x08;
    // CVisibilityContext: the soldier's eye, the target's place, and whether he fights or has just fought.
    constexpr ptrdiff_t kEye = 0x10;
    constexpr ptrdiff_t kTargetPosition = 0x1C;
    constexpr ptrdiff_t kFighting = 0x3E;
    constexpr ptrdiff_t kAfterFight = 0x3F;

    // Of a gun, and of its state.
    constexpr ptrdiff_t kGunState = 0x24;
    constexpr ptrdiff_t kGunCondition = 0x0C;
    constexpr ptrdiff_t kGunBest = 0x10;

    constexpr uint64_t kTellEveryMs = 3'000;

    // The game thread's own.
    Effects g_effects;
    void* g_pawn = nullptr;
    const void* g_agent = nullptr;
    bool g_looksAtPlayer = false;

    // For the log: the way the player has really made, beside the way the game and the skill asked for.
    void TellSwimming(const float* move) {
        static uint64_t since = 0;
        static LARGE_INTEGER last{};
        static float from[2];
        static float made = 0.0f;
        static float asked = 0.0f;
        static float time = 0.0f;
        const void* player = Engine::EntityOf(g_pawn);
        if (!g_verbose || player == nullptr) {
            return;
        }
        LARGE_INTEGER now;
        LARGE_INTEGER perSecond;
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&perSecond);
        const float seconds = static_cast<float>(static_cast<double>(now.QuadPart - last.QuadPart) /
                                                 static_cast<double>(perSecond.QuadPart));
        last = now;
        const float at[] = {Engine::Read<float>(player, Engine::kEntityPosition),
                            Engine::Read<float>(player, Engine::kEntityPosition + 4)};
        if (seconds < 0.5f) {  // or he has only just got into the water
            made += std::hypot(at[0] - from[0], at[1] - from[1]);
            asked += std::hypot(move[0], move[1]) * seconds;
            time += seconds;
        }
        from[0] = at[0];
        from[1] = at[1];
        if (const uint64_t ms = GetTickCount64(); ms - since > kTellEveryMs && time > 1.0f) {
            FCSE::Logf("swimming: %.2f m/s made, %.2f by the game alone, %.2f with the skill", made / time,
                       asked / time, asked / time * g_effects.swim);
            since = ms;
            made = asked = time = 0.0f;
        }
    }

    uintptr_t __fastcall MoveDetour(uint8_t* pawn, void* unused, const float* move, const float* turn) {
        if (pawn != g_pawn) {
            return g_move(pawn, unused, move, turn);
        }
        // `move` is the speed the body is to go at. Up and down stay the game's: they keep a swimmer afloat.
        float faster[3];
        if (Engine::Swims(pawn)) {
            TellSwimming(move);
            if (g_effects.swim != 1.0f) {
                faster[0] = move[0] * g_effects.swim;
                faster[1] = move[1] * g_effects.swim;
                faster[2] = move[2];
                if (std::hypot(move[0], move[1]) > 0.1f) {
                    Tally::Worked(kSwimmer);
                }
                move = faster;
            }
        }
        auto& height = *reinterpret_cast<float*>(Engine::Read<uint8_t*>(pawn, kPawnData) + kJumpHeight);
        const float before = height;
        height = before * g_effects.jump;
        if (g_effects.jump != 1.0f) {
            Tally::Worked(kJump);  // handed to the game; whether he then jumps is not seen here
        }
        if (static float told = 0.0f; g_verbose && told != height) {
            told = height;
            FCSE::Logf("jump height: %.2f instead of %.2f", height, before);
        }
        const uintptr_t result = g_move(pawn, unused, move, turn);
        height = before;
        return result;
    }

    float __fastcall WearDetour(const uint8_t* gun, void* unused, const void* pawn) {
        const float wear = g_wear(gun, unused, pawn);
        if (pawn == nullptr || pawn != g_pawn) {
            return wear;
        }
        static uint64_t toldAt = 0;
        if (const uint64_t now = GetTickCount64(); g_verbose && wear > 0.0f && now - toldAt > kTellEveryMs) {
            toldAt = now;
            const void* state = Engine::Read<const void*>(Engine::Read<const void*>(gun, 0), kGunState);
            FCSE::Logf("a shot wears the gun by %.3f, %.3f after skills; it has %.1f of %.1f left", wear,
                       wear * g_effects.wear, Engine::Read<float>(state, kGunCondition),
                       Engine::Read<float>(state, kGunBest));
        }
        if (wear > 0.0f && g_effects.wear < 1.0f) {
            Tally::Worked(kGunsmith);
        }
        return wear * g_effects.wear;
    }

    uintptr_t __fastcall AddTargetDetour(void* senses, void* unused, const void* target, void* context) {
        const bool player = g_agent != nullptr && Engine::Read<const void*>(target, kTargetAgent) == g_agent;
        const bool outer = std::exchange(g_looksAtPlayer, player);
        const uintptr_t result = g_addTarget(senses, unused, target, context);
        g_looksAtPlayer = outer;
        return result;
    }

    float __fastcall EvaluateDetour(void* evaluator, void* unused, const uint8_t* context, bool* seen) {
        const float visibility = g_evaluate(evaluator, unused, context, seen);
        if (!g_looksAtPlayer || visibility <= 0.0f || context[kFighting] != 0 || context[kAfterFight] != 0) {
            return visibility;
        }
        const auto* eye = reinterpret_cast<const float*>(context + kEye);
        const auto* at = reinterpret_cast<const float*>(context + kTargetPosition);
        const float distance = std::hypot(at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]);
        const bool crouched = Engine::Crouches(g_pawn);
        const float left = visibility * VisibilityShare(g_effects, crouched, distance);
        if (left < visibility) {
            if (g_effects.unseen > 0.0f) {
                Tally::Worked(kUnseen);
            }
            if (crouched && g_effects.unseenCrouched > 0.0f) {
                Tally::Worked(kShadow);
            }
        }
        static uint64_t toldAt = 0;
        if (const uint64_t now = GetTickCount64(); g_verbose && now - toldAt > kTellEveryMs) {
            toldAt = now;
            FCSE::Logf("looked at from %.0f m%s: visibility %.3f, %.3f after skills", distance,
                       crouched ? ", crouched" : "", visibility, left);
        }
        return left;
    }

    template <class Fn>
    bool Hook(const char* skill, const FCSE::Relocation<Fn>& site, Fn detour, Fn* original) {
        if (site && FCSE::ApiPointer()->Hook(reinterpret_cast<void*>(site.address()), reinterpret_cast<void*>(detour),
                                             reinterpret_cast<void**>(original))) {
            return true;
        }
        FCSE::Logf("skill '%s' has no effect on this build", skill);
        return false;
    }
}

void Install() {
    Hook("jump", g_moveSite, &MoveDetour, &g_move);
    Hook("gunsmith", g_wearSite, &WearDetour, &g_wear);
    if (Hook("unseen", g_evaluateSite, &EvaluateDetour, &g_evaluate)) {
        Hook("unseen", g_addTargetSite, &AddTargetDetour, &g_addTarget);
    }
}

void Apply(void* player, const Effects& effects) {
    g_effects = effects;
    g_pawn = Engine::PawnOf(player);
    g_agent = Engine::AgentOf(player);
}

}
