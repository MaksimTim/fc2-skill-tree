// Undoes the screen's gamma for what is drawn over the game. In full screen the game's brightness and
// gamma settings lift every colour on its way to the monitor, and dark ones turn grey. No Direct3D here.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace SkillTree::Gamma {

// A Direct3D 9 gamma ramp: what comes out for each level of red, green and blue, up to 65535.
using Ramp = std::array<std::array<uint16_t, 256>, 3>;
// The level to draw for each level wanted, of red, green and blue.
using Table = std::array<std::array<uint8_t, 256>, 3>;

Table Undo(const Ramp& ramp);

// Premultiplied BGRA pixels.
void Apply(std::vector<uint32_t>& pixels, const Table& table);

}
