#include "notebook.h"

#include "art.h"
#include "paint.h"
#include "progress.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

namespace SkillTree::Panel::Notebook {

using namespace Gdiplus;

namespace {
    // The writing on the left page and on the right one, clear of the rings between them.
    constexpr float kLeftPage = 58.0f;
    constexpr float kRightPage = 670.0f;
    constexpr float kPageWidth = 552.0f;
    constexpr float kMiddle = 640.0f;
    constexpr float kClassicLeft = 60.0f;
    constexpr float kClassicWidth = 580.0f;
    constexpr Phrase kBranches[] = {Phrase::Survival, Phrase::Movement, Phrase::Combat, Phrase::Scouting};

    const Color kInk(255, 30, 20, 11);
    const Color kSoftInk(255, 62, 43, 25);
    const Color kPencil(255, 70, 49, 28);
    const Color kPaper(255, 205, 170, 116);
    const Color kWornPaper(255, 150, 119, 78);
    const Color kRed(255, 138, 26, 14);
    const Color kLight(255, 236, 222, 190);

    // The paper with nothing written on it, which takes far longer to paint than the writing. The render thread's own.
    Image g_blank;
    float g_blankScale = 0.0f;

    // Draws a part of a picture, in its pixels, into `to`: as it is, or as a stencil for `ink`.
    void Picture(Graphics& g, Art::Piece piece, const Rect& from, const Rect& to, const Color* ink = nullptr,
                 float brighter = 1.0f) {
        const Image& image = Art::Of(piece);
        Bitmap bitmap(image.width, image.height, image.width * 4, PixelFormat32bppPARGB,
                      reinterpret_cast<BYTE*>(const_cast<uint32_t*>(image.pixels.data())));
        ColorMatrix matrix = {{{brighter, 0, 0, 0, 0}, {0, brighter, 0, 0, 0}, {0, 0, brighter, 0, 0}, {0, 0, 0, 1, 0},
                               {0, 0, 0, 0, 1}}};
        if (ink != nullptr) {
            matrix = {{{0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, ink->GetA() / 255.0f, 0},
                       {ink->GetR() / 255.0f, ink->GetG() / 255.0f, ink->GetB() / 255.0f, 0, 1}}};
        }
        ImageAttributes attributes;
        attributes.SetWrapMode(WrapModeTileFlipXY);  // or the edges fade
        if (ink != nullptr || brighter != 1.0f) {
            attributes.SetColorMatrix(&matrix);
        }
        g.DrawImage(&bitmap, RectF(to.x, to.y, to.width, to.height), from.x, from.y, from.width, from.height, UnitPixel,
                    &attributes);
    }

    // Uneven as a hand is, but the same each time: between -1 and 1.
    float Waver(int seed) {
        const float wave = std::sin(static_cast<float>(seed) * 12.9898f) * 43758.547f;
        return 2.0f * (wave - std::floor(wave)) - 1.0f;
    }

    // A circle by hand, whose ends do not quite meet.
    void Circle(Graphics& g, const Pen& pen, const Place& at, float radius, int seed) {
        constexpr int kPoints = 11;
        PointF points[kPoints];
        for (int i = 0; i < kPoints; ++i) {
            const float angle = 6.2832f * (static_cast<float>(i) / (kPoints - 2) + 0.55f) + 0.2f * Waver(seed);
            const float reach = radius * (1.0f + 0.035f * Waver(seed + i * 7 + 1));
            points[i] = {at.x + reach * std::cos(angle), at.y + reach * std::sin(angle)};
        }
        g.DrawCurve(&pen, points, kPoints);
    }

    void Line(Graphics& g, const Pen& pen, const Place& from, const Place& to, int seed) {
        const float dx = to.x - from.x;
        const float dy = to.y - from.y;
        const float bend = std::min(1.4f, std::hypot(dx, dy) * 0.02f) * (Waver(seed) < 0 ? -1.0f : 1.0f);
        const float length = std::max(1.0f, std::hypot(dx, dy));
        const PointF points[] = {{from.x, from.y},
                                 {from.x + dx / 2 - dy / length * bend, from.y + dy / 2 + dx / length * bend},
                                 {to.x, to.y}};
        g.DrawCurve(&pen, points, 3);
    }

