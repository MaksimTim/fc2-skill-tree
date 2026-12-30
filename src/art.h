// The pictures the notebook look is made of: the pause menu's own, taken from the player's copy of the game.
#pragma once

#include "gamefiles.h"

namespace SkillTree::Art {

enum Piece { kBook, kStrip, kNote, kClip, kStroke, kLine, kSplatter, kStain, kArrow, kSmoke, kFrame, kPieceCount };

// Before anything is drawn. False if a picture is missing: then there is no notebook look.
bool Load(const std::filesystem::path& dataFolder);
bool Loaded();
const Image& Of(Piece piece);

}
