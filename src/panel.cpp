#include "panel.h"

#include "progress.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <string>

#include <objidl.h>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

namespace SkillTree::Panel {

namespace {
    using namespace Gdiplus;

    struct Place {
        float x, y;
    };
    constexpr float kLeft = 60.0f;
    constexpr float kColumn = 145.0f;
    constexpr float kBranch = 2 * kColumn;
    constexpr Phrase kBranches[] = {Phrase::Survival, Phrase::Movement, Phrase::Combat, Phrase::Scouting};

    // A branch is two columns wide, with its first skill between them.
    constexpr Place At(float column, int row) { return {kLeft + kColumn * (column + 0.5f), 150.0f + 108.0f * row}; }
    constexpr Place kNodes[] = {
        At(0.5f, 0), At(0, 1), At(0, 2), At(0, 3), At(1, 1), At(1, 2), At(1, 3),  // survival
        At(2.5f, 0), At(2, 1), At(2, 2), At(3, 1), At(3, 2), At(3, 3),             // movement
        At(4.5f, 0), At(4, 1), At(4, 2), At(5, 1), At(5, 2),                       // combat
        At(6.5f, 0), At(6, 1), At(6, 2), At(7, 1),                                 // scouting
    };
    static_assert(std::size(kNodes) == kSkillCount);
    constexpr float kNodeRadius = 25.0f;

    const Color kBack(245, 24, 21, 17);
    const Color kEdge(255, 112, 90, 56);
    const Color kText(255, 236, 226, 205);
    const Color kFaint(255, 158, 146, 124);
    const Color kGold(255, 226, 168, 66);
    const Color kDark(255, 48, 42, 33);
    const Color kOff(255, 92, 84, 70);

    void StartGdiplus() {
        static const bool started = [] {
            ULONG_PTR token = 0;
            const GdiplusStartupInput input;
            return GdiplusStartup(&token, &input, nullptr) == Ok;
        }();
        (void)started;
    }

    // Paints `area` of the space, at `scale` pixels to its unit.
    Image Paint(const Rect& area, float scale, const std::function<void(Graphics&)>& draw) {
        StartGdiplus();
        Image image;
        image.width = std::max(1, static_cast<int>(std::ceil(area.width * scale)));
        image.height = std::max(1, static_cast<int>(std::ceil(area.height * scale)));
        image.pixels.assign(static_cast<size_t>(image.width) * image.height, 0);
        Bitmap bitmap(image.width, image.height, image.width * 4, PixelFormat32bppPARGB,
                      reinterpret_cast<BYTE*>(image.pixels.data()));
        Graphics g(&bitmap);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g.ScaleTransform(scale, scale);
        g.TranslateTransform(-area.x, -area.y);
        draw(g);
        g.Flush(FlushIntentionSync);
        return image;
    }

