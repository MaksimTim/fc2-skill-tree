// What the learnt skills do to the player's health, stamina and malaria.
#pragma once

#include "engine.h"
#include "skills.h"

namespace SkillTree::Health {

// Hooks the player's health. What is missing in this build is logged and stays as the game has it.
void Install();

// Whether the world may be stopped: the game's own health update divides by the frame's time, so it
// must be kept from running on a frame that took none.
bool SafeToStopTime();

// The skills in effect from now on.
void Apply(const Effects& effects);

// A counter is about to be set to `value`. For the player's health and stamina the skills may change it;
// false when the counter is to be left alone.
bool Adjust(void* player, const void* counter, float& value);

// Whether Second Wind has just saved the player; true once.
bool TookSecondWind();

// The player has killed an enemy. `set` is the game's own way to set a counter.
void OnKill(void* player, Engine::SetCounterFn set, bool headshot, bool machete);

// Another player, another save.
void Forget();

}
