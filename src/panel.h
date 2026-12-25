// The skill screen as a picture: where things are and how they look. No engine code, no Direct3D.
//
// Places are in a 1280 x 720 space, scaled to fit the window and centred in it.
#pragma once

#include "feed.h"
#include "skills.h"
#include "words.h"

#include <cstdint>
#include <vector>

namespace SkillTree::Panel {

struct Rect {
    float x, y, width, height;
    bool Contains(float px, float py) const {
        return px >= x && py >= y && px < x + width && py < y + height;
    }
};

inline constexpr float kWidth = 1280.0f;
inline constexpr float kHeight = 720.0f;
inline constexpr Rect kPanel{40, 20, 1200, 680};
inline constexpr Rect kLearn{930, 582, 290, 44};
inline constexpr Rect kToast{440, 40, 400, 72};
// At the right edge of the window, whatever its shape, one row to a line.
inline constexpr float kFeedRow = 30.0f;
inline constexpr Rect kFeed{876, 300, 380, kFeedRow * kFeedLines};
inline constexpr float kCursorSize = 26.0f;

// How the space lies on a window of this size.
struct Fit {
    float scale, left, top;
    Fit(float width, float height);
};

// The skill at a place, or -1.
int SkillAt(float x, float y);
// The skill an arrow key leads to from `skill`: `right` and `down` are 1, -1 or 0.
int Neighbour(int skill, int right, int down);

struct View {
    Progress progress;
    int selected = 0;
    bool overLearn = false;
    Language language = kEnglish;  // so that a change of it paints anew
    bool operator==(const View&) const = default;
};

// Premultiplied BGRA, row by row from the top.
struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels;
};

Image PaintPanel(const View& view, float scale);
Image PaintToast(int level, const wchar_t* key, float scale);
Image PaintFeed(const std::vector<FeedLine>& lines, float scale);
Image PaintCursor(float scale);

}
