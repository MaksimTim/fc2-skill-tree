// For the log: what each soldier had seen and heard by the time he was alarmed.
#pragma once

namespace SkillTree::Alarm {

void Install();

// The player's entity, or null, once a frame. Another one forgets every soldier.
void Follow(void* player);

// The player's visibility to the soldier whose mind is `agent`, and whether he faces the player.
void Looked(const void* agent, float distance, float visibility, bool inView);

// A sound has reached him.
void Heard(const void* agent, const void* stim);

// The player has killed the soldier `entity`.
void Killed(void* entity);

}