    // The book, stretched to the shape of the screen: the pages take it, the rings and the torn edges less.
    void Book(Graphics& g) {
        constexpr float kFromX[] = {4, 88, 488, 528, 928, 1020};
        constexpr float kToX[] = {2, 44, 617, 663, 1236, 1278};
        constexpr float kFromY[] = {8, 48, 672, 728};
        constexpr float kToY[] = {0, 20, 696, 720};
        // Whole pixels, or a seam shows where two parts meet.
        Matrix matrix;
        g.GetTransform(&matrix);
        REAL parts[6]{};
        matrix.GetElements(parts);
        const float scale = parts[0];
        const auto snap = [&](float at) { return std::round(at * scale) / scale; };
        for (int row = 0; row + 1 < static_cast<int>(std::size(kToY)); ++row) {
            for (int column = 0; column + 1 < static_cast<int>(std::size(kToX)); ++column) {
                const float left = snap(kToX[column]);
                const float top = snap(kToY[row]);
                Picture(g, Art::kBook, {kFromX[column], kFromY[row], kFromX[column + 1] - kFromX[column],
                                        kFromY[row + 1] - kFromY[row]},
                        {left, top, snap(kToX[column + 1]) - left, snap(kToY[row + 1]) - top}, nullptr, 1.22f);
            }
        }
    }

    void Underline(Graphics& g, float left, float top, float width) {
        Picture(g, Art::kLine, {0, 0, 256, 8}, {left, top, width, 8}, &kInk);
    }

    void Brush(Graphics& g, const Rect& at, const Color& color, float share = 1.0f) {
        Picture(g, Art::kStroke, {11, 20, 356 * share, 27}, {at.x, at.y, at.width * share, at.height}, &color);
    }

    void Node(Graphics& g, const View& view, int skill) {
        const Place at = Panel::PlaceOf(skill, Style::Notebook);
        const SkillInfo& info = InfoOf(skill);
        const int rank = view.progress.ranks[skill];
        const Obstacle obstacle = ObstacleTo(view.progress, skill);
        const bool locked = rank == 0 && (obstacle == Obstacle::Locked || obstacle == Obstacle::LowLevel);
        constexpr float r = kNodeRadius;

        // Learnt is inked in, open is outlined in ink, and out of reach is in pencil.
        const Color back = rank > 0 ? kInk : locked ? kWornPaper : kPaper;
        const Color& line = locked ? kPencil : kInk;
        const SolidBrush fill(back);
        g.FillEllipse(&fill, at.x - r, at.y - r, 2 * r, 2 * r);
        const Pen edge(line, locked ? 1.6f : 2.4f);
        Circle(g, edge, at, r, skill * 31);
        if (!locked) {
            const Pen again(line, 1.2f);
            Circle(g, again, at, r + 1.2f, skill * 31 + 400);
        }
        Icon(g, skill, at, rank > 0 ? kPaper : line, back);
        if (view.selected == skill) {
            const Pen red(kRed, 3.2f);
            Circle(g, red, at, r + 6.5f, skill * 17 + 5);
        }

        Text(g, WordsOf(skill).name, {at.x - 85, at.y + r + 5, 170, 20}, 12.0f, locked ? kPencil : kInk, Face::Ink,
             StringAlignmentCenter);
        const float left = at.x - (info.ranks * 15 - 5) / 2.0f;
        for (int i = 0; i < info.ranks; ++i) {
            const Rect box{left + static_cast<float>(i) * 15, at.y + r + 22, 9, 8};
            if (i < rank) {
                const SolidBrush done(kRed);
                g.FillRectangle(&done, box.x, box.y, box.width, box.height);
            }
            const Pen border(line, 1.3f);
            g.DrawRectangle(&border, box.x, box.y, box.width, box.height);
        }
    }

    void Link(Graphics& g, const Place& from, const Place& to, bool open, int seed) {
        Pen pen(open ? kInk : kPencil, open ? 2.8f : 1.5f);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        const float bend = from.y + kNodeRadius + 41;
        const float end = to.y - kNodeRadius - 7;
        if (to.x == from.x) {
            Line(g, pen, {from.x, bend - 4}, {to.x, end}, seed);
            return;
        }
        Line(g, pen, {from.x, bend - 4}, {from.x, bend}, seed);
        Line(g, pen, {from.x, bend}, {to.x, bend}, seed + 1);
        Line(g, pen, {to.x, bend}, {to.x, end}, seed + 2);
    }

