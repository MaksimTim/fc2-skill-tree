// The skill screen: opens on a key, stops the world, and lets the player choose. Game thread only,
// but for the settings.
#pragma once

#include "skills.h"

namespace SkillTree::Screen {

// Call from FCSE_Load. False when the screen cannot be drawn on this build, which is logged.
bool Install();

inline constexpr const char* kKeys[] = {"K", "L", "O", "P", "F6", "F7", "F8"};
void SetKey(unsigned index);

// Once a frame while there is a player: the skill to learn now, or -1.
int Frame(const Progress& progress);
// Once a frame while there is none.
void NoPlayer();

void AnnounceLevel(int level);
// `label` is a literal, in the player's language.
void AnnounceGain(const wchar_t* label, int xp);
// Whether anything is shown over the game besides the skill screen itself. Any thread.
void ShowPopups(bool on);
inline constexpr const char* kLooks[] = {"Notebook", "Classic"};
// Any thread.
void SetLook(unsigned index);

}