    void Text(Graphics& g, const std::wstring& text, const Rect& box, float size, const Color& color,
              bool bold = false, StringAlignment align = StringAlignmentNear) {
        const FontFamily family(L"Segoe UI");
        const Font font(&family, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        const SolidBrush brush(color);
        StringFormat format;
        format.SetAlignment(align);
        g.DrawString(text.c_str(), -1, &font, RectF(box.x, box.y, box.width, box.height), &format, &brush);
    }

    void Box(Graphics& g, const Rect& box, const Color& fill, const Color& edge) {
        const SolidBrush brush(fill);
        const Pen pen(edge, 1.5f);
        g.FillRectangle(&brush, box.x, box.y, box.width, box.height);
        g.DrawRectangle(&pen, box.x, box.y, box.width, box.height);
    }

    // Drawn within 22 units of the middle, then brought to the size of a node.
    void Icon(Graphics& g, int skill, const Place& at, const Color& color, const Color& behind) {
        const GraphicsState state = g.Save();
        g.TranslateTransform(at.x, at.y);
        g.ScaleTransform(0.66f, 0.66f);
        const SolidBrush brush(color);
        const SolidBrush hole(behind);
        Pen pen(color, 4.5f);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        pen.SetLineJoin(LineJoinRound);
        const auto line = [&](std::initializer_list<PointF> points) {
            g.DrawLines(&pen, points.begin(), static_cast<INT>(points.size()));
        };
        const auto shape = [&](std::initializer_list<PointF> points) {
            g.FillPolygon(&brush, points.begin(), static_cast<INT>(points.size()));
        };
        // Bezier curves end to end, closed and filled.
        const auto curve = [&](std::initializer_list<PointF> points) {
            GraphicsPath path;
            path.AddBeziers(points.begin(), static_cast<INT>(points.size()));
            path.CloseFigure();
            g.FillPath(&brush, &path);
        };
        switch (skill) {
            case kVitality:  // a shield
                curve({{0, -22}, {6, -17}, {13, -15}, {19, -14}, {19, 6}, {12, 16}, {0, 23}, {-12, 16}, {-19, 6},
                       {-19, -14}, {-13, -15}, {-6, -17}, {0, -22}});
                break;
            case kRecovery:  // a clock
                g.DrawEllipse(&pen, -19.0f, -19.0f, 38.0f, 38.0f);
                line({{0, -11}, {0, 0}, {8, 5}});
                break;
            case kSurgeon:  // a cross
                g.FillRectangle(&brush, -6.0f, -20.0f, 12.0f, 40.0f);
                g.FillRectangle(&brush, -20.0f, -6.0f, 40.0f, 12.0f);
                break;
            case kSecondWind:  // a heart
                curve({{0, 20}, {-28, -1}, {-22, -20}, {-11, -19}, {-5, -19}, {-1, -14}, {0, -11}, {1, -14}, {5, -19},
                       {11, -19}, {22, -20}, {28, -1}, {0, 20}});
                break;
            case kFireproof: {  // a flame
                curve({{2, -23}, {4, -12}, {17, -5}, {16, 8}, {15, 17}, {8, 22}, {0, 22}, {-9, 22}, {-16, 16},
                       {-16, 7}, {-16, 0}, {-11, -4}, {-9, -10}, {-7, -7}, {-6, -5}, {-5, -3}, {-1, -8}, {2, -14},
                       {2, -23}});
                GraphicsPath heart;
                const PointF inner[] = {{1, 2}, {2, 7}, {7, 9}, {7, 14}, {7, 18}, {4, 20}, {0, 20}, {-4, 20}, {-7, 18},
                                        {-7, 14}, {-7, 9}, {0, 8}, {1, 2}};
                heart.AddBeziers(inner, static_cast<INT>(std::size(inner)));
                g.FillPath(&hole, &heart);
                break;
            }
            case kBlastproof:  // a bomb
                g.FillEllipse(&brush, -19.0f, -10.0f, 32.0f, 32.0f);
                line({{6, -7}, {11, -13}, {17, -12}});
                g.FillEllipse(&brush, 15.0f, -21.0f, 7.0f, 7.0f);
                break;
            case kImmunity:  // a mosquito struck out
                g.FillEllipse(&brush, -5.0f, -14.0f, 10.0f, 10.0f);
                g.FillEllipse(&brush, -3.5f, -5.0f, 7.0f, 23.0f);
                pen.SetWidth(2.5f);
                line({{0, -14}, {0, -22}});
                g.DrawEllipse(&pen, -19.0f, -7.0f, 16.0f, 8.0f);
                g.DrawEllipse(&pen, 3.0f, -7.0f, 16.0f, 8.0f);
                line({{-3, 5}, {-13, 9}, {-15, 17}});
                line({{3, 5}, {13, 9}, {15, 17}});
                pen.SetWidth(4.0f);
                line({{-18, 19}, {18, -19}});
                break;
            case kStamina:  // lightning
                shape({{5, -23}, {-14, 4}, {-2, 4}, {-6, 23}, {14, -6}, {2, -6}});
                break;
            case kRest:  // a hot cup
                curve({{-18, -3}, {-18, -3}, {12, -3}, {12, -3}, {12, 14}, {7, 20}, {-3, 20}, {-13, 20}, {-18, 14},
                       {-18, -3}});
                g.DrawArc(&pen, 5.0f, 0.0f, 14.0f, 12.0f, -90.0f, 180.0f);
                line({{-10, -11}, {-10, -19}});
                line({{-3, -11}, {-3, -19}});
                line({{4, -11}, {4, -19}});
                break;
            case kMovingTarget:  // a runner
                g.FillEllipse(&brush, 5.0f, -23.0f, 10.0f, 10.0f);
                line({{4, -9}, {-3, 4}, {6, 10}, {3, 21}});
                line({{-3, 4}, {-8, 13}, {-18, 13}});
                line({{-13, -2}, {-8, -10}, {4, -9}, {9, -1}, {17, -3}});
                break;
            case kJump:  // up from the ground
                line({{0, 11}, {0, -19}});
                line({{-12, -8}, {0, -20}, {12, -8}});
                line({{-16, 20}, {16, 20}});
                break;
            case kLanding:  // a parachute
                curve({{-21, -3}, {-20, -28}, {20, -28}, {21, -3}, {12, -8}, {8, -8}, {0, -3}, {-8, -8}, {-12, -8},
                       {-21, -3}});
                pen.SetWidth(2.5f);
                line({{-20, -2}, {0, 17}, {20, -2}});
                line({{0, -2}, {0, 17}});
                g.FillEllipse(&brush, -5.0f, 13.0f, 10.0f, 10.0f);
                break;
            case kSwimmer:  // a swimmer over the waves
                g.FillEllipse(&brush, 7.0f, -10.0f, 11.0f, 11.0f);
                line({{-17, 3}, {-3, -4}, {-9, -15}, {5, -18}});
                pen.SetWidth(3.5f);
                for (const float y : {10.0f, 18.0f}) {
                    g.DrawBezier(&pen, -20.0f, y, -13.0f, y - 7, -7.0f, y + 7, 0.0f, y);
                    g.DrawBezier(&pen, 0.0f, y, 7.0f, y - 7, 13.0f, y + 7, 20.0f, y);
                }
                break;
            case kAdrenaline:  // a heartbeat
                line({{-22, 2}, {-12, 2}, {-6, -17}, {3, 18}, {9, 2}, {22, 2}});
                break;
            case kColdBlood:  // a sight
                g.DrawEllipse(&pen, -14.0f, -14.0f, 28.0f, 28.0f);
                line({{0, -22}, {0, -9}});
                line({{0, 9}, {0, 22}});
                line({{-22, 0}, {-9, 0}});
                line({{9, 0}, {22, 0}});
                break;
            case kGunsmith: {  // a wrench
                pen.SetWidth(8.0f);
                line({{-14, 15}, {6, -5}});
                g.FillEllipse(&brush, -1.0f, -21.0f, 22.0f, 22.0f);
                const PointF jaw[] = {{7, -9}, {13, -3}, {27, -17}, {17, -27}};
                g.FillPolygon(&hole, jaw, 4);
                g.FillEllipse(&hole, -16.5f, 12.5f, 5.0f, 5.0f);
                break;
            }
            case kButcher:  // a machete
                curve({{-9, 6}, {-9, 6}, {12, -18}, {12, -18}, {16, -22}, {22, -20}, {21, -13}, {20, -6}, {8, 5},
                       {-3, 13}, {-3, 13}, {-9, 6}, {-9, 6}});
                pen.SetWidth(7.0f);
                line({{-10, 13}, {-17, 20}});
                break;
            case kFury: {  // a clenched fist
                pen.SetWidth(7.0f);
                for (const float x : {-12.0f, -4.0f, 4.0f, 12.0f}) {
                    line({{x, -13}, {x, 2}});
                }
                shape({{-15.5f, 1}, {15.5f, 1}, {15.5f, 9}, {10, 15}, {10, 22}, {-9, 22}, {-9, 15}, {-15.5f, 9}});
                Pen thumb(behind, 2.5f);
                const PointF fold[] = {{-16, 1}, {4, 1}, {7, 5}, {4, 9}, {-5, 9}};
                g.DrawLines(&thumb, fold, 5);
                break;
            }
            case kUnseen:  // an eye struck out
                g.DrawBezier(&pen, -21.0f, 0.0f, -10.0f, -17.0f, 10.0f, -17.0f, 21.0f, 0.0f);
                g.DrawBezier(&pen, -21.0f, 0.0f, -10.0f, 17.0f, 10.0f, 17.0f, 21.0f, 0.0f);
                g.FillEllipse(&brush, -6.0f, -6.0f, 12.0f, 12.0f);
                line({{-15, 18}, {15, -18}});
                break;
            case kShadow:  // the moon
                curve({{8, -21}, {-28, -20}, {-28, 22}, {10, 20}, {13, 20}, {16, 18}, {18, 15}, {-6, 16}, {-10, -10},
                       {8, -21}});
                break;
            case kPathfinder:  // a compass
                g.DrawEllipse(&pen, -20.0f, -20.0f, 40.0f, 40.0f);
                shape({{11, -11}, {4, 4}, {-11, 11}, {-4, -4}});
                break;
            case kLuck: {  // a diamond
                shape({{-11, -16}, {11, -16}, {21, -4}, {0, 20}, {-21, -4}});
                Pen cut(behind, 2.5f);
                const PointF girdle[] = {{-21, -4}, {21, -4}};
                const PointF facets[] = {{-11, -16}, {-7, -4}, {0, 20}, {7, -4}, {11, -16}};
                const PointF table[] = {{-7, -4}, {0, -16}, {7, -4}};
                g.DrawLines(&cut, girdle, 2);
                g.DrawLines(&cut, facets, 5);
                g.DrawLines(&cut, table, 3);
                break;
            }
        }
        g.Restore(state);
    }

    void Node(Graphics& g, const View& view, int skill) {
        const SkillInfo& info = InfoOf(skill);
        const Place& at = kNodes[skill];
        const int rank = view.progress.ranks[skill];
        const bool locked = rank == 0 && (ObstacleTo(view.progress, skill) == Obstacle::Locked ||
                                          ObstacleTo(view.progress, skill) == Obstacle::LowLevel);
        const float r = kNodeRadius;

        const Color back = rank > 0 ? Color(255, 84, 62, 26) : kDark;
        const SolidBrush fill(back);
        const Pen edge(rank > 0 ? kGold : locked ? kOff : kFaint, 2.5f);
        g.FillEllipse(&fill, at.x - r, at.y - r, 2 * r, 2 * r);
        g.DrawEllipse(&edge, at.x - r, at.y - r, 2 * r, 2 * r);
        if (view.selected == skill) {
            const Pen ring(kText, 2.0f);
            g.DrawEllipse(&ring, at.x - r - 5, at.y - r - 5, 2 * r + 10, 2 * r + 10);
        }
        Icon(g, skill, at, rank > 0 ? kGold : locked ? kOff : kText, back);

        Text(g, WordsOf(skill).name, {at.x - 85, at.y + r + 3, 170, 20}, 12.5f, locked ? kFaint : kText, true,
             StringAlignmentCenter);
        const float left = at.x - (info.ranks * 15 - 4) / 2.0f;
        for (int i = 0; i < info.ranks; ++i) {
            const SolidBrush pip(i < rank ? kGold : kOff);
            g.FillRectangle(&pip, left + i * 15, at.y + r + 24, 11.0f, 5.0f);
        }
    }

    // From under the label of a skill to the top of the one it opens.
    void Link(Graphics& g, const Place& from, const Place& to, bool open) {
        const Pen pen(open ? kGold : kOff, 2.5f);
        const float bend = from.y + kNodeRadius + 40;
        const PointF points[] = {{from.x, bend - 5}, {from.x, bend}, {to.x, bend}, {to.x, to.y - kNodeRadius - 6}};
        g.DrawLines(&pen, points, static_cast<INT>(std::size(points)));
    }

    void Details(Graphics& g, const View& view) {
        const SkillInfo& info = InfoOf(view.selected);
        const SkillWords& words = WordsOf(view.selected);
        const int rank = view.progress.ranks[view.selected];
        const int level = LevelFor(view.progress.xp);
        Text(g, words.name, {60, 569, 330, 30}, 22, kText, true);
        Text(g, Say(Phrase::Rank, {std::to_wstring(rank), std::to_wstring(info.ranks)}), {390, 576, 110, 22}, 15,
             kFaint, false, StringAlignmentFar);
        Text(g, words.about, {60, 602, 440, 66}, 16, kText);
        for (int i = 0; i < info.ranks; ++i) {
            const float y = 574.0f + i * 29;
            const int needed = LevelNeeded(view.selected, i + 1);
            const bool tooEarly = i >= rank && needed > level;
            const Color& color = i < rank ? kGold : i == rank ? kText : kFaint;
            Text(g, std::to_wstring(i + 1) + L".  " + words.effects[i], {530, y, tooEarly ? 295.0f : 390.0f, 26}, 16, color,
                 i < rank);
            if (tooEarly) {
                Text(g, Say(Phrase::FromLevel, {std::to_wstring(needed)}), {825, y + 1, 95, 24}, 14, kFaint, false, StringAlignmentFar);
            }
        }

        const Obstacle obstacle = ObstacleTo(view.progress, view.selected);
        std::wstring label;
        switch (obstacle) {
            case Obstacle::None: label = Say(Phrase::Learn); break;
            case Obstacle::Maxed: label = Say(Phrase::Learnt); break;
            case Obstacle::Locked: label = Say(Phrase::First, {WordsOf(info.needs).name}); break;
            case Obstacle::LowLevel:
                label = Say(Phrase::Available, {std::to_wstring(LevelNeeded(view.selected, rank + 1))});
                break;
            case Obstacle::NoPoints: label = Say(Phrase::NoPoints); break;
        }
        const bool can = obstacle == Obstacle::None;
        Box(g, kLearn, can ? (view.overLearn ? Color(255, 244, 192, 96) : kGold) : kDark, can ? kGold : kOff);
        Text(g, label, {kLearn.x, kLearn.y + 11, kLearn.width, 28}, 16, can ? Color(255, 28, 22, 12) : kFaint, true,
             StringAlignmentCenter);
    }
}

Fit::Fit(float width, float height) {
    scale = std::min(width / kWidth, height / kHeight);
    left = (width - kWidth * scale) / 2;
    top = (height - kHeight * scale) / 2;
}

int SkillAt(float x, float y) {
    for (int skill = 0; skill < kSkillCount; ++skill) {
        if (std::hypot(x - kNodes[skill].x, y - kNodes[skill].y) <= kNodeRadius + 6) {
            return skill;
        }
    }
    return -1;
}

int Neighbour(int skill, int right, int down) {
    if (right == 0 && down == 0) {
        return skill;
    }
    const Place& from = kNodes[skill];
    int best = skill;
    float least = 0.0f;
    for (int other = 0; other < kSkillCount; ++other) {
        const float dx = kNodes[other].x - from.x;
        const float dy = kNodes[other].y - from.y;
        const float along = right != 0 ? dx * right : dy * down;
        const float aside = std::abs(right != 0 ? dy : dx);
        // Up and down keep to the branch; sideways reaches as far as it takes.
        if (along <= 0.0f || (right == 0 && aside > kColumn)) {
            continue;
        }
        const float reach = along + 3 * aside;
        if (best == skill || reach < least) {
            best = other;
            least = reach;
        }
    }
    return best;
}

Image PaintPanel(const View& view, float scale) {
    return Paint(kPanel, scale, [&](Graphics& g) {
        const int xp = view.progress.xp;
        const int level = LevelFor(xp);
        const int points = PointsLeft(view.progress);
        Box(g, {kPanel.x + 1, kPanel.y + 1, kPanel.width - 2, kPanel.height - 2}, kBack, kEdge);

        const bool last = level >= kMaxLevel;
        const int need = XpToNext(level);
        const int into = last ? need : xp - XpAtLevel(level);
        Text(g, Say(Phrase::Title), {60, 28, 180, 40}, 28, kText, true);
        Text(g, Say(Phrase::Level, {std::to_wstring(level)}), {240, 39, 200, 26}, 17, kText);
        Text(g, last ? Say(Phrase::LastLevel, {std::to_wstring(xp)})
                     : Say(Phrase::ToNext, {std::to_wstring(into), std::to_wstring(need)}),
             {460, 39, 400, 26}, 17, kFaint, false, StringAlignmentFar);
        Text(g, Say(Phrase::Points, {std::to_wstring(points)}), {900, 34, 320, 30}, 20, points > 0 ? kGold : kFaint, true,
             StringAlignmentFar);
        const SolidBrush track(kDark);
        const SolidBrush done(kGold);
        g.FillRectangle(&track, 64.0f, 72.0f, 1152.0f, 8.0f);
        g.FillRectangle(&done, 64.0f, 72.0f, 1152.0f * into / need, 8.0f);

        const Pen between(kDark, 1.0f);
        float left = kLeft;
        for (const Phrase branch : kBranches) {
            Text(g, Say(branch), {left, 90, kBranch, 24}, 15, kGold, true, StringAlignmentCenter);
            if (left > kLeft) {
                g.DrawLine(&between, left, 96.0f, left, 552.0f);
            }
            left += kBranch;
        }
        // The open links last: they share a stretch with the others.
        for (const bool open : {false, true}) {
            for (int skill = 0; skill < kSkillCount; ++skill) {
                const int needs = InfoOf(skill).needs;
                if (needs >= 0 && (view.progress.ranks[needs] > 0) == open) {
                    Link(g, kNodes[needs], kNodes[skill], open);
                }
            }
        }
        for (int skill = 0; skill < kSkillCount; ++skill) {
            Node(g, view, skill);
        }
        const Pen divider(kOff, 1.0f);
        g.DrawLine(&divider, 60.0f, 562.0f, 1220.0f, 562.0f);
        Details(g, view);
        Text(g, Say(Phrase::Keys), {60, 672, 600, 22}, 13, kFaint);
    });
}

Image PaintToast(int level, const wchar_t* key, float scale) {
    return Paint(kToast, scale, [&](Graphics& g) {
        Box(g, {kToast.x + 1, kToast.y + 1, kToast.width - 2, kToast.height - 2}, kBack, kGold);
        Text(g, Say(Phrase::NewLevel, {std::to_wstring(level)}), {kToast.x, kToast.y + 9, kToast.width, 30}, 21, kGold,
             true, StringAlignmentCenter);
        Text(g, Say(Phrase::OpenWith, {key}), {kToast.x, kToast.y + 40, kToast.width, 24}, 15, kText,
             false, StringAlignmentCenter);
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
            // Not everything told of brings experience.
            const std::wstring xp = line.xp > 0 ? L"+" + std::to_wstring(line.xp) : L"";
            const float width = line.xp > 0 ? 312.0f : 378.0f;
            // A shadow, for there is no box to read it against.
            for (const bool shadow : {true, false}) {
                const float off = shadow ? 1.5f : 0.0f;
                const Color dark(210, 0, 0, 0);
                // The numbers keep to the edge, in a column.
                Text(g, label, {kFeed.x + off, top + 1 + off, width, kFeedRow}, 18, shadow ? dark : kText, true,
                     StringAlignmentFar);
                Text(g, xp, {kFeed.x + 314 + off, top + off, 64, kFeedRow}, 20, shadow ? dark : kGold, true,
                     StringAlignmentFar);
            }
            top += kFeedRow;
        }
    });
}

Image PaintCursor(float scale) {
    return Paint({0, 0, kCursorSize, kCursorSize}, scale, [](Graphics& g) {
        const PointF arrow[] = {{1, 1}, {1, 20}, {6, 15.5f}, {9.5f, 23}, {13, 21.5f}, {9.8f, 14}, {16.5f, 14}};
        const SolidBrush fill(kText);
        const Pen edge(Color(255, 20, 16, 10), 1.6f);
        g.FillPolygon(&fill, arrow, static_cast<INT>(std::size(arrow)));
        g.DrawPolygon(&edge, arrow, static_cast<INT>(std::size(arrow)));
    });
}

}
