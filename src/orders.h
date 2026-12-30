// The squad's orders to fight. The game sends them to every soldier as soon as one makes the player out;
// with the skill, a soldier who has not is only alerted until he has.
#pragma once

#include <string>

namespace SkillTree::Orders {

void Install();

// Once a frame. Another player forgets every soldier.
void Follow(void* player, bool selfReliant);

// The soldier whose mind is `agent` has made an enemy out, heard a shot or been hit: he may fight.
void Learnt(const void* agent);

// For the log: the identifiers of the last events sent to him.
std::string LastSent(const void* agent);

// Gives him the order that was kept from him, if he has learnt enough. Only while he is known to be there.
void Deliver(void* agent);

}