    void Header(Graphics& g, const View& view) {
        const int xp = view.progress.xp;
        const int level = LevelFor(xp);
        const int points = PointsLeft(view.progress);
        const bool last = level >= kMaxLevel;
        const int need = XpToNext(level);
        const int into = last ? need : xp - XpAtLevel(level);
        Text(g, Say(Phrase::Title), {kLeftPage, 32, 260, 40}, 30, kInk, Face::Heading);
        Text(g, Say(Phrase::Points, {std::to_wstring(points)}), {kLeftPage + 262, 41, kPageWidth - 262, 28}, 19,
             points > 0 ? kRed : kSoftInk, Face::Ink, StringAlignmentFar);
        Underline(g, kLeftPage, 71, kPageWidth);
        Text(g, Say(Phrase::Level, {std::to_wstring(level)}), {kRightPage, 41, 190, 28}, 19, kInk, Face::Ink);
        Text(g, last ? Say(Phrase::LastLevel, {std::to_wstring(xp)})
                     : Say(Phrase::ToNext, {std::to_wstring(into), std::to_wstring(need)}),
             {kRightPage + 192, 44, kPageWidth - 192, 26}, 15, kSoftInk, Face::Ink, StringAlignmentFar);
        const Rect bar{kRightPage, 67, kPageWidth, 17};
        Brush(g, bar, Color(80, 30, 20, 11));
        Brush(g, bar, kRed, static_cast<float>(into) / static_cast<float>(need));
    }

