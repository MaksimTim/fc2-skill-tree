// The keyboard and the mouse while the skill screen is up: the game gets none of it, the screen all.
#pragma once

#include <windows.h>

namespace SkillTree::Input {

// Takes over the game's DirectInput reads. False, and logged, when that did not work.
bool Install();

// While on, the game sees no key go down and no mouse move; a key let go still reaches it, so none
// it held when the screen opened stays stuck.
void Capture(bool on);

// The game's window when it is in front, or null.
HWND Window();

// Reads the keys once a frame; Pressed is then whether a key went down since the frame before.
// Without the game's window in front nothing is pressed.
void Poll(bool inFront);
bool Pressed(int key);
bool Held(int key);

}
