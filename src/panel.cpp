#include "panel.h"

#include "art.h"
#include "notebook.h"
#include "paint.h"
#include "progress.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

namespace SkillTree::Panel {

namespace {
    using namespace Gdiplus;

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
        At(6.5f, 0), At(6, 1), At(6, 2), At(6, 3), At(7, 1),                       // scouting
    };
    static_assert(std::size(kNodes) == kSkillCount);

    // Of the size that would fill the window: the frame behind it goes all the way round.
    constexpr float kNotebookShare = 0.93f;

    const Color kBack(245, 24, 21, 17);
    const Color kEdge(255, 112, 90, 56);
    const Color kText(255, 236, 226, 205);
    const Color kFaint(255, 158, 146, 124);
    const Color kGold(255, 226, 168, 66);
    const Color kDark(255, 48, 42, 33);
    const Color kOff(255, 92, 84, 70);

    void Box(Graphics& g, const Rect& box, const Color& fill, const Color& edge) {
        const SolidBrush brush(fill);
        const Pen pen(edge, 1.5f);
        g.FillRectangle(&brush, box.x, box.y, box.width, box.height);
        g.DrawRectangle(&pen, box.x, box.y, box.width, box.height);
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

        Text(g, WordsOf(skill).name, {at.x - 85, at.y + r + 3, 170, 20}, 12.5f, locked ? kFaint : kText, Face::Bold,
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
        Text(g, words.name, {60, 569, 330, 30}, 22, kText, Face::Bold);
        Text(g, Say(Phrase::Rank, {std::to_wstring(rank), std::to_wstring(info.ranks)}), {390, 576, 110, 22}, 15,
             kFaint, Face::Plain, StringAlignmentFar);
        Text(g, words.about, {60, 602, 440, 66}, 16, kText);
        for (int i = 0; i < info.ranks; ++i) {
            const float y = 574.0f + i * 29;
            const int needed = LevelNeeded(view.selected, i + 1);
            const bool tooEarly = i >= rank && needed > level;
            const Color& color = i < rank ? kGold : i == rank ? kText : kFaint;
            Text(g, std::to_wstring(i + 1) + L".  " + words.effects[i], {530, y, tooEarly ? 295.0f : 390.0f, 26}, 16, color,
                 i < rank ? Face::Bold : Face::Plain);
            if (tooEarly) {
                Text(g, Say(Phrase::FromLevel, {std::to_wstring(needed)}), {825, y + 1, 95, 24}, 14, kFaint, Face::Plain, StringAlignmentFar);
            }
        }

        const bool can = ObstacleTo(view.progress, view.selected) == Obstacle::None;
        Box(g, kLearn, can ? (view.overLearn ? Color(255, 244, 192, 96) : kGold) : kDark, can ? kGold : kOff);
        Text(g, LearnLabel(view), {kLearn.x, kLearn.y + 11, kLearn.width, 28}, 16, can ? Color(255, 28, 22, 12) : kFaint, Face::Bold,
             StringAlignmentCenter);
    }
}

std::wstring LearnLabel(const View& view) {
    const Obstacle obstacle = ObstacleTo(view.progress, view.selected);
    std::wstring label;
    switch (obstacle) {
        case Obstacle::None: label = Say(Phrase::Learn); break;
        case Obstacle::Maxed: label = Say(Phrase::Learnt); break;
        case Obstacle::Locked: label = Say(Phrase::First, {WordsOf(InfoOf(view.selected).needs).name}); break;
        case Obstacle::LowLevel:
            label = Say(Phrase::Available, {std::to_wstring(LevelNeeded(view.selected, view.progress.ranks[view.selected] + 1))});
            break;
        case Obstacle::NoPoints: label = Say(Phrase::NoPoints); break;
    }
    return label;
}

Fit::Fit(float width, float height, bool notebook) {
    scale = std::min(width / kWidth, height / kHeight);
    if (notebook) {
        scale *= kNotebookShare;
    }
    left = (width - kWidth * scale) / 2;
    top = (height - kHeight * scale) / 2;
}

Style StyleFor(Style wanted) { return Art::Loaded() ? wanted : Style::Classic; }

Rect PanelOf(Style style) { return style == Style::Notebook ? Notebook::kPanel : kPanel; }

Rect LearnOf(Style style) { return style == Style::Notebook ? Notebook::kLearn : kLearn; }

void Forget() { Notebook::Forget(); }

Place PlaceOf(int skill, Style style) {
    return style == Style::Notebook ? Notebook::PlaceOf(skill, kNodes[skill]) : kNodes[skill];
}

int SkillAt(float x, float y, Style style) {
    for (int skill = 0; skill < kSkillCount; ++skill) {
        const Place at = PlaceOf(skill, style);
        if (std::hypot(x - at.x, y - at.y) <= kNodeRadius + 6) {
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
    if (view.style == Style::Notebook) {
        return Notebook::PaintPanel(view, scale);
    }
    return Paint(kPanel, scale, [&](Graphics& g) {
        const int xp = view.progress.xp;
        const int level = LevelFor(xp);
        const int points = PointsLeft(view.progress);
        Box(g, {kPanel.x + 1, kPanel.y + 1, kPanel.width - 2, kPanel.height - 2}, kBack, kEdge);

        const bool last = level >= kMaxLevel;
        const int need = XpToNext(level);
        const int into = last ? need : xp - XpAtLevel(level);
        Text(g, Say(Phrase::Title), {60, 28, 180, 40}, 28, kText, Face::Bold);
        Text(g, Say(Phrase::Level, {std::to_wstring(level)}), {240, 39, 200, 26}, 17, kText);
        Text(g, last ? Say(Phrase::LastLevel, {std::to_wstring(xp)})
                     : Say(Phrase::ToNext, {std::to_wstring(into), std::to_wstring(need)}),
             {460, 39, 400, 26}, 17, kFaint, Face::Plain, StringAlignmentFar);
        Text(g, Say(Phrase::Points, {std::to_wstring(points)}), {900, 34, 320, 30}, 20, points > 0 ? kGold : kFaint, Face::Bold,
             StringAlignmentFar);
        const SolidBrush track(kDark);
        const SolidBrush done(kGold);
        g.FillRectangle(&track, 64.0f, 72.0f, 1152.0f, 8.0f);
        g.FillRectangle(&done, 64.0f, 72.0f, 1152.0f * into / need, 8.0f);

        const Pen between(kDark, 1.0f);
        float left = kLeft;
        for (const Phrase branch : kBranches) {
            Text(g, Say(branch), {left, 90, kBranch, 24}, 15, kGold, Face::Bold, StringAlignmentCenter);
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

Image PaintToast(int level, const wchar_t* key, Style style, float scale) {
    if (style == Style::Notebook) {
        return Notebook::PaintToast(level, key, scale);
    }
    return Paint(kToast, scale, [&](Graphics& g) {
        Box(g, {kToast.x + 1, kToast.y + 1, kToast.width - 2, kToast.height - 2}, kBack, kGold);
        Text(g, Say(Phrase::NewLevel, {std::to_wstring(level)}), {kToast.x, kToast.y + 9, kToast.width, 30}, 21, kGold, Face::Bold, StringAlignmentCenter);
        Text(g, Say(Phrase::OpenWith, {key}), {kToast.x, kToast.y + 40, kToast.width, 24}, 15, kText, Face::Plain, StringAlignmentCenter);
    });
}

Image PaintFeed(const std::vector<FeedLine>& lines, Style style, float scale) {
    if (style == Style::Notebook) {
        return Notebook::PaintFeed(lines, scale);
    }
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
                Text(g, label, {kFeed.x + off, top + 1 + off, width, kFeedRow}, 18, shadow ? dark : kText, Face::Bold,
                     StringAlignmentFar);
                Text(g, xp, {kFeed.x + 314 + off, top + off, 64, kFeedRow}, 20, shadow ? dark : kGold, Face::Bold,
                     StringAlignmentFar);
            }
            top += kFeedRow;
        }
    });
}

Image PaintCursor(Style style, float scale) {
    if (style == Style::Notebook) {
        return Notebook::PaintCursor(scale);
    }
    return Paint({0, 0, kCursorSize, kCursorSize}, scale, [](Graphics& g) {
        const PointF arrow[] = {{1, 1}, {1, 20}, {6, 15.5f}, {9.5f, 23}, {13, 21.5f}, {9.8f, 14}, {16.5f, 14}};
        const SolidBrush fill(kText);
        const Pen edge(Color(255, 20, 16, 10), 1.6f);
        g.FillPolygon(&fill, arrow, static_cast<INT>(std::size(arrow)));
        g.DrawPolygon(&edge, arrow, static_cast<INT>(std::size(arrow)));
    });
}

}
