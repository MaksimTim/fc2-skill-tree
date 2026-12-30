#include "body.h"

#include "alarm.h"
#include "engine.h"
#include "orders.h"
#include "fcse_api.h"
#include "tally.h"
#include "verbose.h"

#include <windows.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>

namespace SkillTree::Body {

namespace {
    using WearFn = float(__fastcall*)(const uint8_t* gun, void* unused, const void* pawn);
    using MoveFn = uintptr_t(__fastcall*)(uint8_t* pawn, void* unused, const float* move, const float* turn);
    using AddTargetFn = uintptr_t(__fastcall*)(void* senses, void* unused, const void* target, void* context);
    using InConeFn = bool(__fastcall*)(const uint8_t* cone, void* unused, const float* eye, const float* view,
                                       const float* target);
    using HearFn = void(__fastcall*)(const uint8_t* processor, void* unused, const void* stim);
    using EvaluateFn = float(__fastcall*)(void* evaluator, void* unused, const uint8_t* context, bool* seen);

    // The pawn's step, which hands the physics its jump height; CSensorySystem::AddTargetDataToKB, and
    // CVisibilityEvaluator::Evaluate, which it calls.
    FCSE::Relocation<MoveFn> g_moveSite{FCSE::Uplay(0x000847C0)};
    FCSE::Relocation<AddTargetFn> g_addTargetSite{FCSE::Uplay(0x00A03120)};
    FCSE::Relocation<EvaluateFn> g_evaluateSite{FCSE::Uplay(0x00A1D8A0)};
    // Whether a target is within a cone of a soldier's view.
    FCSE::Relocation<InConeFn> g_inCone{FCSE::Uplay(0x00A02A60)};
    // CSensoryStimProcessor::ProcessStim, which every sound that reaches a soldier passes.
    FCSE::Relocation<HearFn> g_hearSite{FCSE::Uplay(0x00A25EC0)};
    HearFn g_hear = nullptr;
    // What a shot of the pawn takes off its gun.
    FCSE::Relocation<WearFn> g_wearSite{FCSE::Uplay(0x0012FFA0)};
    WearFn g_wear = nullptr;
    MoveFn g_move = nullptr;
    AddTargetFn g_addTarget = nullptr;
    EvaluateFn g_evaluate = nullptr;

    constexpr ptrdiff_t kPawnData = 0x10;
    constexpr ptrdiff_t kJumpHeight = 0x4B0;
    // The speed the player walks at. Animations move him by the same step, but hand it a speed from elsewhere.
    constexpr ptrdiff_t kWalkSpeed = 0x2D0 + 0xB0;

    constexpr ptrdiff_t kTargetAgent = 0x08;
    constexpr ptrdiff_t kSensesOwner = 0x10;  // the mind of whoever looks
    // CVisibilityContext: the soldier's eye, the target's place, and whether he fights or has just fought.
    constexpr ptrdiff_t kCones = 0x04;
    constexpr ptrdiff_t kFocusCone = 0x04;  // in the cones
    constexpr ptrdiff_t kPeripheralCone = 0x18;
    constexpr ptrdiff_t kView = 0x28;
    constexpr ptrdiff_t kEye = 0x10;
    constexpr ptrdiff_t kTargetPosition = 0x1C;
    constexpr ptrdiff_t kFighting = 0x3E;
    constexpr ptrdiff_t kAfterFight = 0x3F;

    constexpr ptrdiff_t kProcessorAgent = 0x04;
    constexpr ptrdiff_t kAgentHolder = 0x04;
    constexpr ptrdiff_t kAgentArmy = 0x26C;
    constexpr uint32_t kLastFaction = 1;  // the rest are no one's enemies
    constexpr ptrdiff_t kAgentClear = 0x86C;  // the visibility he makes a target out above
    constexpr ptrdiff_t kAgentState = 0x274;
    constexpr int kAtEase = 1;
    constexpr int kAlerted = 2;  // 0 and 1 are at ease, 3 and on fight

    // Of a gun, and of its state.
    constexpr ptrdiff_t kGunState = 0x24;
    constexpr ptrdiff_t kGunCondition = 0x0C;
    constexpr ptrdiff_t kGunBest = 0x10;

    constexpr uint64_t kTellEveryMs = 3'000;

    // The game thread's own.
    Effects g_effects;
    void* g_player = nullptr;
    void* g_pawn = nullptr;
    const void* g_agent = nullptr;
    bool g_looksAtPlayer = false;
    bool g_looksAtEnemy = false;
    void* g_looker = nullptr;
    std::unordered_map<const void*, Sight> g_sights;  // by the soldier's mind, never followed

    // For the log: the way the player has really made, beside the way the game and the skill asked for.
    class Pace {
    public:
        explicit Pace(const char* what) : what_(what) {}

