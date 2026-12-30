// The rules of the skill tree: what there is to learn, what it takes and what it does. No engine code.
#pragma once

#include <array>
#include <cstdint>

namespace SkillTree {

enum Skill {
    kVitality,
    kRecovery,
    kSurgeon,
    kSecondWind,
    kFireproof,
    kBlastproof,
    kImmunity,
    kStamina,
    kRest,
    kMovingTarget,
    kJump,
    kLanding,
    kSwimmer,
    kAdrenaline,
    kColdBlood,
    kGunsmith,
    kFury,
    kButcher,
    kPathfinder,
    kUnseen,
    kShadow,
    kSilentKill,
    kLuck,
    kSkillCount
};

inline constexpr int kMaxRanks = 3;

struct SkillInfo {
    const char* key;       // on the player's entity, which the game saves
    int ranks;
    int needs;             // the skill to have a rank of first, or -1
    int level = 1;         // the player's level its first rank takes
};

const SkillInfo& InfoOf(int skill);

// What the save holds.
struct Progress {
    int xp = 0;
    std::array<int, kSkillCount> ranks{};
    bool operator==(const Progress&) const = default;
};

// Every level past the first brings a point, and every rank costs one.
int PointsLeft(const Progress& progress);

// The player's level that `rank` of a skill takes, counted from 1.
int LevelNeeded(int skill, int rank);

enum class Obstacle { None, Maxed, Locked, LowLevel, NoPoints };
Obstacle ObstacleTo(const Progress& progress, int skill);

// A rank read from a save, brought into range.
int ClampRank(int skill, int rank);

// What the ranks come to. A share of 1 leaves the game's own value.
struct Effects {
    float damage = 1.0f;      // shares of a hit: any, and on top of it by what dealt it
    float burn = 1.0f;
    float blast = 1.0f;
    float fall = 1.0f;
    float moving = 1.0f;      // while sprinting or sliding
    float regenDelay = 1.0f;  // of the wait before health refills
    float surgeryBars = 0.0f; // health bars surgery leaves on top of the game's own
    bool secondWind = false;
    float staminaDrain = 1.0f;
    float staminaGain = 1.0f;
    float jump = 1.0f;
    float killStamina = 0.0f;     // of all the stamina, back for a kill
    float headshotRefill = 0.0f;  // of what the current health bar lacks
    int macheteBars = 0;
    bool macheteKills = false;     // at one cut, unless he fights; and it never leaves him wounded
    float unseen = 0.0f;          // how much of the player soldiers miss, far off
    bool selfReliant = false;     // soldiers fight only once they have made the player out themselves
    float unseenCrouched = 0.0f;  // of what is left, on top of it
    float stepsHeard = 7.0f;       // metres soldiers hear the player's steps from: the game's own
    float stepsCrouched = 1.0f;    // the share of it left when he crouches
    uint32_t graceMs = 0;          // before a soldier at ease makes him out crouching in plain view
    float scoutXp = 1.0f;
    float malaria = 1.0f;         // of the pace at which the next attack draws near
    float swim = 1.0f;
    float creep = 1.0f;           // of the pace crouched
    float fury = 1.0f;            // of a hit, right after a machete kill
    float wear = 1.0f;            // of what a shot takes off the gun
    float luck = 0.0f;            // the chance of more in a diamond case
};
Effects EffectsOf(const Progress& progress);

// The share of the player's visibility a soldier `distance` metres away is left with. Up close nothing
// helps, or a soldier would never make out whoever stands before him.
float VisibilityShare(const Effects& effects, bool crouched, float distance);

// How long a soldier has had the player in plain view, all looks together, and when last; 0 for never.
struct Sight {
    uint64_t spentMs = 0;
    uint64_t last = 0;
};

// What a soldier at ease is left with of the player's visibility `now`: too little to make him
// out, until he has been `inView` for `graceMs`. The game tells a visibility from behind the soldier too:
// that spends nothing, but is held back as well, or he would know the player as soon as he turned.
// Only a while out of plain view brings the grace back.
float HoldBack(Sight& sight, float visibility, bool inView, uint32_t graceMs, uint64_t now);

// The speed, in m/s, a crouching player goes at instead of `speed`. A slide, or a run not yet slowed down, is
// faster than the skill lets anyone creep, and stays as it is.
float CreepSpeed(const Effects& effects, float speed);

// Whether a soldier not in a fight and `distance` metres away hears the player's steps.
bool HearsSteps(const Effects& effects, bool crouched, float distance);

// The diamonds a case holds on top of its own. The same save and case always give the same, so loading
// brings no second try; what a lower chance gives, a higher one gives too.
int ExtraDiamonds(float chance, uint32_t seed, uint64_t caseId);

// Health with `share` of what its current bar lacks filled in.
float RefillBar(float health, float bar, float most, float share);

}
