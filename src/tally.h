// Which skills have made a difference since the game was started, for the log.
#pragma once

#include <cstdint>

namespace SkillTree::Tally {

// The skill has just changed something in the game. From any thread, as often as it happens.
void Worked(int skill);

// Once a frame, on the game thread: tells of skills at work for the first time, and now and then of all.
void Tell(uint64_t now);

}