    void Details(Graphics& g, const View& view) {
        const SkillInfo& info = InfoOf(view.selected);
        const SkillWords& words = WordsOf(view.selected);
        const int rank = view.progress.ranks[view.selected];
        const int level = LevelFor(view.progress.xp);

        Text(g, words.name, {60, 572, 420, 32}, 21, kInk, Face::Ink);
        Text(g, words.about, {60, 602, 520, 62}, 15.5f, kInk, Face::Ink);
        Text(g, Say(Phrase::Rank, {std::to_wstring(rank), std::to_wstring(info.ranks)}), {470, 577, 110, 22}, 14,
             kSoftInk, Face::Ink, StringAlignmentFar);
        for (int i = 0; i < info.ranks; ++i) {
            const float y = 573.0f + static_cast<float>(i) * 24;
            const int needed = LevelNeeded(view.selected, i + 1);
            const bool tooEarly = i >= rank && needed > level;
            Text(g, std::to_wstring(i + 1) + L".  " + words.effects[i], {672, y, tooEarly ? 440.0f : 550.0f, 24}, 14.5f,
                 i < rank ? kRed : i == rank ? kInk : kSoftInk, Face::Ink);
            if (tooEarly) {
                Text(g, Say(Phrase::FromLevel, {std::to_wstring(needed)}), {1125, y + 1, 95, 22}, 13, kSoftInk,
                     Face::Ink, StringAlignmentFar);
            }
        }

        const bool can = ObstacleTo(view.progress, view.selected) == Obstacle::None;
        if (can) {
            Brush(g, {kLearn.x - 4, kLearn.y - 4, kLearn.width + 8, kLearn.height + 8},
                  view.overLearn ? Color(255, 196, 48, 26) : Color(255, 160, 38, 20));
        }
        Text(g, LearnLabel(view), {kLearn.x, kLearn.y + 13, kLearn.width, 24}, 15, can ? kLight : kSoftInk, Face::Ink,
             StringAlignmentCenter);
        Text(g, Say(Phrase::Keys), {60, 673, 600, 20}, 12, kSoftInk, Face::Ink);
    }
}

Place PlaceOf(int, const Place& classic) {
    const bool left = classic.x < kMiddle;
    const float along = (classic.x - (left ? kClassicLeft : kClassicLeft + kClassicWidth)) / kClassicWidth;
    return {(left ? kLeftPage : kRightPage) + along * kPageWidth, classic.y - 2};
}

Image PaintPanel(const View& view, float scale) {
    if (g_blank.pixels.empty() || g_blankScale != scale) {
        g_blankScale = scale;
        g_blank = Paint(kPanel, scale, [](Graphics& g) {
            Book(g);
            const Color blot(26, 90, 20, 8);
            Picture(g, Art::kSplatter, {16, 19, 486, 234}, {900, 360, 330, 180}, &blot);
            // A strip of paper clipped over both pages.
            Picture(g, Art::kStrip, {14, 1, 838, 247}, {36, 560, 1208, 142}, nullptr, 1.3f);
            Picture(g, Art::kClip, {36, 11, 54, 107}, {617, 536, 46, 91});
        });
    }
    return Paint(kPanel, scale, [&](Graphics& g) {
        Header(g, view);
        for (int branch = 0; branch < static_cast<int>(std::size(kBranches)); ++branch) {
            const float page = branch < 2 ? kLeftPage : kRightPage;
            Text(g, Say(kBranches[branch]), {page + static_cast<float>(branch % 2) * kPageWidth / 2, 91, kPageWidth / 2, 24},
                 15, kInk, Face::Heading, StringAlignmentCenter);
        }
        for (const bool open : {false, true}) {
            for (int skill = 0; skill < kSkillCount; ++skill) {
                const int needs = InfoOf(skill).needs;
                if (needs >= 0 && (view.progress.ranks[needs] > 0) == open) {
                    Link(g, Panel::PlaceOf(needs, Style::Notebook), Panel::PlaceOf(skill, Style::Notebook), open, skill * 5);
                }
            }
        }
        for (int skill = 0; skill < kSkillCount; ++skill) {
            Node(g, view, skill);
        }
        Details(g, view);
    }, &g_blank);
}

void Forget() { g_blank = {}; }

Image PaintToast(int level, const wchar_t* key, float scale) {
    return Paint(kToast, scale, [&](Graphics& g) {
        Picture(g, Art::kStrip, {14, 1, 838, 247}, {kToast.x, kToast.y, kToast.width, kToast.height}, nullptr, 1.3f);
        Text(g, Say(Phrase::NewLevel, {std::to_wstring(level)}), {kToast.x, kToast.y + 11, kToast.width, 30}, 20, kRed,
             Face::Heading, StringAlignmentCenter);
        Text(g, Say(Phrase::OpenWith, {key}), {kToast.x, kToast.y + 41, kToast.width, 24}, 14.5f, kInk, Face::Ink,
             StringAlignmentCenter);
    });
}

Image PaintFeed(const std::vector<FeedLine>& lines, float scale) {
    return Paint(kFeed, scale, [&](Graphics& g) {
        float top = kFeed.y;
        for (const FeedLine& line : lines) {
            std::wstring label = line.label;
            if (line.count > 1) {
                label += L"  ×" + std::to_wstring(line.count);
            }
            const std::wstring xp = line.xp > 0 ? L"+" + std::to_wstring(line.xp) : L"";
            const float right = line.xp > 0 ? 306.0f : 366.0f;
            const auto font = MakeFont(Face::Ink, 16);
            RectF taken;
            g.MeasureString(label.c_str(), -1, font.get(), PointF(0, 0), &taken);
            // The stain the HUD writes on, no longer than the words.
            const float left = std::max(0.0f, right - taken.Width - 14);
            Picture(g, Art::kStain, {3, 3, 200, 59}, {kFeed.x + left, top + 1, 376 - left, kFeedRow - 2});
            Text(g, label, {kFeed.x, top + 6, right, kFeedRow - 6}, 16, kLight, Face::Ink, StringAlignmentFar);
            Text(g, xp, {kFeed.x + 306, top + 5, 60, kFeedRow - 5}, 17, Color(255, 240, 186, 92), Face::Ink,
                 StringAlignmentFar);
            top += kFeedRow;
        }
    });
}

Image PaintCursor(float scale) {
    // The game's own; its tip is where the picture begins.
    return Paint({0, 0, kCursorSize, kCursorSize}, scale,
                 [](Graphics& g) { Picture(g, Art::kArrow, {2, 3, 26, 26}, {0, 0, kCursorSize, kCursorSize}); });
}

}
