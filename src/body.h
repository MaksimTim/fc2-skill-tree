// What the learnt skills do to how the player jumps and how well soldiers see them.
#pragma once

#include "skills.h"

namespace SkillTree::Body {

void Install();

// Once a frame: the player's entity, or null, and the skills in effect.
void Apply(void* player, const Effects& effects);

}
