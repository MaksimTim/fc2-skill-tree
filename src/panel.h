// The skill screen as a picture: where things are and how they look. No engine code, no Direct3D.
//
// Places are in a 1280 x 720 space, scaled to fit the window and centred in it.
#pragma once

#include "feed.h"
#include "gamefiles.h"
#include "skills.h"
#include "words.h"

#include <string>
#include <vector>

namespace SkillTree::Panel {

struct Rect {
    float x, y, width, height;
    bool Contains(float px, float py) const {
        return px >= x && py >= y && px < x + width && py < y + height;
    }
};

struct Place {
    float x, y;
};

// The pause menu's notebook, or a plain dark panel.
enum class Style { Notebook, Classic };
// The notebook takes the game's pictures: without them it is Classic.
Style StyleFor(Style wanted);

inline constexpr float kWidth = 1280.0f;
inline constexpr float kHeight = 720.0f;
inline constexpr Rect kPanel{40, 20, 1200, 680};
inline constexpr Rect kLearn{930, 582, 290, 44};
inline constexpr Rect kToast{440, 40, 400, 72};
// At the right edge of the window, whatever its shape, one row to a line.
inline constexpr float kFeedRow = 30.0f;
inline constexpr Rect kFeed{876, 300, 380, kFeedRow * kFeedLines};
inline constexpr float kNodeRadius = 25.0f;
inline constexpr float kCursorSize = 26.0f;

// How the space lies on a window of this size. The notebook leaves some of what is behind it to be seen.
struct Fit {
    float scale, left, top;
    Fit(float width, float height, bool notebook = false);
};

// What PaintPanel paints.
Rect PanelOf(Style style);
// The button.
Rect LearnOf(Style style);
Place PlaceOf(int skill, Style style);
// The skill at a place, or -1.
int SkillAt(float x, float y, Style style);
// The skill an arrow key leads to from `skill`: `right` and `down` are 1, -1 or 0.
int Neighbour(int skill, int right, int down);

struct View {
    Progress progress;
    int selected = 0;
    bool overLearn = false;
    Style style = Style::Classic;
    Language language = kEnglish;  // so that a change of it paints anew
    bool operator==(const View&) const = default;
};

// What the button says: what learning takes, or what is in its way.
std::wstring LearnLabel(const View& view);

Image PaintPanel(const View& view, float scale);
// Once the screen is closed: lets go of what was kept to paint it quickly.
void Forget();
Image PaintToast(int level, const wchar_t* key, Style style, float scale);
Image PaintFeed(const std::vector<FeedLine>& lines, Style style, float scale);
Image PaintCursor(Style style, float scale);

}
