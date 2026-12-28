// What both looks of the skill screen are drawn with, on GDI+.
#pragma once

#include "panel.h"

#include <windows.h>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>

#include <objidl.h>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

namespace SkillTree::Panel {

// Paints `area` of the space, at `scale` pixels to its unit; over a copy of a picture of that size if one is given.
Image Paint(const Rect& area, float scale, const std::function<void(Gdiplus::Graphics&)>& draw,
            const Image* over = nullptr);

// Plain and Bold are the classic look's; Ink is what the game writes Russian in, and Heading is worn like its titles.
enum class Face { Plain, Bold, Ink, Heading };
std::unique_ptr<Gdiplus::Font> MakeFont(Face face, float size);
void Text(Gdiplus::Graphics& g, const std::wstring& text, const Rect& box, float size, const Gdiplus::Color& color,
          Face face = Face::Plain, Gdiplus::StringAlignment align = Gdiplus::StringAlignmentNear);

// A skill's sign; `behind` is the colour of what it stands on.
void Icon(Gdiplus::Graphics& g, int skill, const Place& at, const Gdiplus::Color& color, const Gdiplus::Color& behind);

}
