// The rules of progress: what each deed is worth and how much a level takes. No engine code here.
#pragma once

#include <string_view>

namespace SkillTree {

enum class MissionKind { Story, Library, Buddy, Assassination, Convoy, Underground, Subversion, Other };

inline constexpr int kXpKill = 10;
inline constexpr int kXpHeadshotBonus = 5;
inline constexpr int kXpMacheteBonus = 5;  // in place of the one for the head
inline constexpr int kXpVehicleWithEnemies = 40;
inline constexpr int kXpDiamondCase = 50;
inline constexpr int kXpOutpostScouted = 75;
inline constexpr int kXpSafeHouse = 60;
inline constexpr int kXpBuddyFavour = 100;  // a side quest given by a buddy at the bar

inline constexpr int kMaxLevel = 40;

// The kind of mission an engine id such as "A1LM03" or "SAVE_BUDDY" names.
MissionKind KindOf(std::string_view id);
const char* NameOf(MissionKind kind);
const wchar_t* TitleOf(MissionKind kind);  // for the player
int XpFor(MissionKind kind);

// The experience that takes the player from `level` to the next one.
int XpToNext(int level);
// The level that `xp` in total has reached, from 1 to kMaxLevel.
int LevelFor(int xp);
// The experience in total at which `level` begins.
int XpAtLevel(int level);
// `xp` with `gain` added, never past what an int holds.
int AddXp(int xp, int gain);

}
