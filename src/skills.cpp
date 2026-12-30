#include "skills.h"

#include "progress.h"

#include <algorithm>
#include <cmath>

namespace SkillTree {

namespace {
    constexpr int kRankLevels[kMaxRanks] = {1, 5, 10};

    constexpr SkillInfo kSkills[kSkillCount] = {
        {"SkillTree.Vitality", 2, -1},
        {"SkillTree.Recovery", 1, kVitality},
        {"SkillTree.Surgeon", 2, kRecovery},
        {"SkillTree.SecondWind", 1, kSurgeon, 10},
        {"SkillTree.Fireproof", 3, kVitality},
        {"SkillTree.Blastproof", 2, kFireproof},
        {"SkillTree.Immunity", 2, kBlastproof},
        {"SkillTree.Stamina", 3, -1},
        {"SkillTree.Rest", 2, kStamina},
        {"SkillTree.MovingTarget", 2, kRest},
        {"SkillTree.Jump", 2, kStamina},
        {"SkillTree.Landing", 2, kJump},
        {"SkillTree.Swimmer", 2, kLanding},
        {"SkillTree.Adrenaline", 3, -1},
        {"SkillTree.ColdBlood", 2, kAdrenaline},
        {"SkillTree.Gunsmith", 2, kColdBlood},
        {"SkillTree.Fury", 2, kAdrenaline},
        {"SkillTree.Butcher", 2, kFury},
        {"SkillTree.Pathfinder", 2, -1},
        {"SkillTree.Unseen", 3, kPathfinder},
        {"SkillTree.Shadow", 2, kUnseen},
        {"SkillTree.SilentKill", 1, kShadow, 10},
        {"SkillTree.Luck", 2, kPathfinder},
    };

    // Nothing up close, all of it from here on.
    constexpr float kSeenWithin = 3.0f;
    constexpr float kUnseenFrom = 15.0f;

    // What a soldier at ease makes the player out above, and what he is left with instead.
    constexpr float kMadeOutAbove = 0.75f;
    constexpr float kNotMadeOut = 0.7f;
    constexpr uint64_t kLongestLookMs = 500;  // between two looks that count as one
    constexpr uint64_t kGraceBackMs = 5'000;

