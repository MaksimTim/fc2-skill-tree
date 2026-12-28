// The skill screen as pages of the pause menu's notebook. Needs Art::Loaded().
#pragma once

#include "panel.h"

namespace SkillTree::Panel::Notebook {

inline constexpr Rect kPanel{0, 0, 1280, 720};
inline constexpr Rect kLearn{930, 648, 290, 42};

// A skill's place on the pages, from its place on the classic panel: clear of the rings between them.
Place PlaceOf(int skill, const Place& classic);

Image PaintPanel(const View& view, float scale);
void Forget();
Image PaintToast(int level, const wchar_t* key, float scale);
Image PaintFeed(const std::vector<FeedLine>& lines, float scale);
Image PaintCursor(float scale);

}