        void Tell(const float* move, float share) {
            const void* player = Engine::EntityOf(g_pawn);
            if (!g_verbose || player == nullptr) {
                return;
            }
            LARGE_INTEGER now;
            LARGE_INTEGER perSecond;
            QueryPerformanceCounter(&now);
            QueryPerformanceFrequency(&perSecond);
            const float seconds = static_cast<float>(static_cast<double>(now.QuadPart - last_.QuadPart) /
                                                     static_cast<double>(perSecond.QuadPart));
            last_ = now;
            const float at[] = {Engine::Read<float>(player, Engine::kEntityPosition),
                                Engine::Read<float>(player, Engine::kEntityPosition + 4)};
            if (seconds < 0.5f) {  // or he has only just begun
                const float asked = std::hypot(move[0], move[1]);
                made_ += std::hypot(at[0] - from_[0], at[1] - from_[1]);
                asked_ += asked * seconds;
                changed_ += asked * share * seconds;
                time_ += seconds;
            }
            from_[0] = at[0];
            from_[1] = at[1];
            if (const uint64_t ms = GetTickCount64(); ms - since_ > kTellEveryMs && time_ > 1.0f) {
                FCSE::Logf("%s: %.2f m/s made, %.2f by the game alone, %.2f with the skill", what_, made_ / time_,
                           asked_ / time_, changed_ / time_);
                since_ = ms;
                made_ = asked_ = changed_ = time_ = 0.0f;
            }
        }

    private:
        const char* what_;
        uint64_t since_ = 0;
        LARGE_INTEGER last_{};
        float from_[2]{};
        float made_ = 0.0f;
        float asked_ = 0.0f;
        float changed_ = 0.0f;
        float time_ = 0.0f;
    };

