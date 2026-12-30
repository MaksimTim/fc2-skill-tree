#include "paint.h"

#include <algorithm>
#include <cmath>
#include <iterator>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace SkillTree::Panel {

using namespace Gdiplus;

namespace {
    void StartGdiplus() {
        static const bool started = [] {
            ULONG_PTR token = 0;
            const GdiplusStartupInput input;
            return GdiplusStartup(&token, &input, nullptr) == Ok;
        }();
        (void)started;
    }

    // The headings' font, which is a resource of this module.
    const FontFamily* HeadingFamily() {
        static const FontFamily* const family = []() -> const FontFamily* {
            const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
            const HRSRC found = FindResourceW(module, L"HEADING_FONT", MAKEINTRESOURCEW(10));
            const HGLOBAL loaded = found != nullptr ? LoadResource(module, found) : nullptr;
            const void* bytes = loaded != nullptr ? LockResource(loaded) : nullptr;
            // Both are kept for good: GDI+ must not be called as the module is unloaded.
            auto* fonts = new PrivateFontCollection;
            auto* one = new FontFamily;
            int count = 0;
            const bool ready = bytes != nullptr &&
                               fonts->AddMemoryFont(bytes, static_cast<INT>(SizeofResource(module, found))) == Ok &&
                               fonts->GetFamilies(1, one, &count) == Ok && count == 1;
            return ready ? one : nullptr;
        }();
        return family;
    }
}

Image Paint(const Rect& area, float scale, const std::function<void(Graphics&)>& draw, const Image* over) {
    StartGdiplus();
    Image image;
    image.width = std::max(1, static_cast<int>(std::ceil(area.width * scale)));
    image.height = std::max(1, static_cast<int>(std::ceil(area.height * scale)));
    if (over != nullptr && over->width == image.width && over->height == image.height) {
        image.pixels = over->pixels;
    } else {
        image.pixels.assign(static_cast<size_t>(image.width) * image.height, 0);
    }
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

std::unique_ptr<Font> MakeFont(Face face, float size) {
    StartGdiplus();
    if (face == Face::Heading && HeadingFamily() != nullptr) {
        return std::make_unique<Font>(HeadingFamily(), size, FontStyleRegular, UnitPixel);
    }
    const bool paper = face == Face::Ink || face == Face::Heading;
    const FontFamily family(paper ? L"Arial" : L"Segoe UI");
    return std::make_unique<Font>(&family, size, face == Face::Plain ? FontStyleRegular : FontStyleBold, UnitPixel);
}

void Text(Graphics& g, const std::wstring& text, const Rect& box, float size, const Color& color, Face face,
          StringAlignment align) {
    const auto font = MakeFont(face, size);
    const SolidBrush brush(color);
    StringFormat format;
    format.SetAlignment(align);
    g.DrawString(text.c_str(), -1, font.get(), RectF(box.x, box.y, box.width, box.height), &format, &brush);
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
        case kSilentKill:  // a dagger, point down
            shape({{-6, -6}, {6, -6}, {5, 13}, {0, 23}, {-5, 13}});
            line({{-13, -7}, {13, -7}});
            pen.SetWidth(6.0f);
            line({{0, -9}, {0, -19}});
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

}