    constexpr float kCrouchedSpeed = 2.5f;  // the game's own, in m/s
}

const SkillInfo& InfoOf(int skill) { return kSkills[skill]; }

int PointsLeft(const Progress& progress) {
    int points = LevelFor(progress.xp) - 1;
    for (const int rank : progress.ranks) {
        points -= rank;
    }
    return std::max(points, 0);
}

int LevelNeeded(int skill, int rank) {
    return std::max(kSkills[skill].level, kRankLevels[std::clamp(rank, 1, kMaxRanks) - 1]);
}

Obstacle ObstacleTo(const Progress& progress, int skill) {
    const SkillInfo& info = kSkills[skill];
    const int rank = progress.ranks[skill];
    if (rank >= info.ranks) {
        return Obstacle::Maxed;
    }
    if (info.needs >= 0 && progress.ranks[info.needs] == 0) {
        return Obstacle::Locked;
    }
    if (LevelFor(progress.xp) < LevelNeeded(skill, rank + 1)) {
        return Obstacle::LowLevel;
    }
    return PointsLeft(progress) > 0 ? Obstacle::None : Obstacle::NoPoints;
}

int ClampRank(int skill, int rank) { return std::clamp(rank, 0, kSkills[skill].ranks); }

Effects EffectsOf(const Progress& progress) {
    const auto rank = [&](int skill) { return static_cast<float>(ClampRank(skill, progress.ranks[skill])); };
    Effects e;
    e.damage = 1.0f - 0.08f * rank(kVitality);
    e.burn = 1.0f - 0.20f * rank(kFireproof);
    e.blast = 1.0f - 0.15f * rank(kBlastproof);
    e.fall = 1.0f - 0.30f * rank(kLanding);
    constexpr float kMoving[] = {1.0f, 0.80f, 0.65f};
    e.moving = kMoving[ClampRank(kMovingTarget, progress.ranks[kMovingTarget])];
    e.regenDelay = 1.0f - 0.40f * rank(kRecovery);
    e.surgeryBars = rank(kSurgeon);
    e.secondWind = rank(kSecondWind) > 0;
    e.staminaDrain = 1.0f - 0.15f * rank(kStamina);
    e.staminaGain = 1.0f + 0.25f * rank(kRest);
    e.jump = 1.0f + 0.20f * rank(kJump);
    e.killStamina = 0.15f * rank(kAdrenaline);
    e.headshotRefill = 0.5f * rank(kColdBlood);
    e.macheteBars = ClampRank(kButcher, progress.ranks[kButcher]);
    e.unseen = 0.10f * rank(kUnseen);
    e.unseenCrouched = 0.15f * rank(kShadow);
    e.macheteKills = e.selfReliant = rank(kSilentKill) > 0;
    e.stepsHeard = 7.0f - 2.0f * rank(kUnseen);
    e.stepsCrouched = 1.0f - 0.5f * rank(kShadow);
    e.graceMs = 1'000u * static_cast<uint32_t>(ClampRank(kShadow, progress.ranks[kShadow]));
    e.creep = 1.0f + 0.20f * rank(kShadow);
    e.scoutXp = 1.0f + 0.25f * rank(kPathfinder);
    e.malaria = 1.0f - 0.25f * rank(kImmunity);
    e.swim = 1.0f + 0.15f * rank(kSwimmer);
    e.fury = 1.0f - 0.20f * rank(kFury);
    e.wear = 1.0f - 0.20f * rank(kGunsmith);
    e.luck = 0.30f * rank(kLuck);
    return e;
}

float VisibilityShare(const Effects& effects, bool crouched, float distance) {
    const float seen = (1.0f - effects.unseen) * (crouched ? 1.0f - effects.unseenCrouched : 1.0f);
    const float far = std::clamp((distance - kSeenWithin) / (kUnseenFrom - kSeenWithin), 0.0f, 1.0f);
    return 1.0f - (1.0f - seen) * far;
}

float HoldBack(Sight& sight, float visibility, bool inView, uint32_t graceMs, uint64_t now) {
    if (graceMs == 0 || visibility <= kMadeOutAbove) {
        return visibility;
    }
    if (sight.last != 0 && now - sight.last > kGraceBackMs) {
        sight = {};
    }
    if (inView) {
        if (sight.last != 0) {
            sight.spentMs += std::min(now - sight.last, kLongestLookMs);
        }
        sight.last = now;
    }
    return sight.spentMs < graceMs ? kNotMadeOut : visibility;
}

float CreepSpeed(const Effects& effects, float speed) {
    return std::max(speed, std::min(speed * effects.creep, kCrouchedSpeed * effects.creep));
}

bool HearsSteps(const Effects& effects, bool crouched, float distance) {
    const Effects none;
    if (effects.stepsHeard >= none.stepsHeard && (!crouched || effects.stepsCrouched >= none.stepsCrouched)) {
        return true;  // the game has judged already
    }
    return distance < effects.stepsHeard * (crouched ? effects.stepsCrouched : 1.0f);
}

int ExtraDiamonds(float chance, uint32_t seed, uint64_t caseId) {
    // The finishing steps of SplitMix64: ids next to one another come out nothing alike.
    uint64_t roll = caseId ^ (static_cast<uint64_t>(seed) << 32 | seed);
    roll = (roll ^ (roll >> 30)) * 0xBF58476D1CE4E5B9;
    roll = (roll ^ (roll >> 27)) * 0x94D049BB133111EB;
    roll ^= roll >> 31;
    const bool lucky = static_cast<float>(roll % 1000) < chance * 1000.0f;
    return lucky ? 1 + static_cast<int>(roll >> 40 & 1) : 0;
}

float RefillBar(float health, float bar, float most, float share) {
    if (health <= 0.0f || bar <= 0.0f) {
        return health;
    }
    const float top = std::min(std::ceil(health / bar) * bar, most);
    return top > health ? health + (top - health) * share : health;
}

}