    uintptr_t __fastcall MoveDetour(uint8_t* pawn, void* unused, const float* move, const float* turn) {
        if (pawn != g_pawn) {
            return g_move(pawn, unused, move, turn);
        }
        // `move` is the speed the body is to go at. Up and down stay the game's: they keep a swimmer afloat.
        // The game eases its own speed, which is not touched: what is added here never piles up.
        static Pace swimming("swimming");
        static Pace creeping("crouching");
        const float speed = std::hypot(move[0], move[1]);
        const bool moves = speed > 0.1f;
        float share = 1.0f;
        if (Engine::Swims(pawn)) {
            share = g_effects.swim;
            swimming.Tell(move, share);
            if (share != 1.0f && moves) {
                Tally::Worked(kSwimmer);
            }
        } else if (moves && move == reinterpret_cast<const float*>(Engine::Read<uint8_t*>(pawn, kPawnData) + kWalkSpeed) &&
                   Engine::Crouches(pawn) && !Engine::RunsOrSlides(pawn)) {
            share = CreepSpeed(g_effects, speed) / speed;
            creeping.Tell(move, share);
            if (share != 1.0f) {
                Tally::Worked(kShadow);
            }
        }
        const float faster[] = {move[0] * share, move[1] * share, move[2]};
        if (share != 1.0f) {
            move = faster;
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
        const void* looked = Engine::Read<const void*>(target, kTargetAgent);
        void* looker = Engine::Read<void*>(senses, kSensesOwner);
        const bool player = g_agent != nullptr && looked == g_agent;
        const bool enemy = player || (looked != nullptr && looker != nullptr &&
                                      Engine::Read<uint32_t>(looked, kAgentArmy) <= kLastFaction &&
                                      Engine::Read<int>(looked, kAgentArmy) != Engine::Read<int>(looker, kAgentArmy));
        const bool outer = std::exchange(g_looksAtPlayer, player);
        const bool outerEnemy = std::exchange(g_looksAtEnemy, enemy);
        void* outerLooker = std::exchange(g_looker, looker);
        const uintptr_t result = g_addTarget(senses, unused, target, context);
        g_looksAtPlayer = outer;
        g_looksAtEnemy = outerEnemy;
        g_looker = outerLooker;
        if (looker != nullptr) {
            Orders::Deliver(looker);
        }
        return result;
    }

    // A soldier makes out only what is in both his cones.
    bool InPlainView(const uint8_t* context) {
        const auto* cones = Engine::Read<const uint8_t*>(context, kCones);
        const auto* eye = reinterpret_cast<const float*>(context + kEye);
        const auto* view = reinterpret_cast<const float*>(context + kView);
        const auto* target = reinterpret_cast<const float*>(context + kTargetPosition);
        return !g_inCone || (g_inCone.get()(cones + kFocusCone, nullptr, eye, view, target) &&
                             g_inCone.get()(cones + kPeripheralCone, nullptr, eye, view, target));
    }

    float VisibilityAfterSkills(void* evaluator, void* unused, const uint8_t* context, bool* seen) {
        const float visibility = g_evaluate(evaluator, unused, context, seen);
        if (!g_looksAtPlayer || visibility <= 0.0f) {
            return visibility;
        }
        const auto* eye = reinterpret_cast<const float*>(context + kEye);
        const auto* at = reinterpret_cast<const float*>(context + kTargetPosition);
        const float distance = std::hypot(at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]);
        if (context[kFighting] != 0 || context[kAfterFight] != 0) {
            Alarm::Looked(g_looker, distance, visibility, InPlainView(context));
            return visibility;
        }
        const bool crouched = Engine::Crouches(g_pawn);
        float left = visibility * VisibilityShare(g_effects, crouched, distance);
        if (crouched && g_effects.graceMs > 0 && g_looker != nullptr &&
            Engine::Read<int>(g_looker, kAgentState) <= kAtEase) {
            const uint64_t now = GetTickCount64();
            Sight& sight = g_sights[g_looker];
            const Sight before = sight;
            const float held = HoldBack(sight, left, InPlainView(context), g_effects.graceMs, now);
            if (g_verbose && sight.last != 0 && before.last == 0) {
                FCSE::Logf("in plain view from %.1f m, visibility %.2f: held back for %u ms", distance, left,
                           g_effects.graceMs);
            }
            if (g_verbose && sight.spentMs >= g_effects.graceMs && before.spentMs < g_effects.graceMs) {
                FCSE::Logf("in plain view for %u ms, now from %.1f m, visibility %.2f: made out",
                           static_cast<unsigned>(sight.spentMs), distance, left);
            }
            left = held;
        }
        Alarm::Looked(g_looker, distance, left, InPlainView(context));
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

    float __fastcall EvaluateDetour(void* evaluator, void* unused, const uint8_t* context, bool* seen) {
        const float left = VisibilityAfterSkills(evaluator, unused, context, seen);
        if (g_looksAtEnemy && g_looker != nullptr && left > Engine::Read<float>(g_looker, kAgentClear) &&
            InPlainView(context)) {
            Orders::Learnt(g_looker);
        }
        return left;
    }

    // Whether these are the player's steps, and his skills keep the soldier from hearing them.
    bool Muffled(const void* agent, const void* stim) {
        if (g_player == nullptr || agent == nullptr || Engine::StimDetail(stim) != Engine::kFootSteps ||
            Engine::Read<int>(agent, kAgentState) > kAlerted) {
            return false;
        }
        const void* from = Engine::Instigator(stim);
        if ((from != nullptr ? from : Engine::Sender(stim)) != g_player) {
            return false;
        }
        const float distance =
            Engine::DistanceBetween(Engine::HeldEntity(Engine::Read<const void*>(agent, kAgentHolder)), g_player);
        if (distance < 0.0f) {
            return false;
        }
        const bool crouched = Engine::Crouches(g_pawn);
        const bool heard = HearsSteps(g_effects, crouched, distance);
        static uint64_t toldAt = 0;
        if (const uint64_t now = GetTickCount64(); g_verbose && (heard || now - toldAt > kTellEveryMs)) {
            toldAt = now;
            FCSE::Logf("steps %.1f m from a soldier%s%s: %s", distance, crouched ? ", crouched" : "",
                       Engine::RunsOrSlides(g_pawn) ? ", sprinting" : "", heard ? "heard" : "muffled");
        }
        if (!heard) {
            Tally::Worked(crouched && g_effects.stepsCrouched < 1.0f ? kShadow : kUnseen);
        }
        return !heard;
    }

    void __fastcall HearDetour(const uint8_t* processor, void* unused, const void* stim) {
        if (stim != nullptr) {
            const void* agent = Engine::Read<const void*>(processor, kProcessorAgent);
            // The player's own mind hears them too.
            if (agent != g_agent) {
                if (Muffled(agent, stim)) {
                    return;
                }
                Alarm::Heard(agent, stim);
                // A car going by tells him nothing of the player.
                if (Engine::StimType(stim) == Engine::kBang && !Engine::IsEngineNoise(Engine::StimDetail(stim))) {
                    Orders::Learnt(agent);
                }
            }
        }
        g_hear(processor, unused, stim);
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
    Hook("quiet steps", g_hearSite, &HearDetour, &g_hear);
    if (Hook("unseen", g_evaluateSite, &EvaluateDetour, &g_evaluate)) {
        Hook("unseen", g_addTargetSite, &AddTargetDetour, &g_addTarget);
    }
}

void Apply(void* player, const Effects& effects) {
    g_effects = effects;
    if (player != g_player) {
        g_sights.clear();
    }
    g_player = player;
    g_pawn = Engine::PawnOf(player);
    g_agent = Engine::AgentOf(player);
}

}
