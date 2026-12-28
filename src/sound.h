// The game's own menu sounds, played by its sound system at the player's volume for it. Game thread only,
// but for Enable.
#pragma once

#include <cstdint>

namespace SkillTree::Sound {

// The ids that ui\common.mgb gives them, each a bank in soundbinary.
enum class Menu : uint32_t {
    Open = 0x004EBEBC,    // the notebook's page turning
    Close = 0x004EBEBD,   // and turning back
    Choose = 0x004B1789,  // a menu's line taking the focus
    Learn = 0x004B178A,   // SOUNDEVENT_SELECT
};

void Play(Menu sound);
// Any thread.
void Enable(bool on);

}
