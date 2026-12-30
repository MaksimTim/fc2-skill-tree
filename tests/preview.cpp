// Draws the overlay the way the game would have it drawn, on a device of its own.
#include "art.h"
#include "overlay.h"
#include "paint.h"
#include "progress.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <d3d9.h>
#include <objidl.h>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

using namespace SkillTree;

static int g_failed = 0;
#define CHECK(condition)                                          \
    do {                                                          \
        if (!(condition)) {                                       \
            std::printf("FAILED %d: %s\n", __LINE__, #condition); \
            ++g_failed;                                           \
        }                                                         \
    } while (false)

static std::vector<uint32_t> Read(IDirect3DDevice9* device, int width, int height) {
    std::vector<uint32_t> pixels(static_cast<size_t>(width) * height);
    IDirect3DSurface9* back = nullptr;
    IDirect3DSurface9* copy = nullptr;
    D3DLOCKED_RECT locked{};
    device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    // Read through a plain copy: a multisampled buffer cannot be read itself.
    IDirect3DSurface9* flat = nullptr;
    CHECK(SUCCEEDED(device->CreateRenderTarget(width, height, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &flat, nullptr)));
    CHECK(SUCCEEDED(device->StretchRect(back, nullptr, flat, nullptr, D3DTEXF_NONE)));
    device->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    CHECK(SUCCEEDED(device->GetRenderTargetData(flat, copy)));
    if (SUCCEEDED(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY))) {
        for (int y = 0; y < height; ++y) {
            std::memcpy(&pixels[static_cast<size_t>(y) * width], static_cast<uint8_t*>(locked.pBits) + y * locked.Pitch,
                        width * 4u);
        }
        copy->UnlockRect();
    }
    copy->Release();
    flat->Release();
    back->Release();
    return pixels;
}

static void Save(std::vector<uint32_t>& pixels, int width, int height, const wchar_t* path) {
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    Gdiplus::Bitmap bitmap(width, height, width * 4, PixelFormat32bppRGB, reinterpret_cast<BYTE*>(pixels.data()));
    CHECK(bitmap.Save(path, &png) == Gdiplus::Ok);
}

// The arrow keys reach every skill from the first.
static void Arrows() {
    std::vector<int> reached{0};
    for (size_t i = 0; i < reached.size(); ++i) {
        for (const auto& [right, down] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int next = Panel::Neighbour(reached[i], right, down);
            if (std::find(reached.begin(), reached.end(), next) == reached.end()) {
                reached.push_back(next);
            }
        }
    }
    CHECK(reached.size() == kSkillCount);
    CHECK(Panel::Neighbour(kVitality, 0, 1) == kRecovery && Panel::Neighbour(kVitality, 1, 0) == kStamina);
    CHECK(Panel::Neighbour(kRecovery, 1, 0) == kFireproof && Panel::Neighbour(kLuck, 1, 0) == kLuck);
    CHECK(Panel::Neighbour(kFury, 0, 1) == kButcher && Panel::Neighbour(kUnseen, 0, 1) == kShadow);
    CHECK(Panel::Neighbour(kShadow, 0, 1) == kSilentKill);
    CHECK(Panel::Neighbour(kSecondWind, 0, -1) == kSurgeon && Panel::Neighbour(kJump, 0, 0) == kJump);
}

// Every text of every language is no wider, and the longer ones no taller, than its place on the screen.
static void Fits(bool notebook) {
    using namespace Gdiplus;
    using Panel::Face;
    Bitmap bitmap(8, 8);
    Graphics g(&bitmap);
    const auto fits = [&](const std::wstring& text, float size, Face face, float width, float height) {
        const auto font = Panel::MakeFont(face, size);
        RectF taken;
        g.MeasureString(text.c_str(), -1, font.get(), RectF(0, 0, width, 1000), &taken);
        const bool ok = taken.Height <= height;
        if (!ok) {
            std::printf("does not fit, language %d, notebook %d: %ls\n", Spoken(), notebook, text.c_str());
        }
        return ok;
    };
    const Face plain = notebook ? Face::Ink : Face::Plain;
    const Face bold = notebook ? Face::Ink : Face::Bold;
    const Face heading = notebook ? Face::Heading : Face::Bold;
    // The classic size and width, or the notebook's.
    const auto of = [&](float classic, float other) { return notebook ? other : classic; };
    for (int language = 0; language < kLanguageCount; ++language) {
        Speak(static_cast<Language>(language));
        for (int skill = 0; skill < kSkillCount; ++skill) {
            const SkillWords& words = WordsOf(skill);
            CHECK(fits(words.name, of(12.5f, 12), bold, 170, 20));
            CHECK(fits(words.name, of(22, 21), bold, of(330, 420), 33));
            CHECK(fits(words.about, of(16, 15.5f), plain, of(440, 520), 66));
            CHECK(fits(Say(Phrase::First, {words.name}), of(16, 15), bold, Panel::kLearn.width, 28));
            for (int i = 0; i < InfoOf(skill).ranks; ++i) {
                const bool early = LevelNeeded(skill, i + 1) > 1;
                CHECK(fits(std::wstring(L"3.  ") + words.effects[i], of(16, 14.5f), plain,
                           early ? of(295, 440) : of(390, 550), of(26, 24)));
            }
        }
        CHECK(fits(Say(Phrase::Title), of(28, 30), heading, of(180, 260), 44));
        CHECK(fits(Say(Phrase::Rank, {L"3", L"3"}), of(15, 14), plain, 110, 22));
        CHECK(fits(Say(Phrase::FromLevel, {L"10"}), of(14, 13), plain, 95, 24));
        CHECK(fits(Say(Phrase::Available, {L"10"}), of(16, 15), bold, Panel::kLearn.width, 28));
        CHECK(fits(Say(Phrase::Learn), of(16, 15), bold, Panel::kLearn.width, 28));
        CHECK(fits(Say(Phrase::Points, {L"39"}), of(20, 19), bold, of(320, 290), 30));
        CHECK(fits(Say(Phrase::Level, {L"40"}), of(17, 19), plain, of(200, 190), 28));
        CHECK(fits(Say(Phrase::LastLevel, {L"100000"}), of(17, 15), plain, of(400, 360), 26));
        CHECK(fits(Say(Phrase::ToNext, {L"2740", L"2740"}), of(17, 15), plain, of(400, 360), 26));
        CHECK(fits(Say(Phrase::Keys), of(13, 12), plain, 600, 22));
        CHECK(fits(Say(Phrase::NewLevel, {L"40"}), of(21, 20), heading, Panel::kToast.width, 34));
        for (const Phrase branch : {Phrase::Survival, Phrase::Movement, Phrase::Combat, Phrase::Scouting}) {
            CHECK(fits(Say(branch), 15, heading, 270, 28));
        }
        for (int phrase = static_cast<int>(Phrase::Kill); phrase < static_cast<int>(Phrase::Count); ++phrase) {
            CHECK(fits(std::wstring(Say(static_cast<Phrase>(phrase))) + L"  ×10", of(18, 16), bold, of(312, 306), 30));
        }
    }
}

int main(int argc, char** argv) {
    Arrows();
    const bool notebook = argc > 1 && Art::Load(argv[1]);
    if (!notebook) {
        std::printf("SKIPPED: the notebook look, for there is no Far Cry 2 at '%s'\n", argc > 1 ? argv[1] : "");
    }
    for (const Panel::Style style : {Panel::Style::Classic, Panel::Style::Notebook}) {
        for (int skill = 0; skill < kSkillCount; ++skill) {
            const Panel::Place at = Panel::PlaceOf(skill, style);
            CHECK(Panel::SkillAt(at.x, at.y, style) == skill);
        }
    }
    ULONG_PTR token = 0;
    const Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);
    Fits(false);
    Fits(true);
    const HWND window = CreateWindowA("STATIC", "preview", WS_OVERLAPPEDWINDOW, 0, 0, 640, 480, nullptr, nullptr,
                                      nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (d3d == nullptr) {
        std::printf("no Direct3D 9 here\n");
        return 1;
    }

    constexpr struct {
        int width, height;
        bool open;
        const wchar_t* path;
        bool smooth = false;  // multisampled, as the game may be
        Language language = kRussian;
        Panel::Style style = Panel::Style::Classic;
    } kShots[] = {{1920, 1080, true, L"preview_1080.png"},
                  {1024, 768, true, L"preview_4x3.png"},
                  {3840, 2160, true, L"preview_4k.png"},
                  {1920, 1080, false, L"preview_toast.png"},
                  {2560, 1080, false, L"preview_wide.png"},
                  {3440, 1440, true, L"preview_msaa.png", true},
                  {1920, 1080, true, L"preview_english.png", false, kEnglish},
                  {1920, 1080, false, L"preview_toast_english.png", false, kEnglish},
                  {1920, 1080, true, L"preview_notebook.png", false, kRussian, Panel::Style::Notebook},
                  {1920, 1080, true, L"preview_notebook_english.png", false, kEnglish, Panel::Style::Notebook},
                  {1024, 768, true, L"preview_notebook_4x3.png", false, kRussian, Panel::Style::Notebook},
                  {3840, 2160, true, L"preview_notebook_4k.png", false, kRussian, Panel::Style::Notebook},
                  {3440, 1440, true, L"preview_notebook_wide.png", false, kRussian, Panel::Style::Notebook},
                  {1920, 1080, false, L"preview_notebook_toast.png", false, kRussian, Panel::Style::Notebook},
                  {1920, 1080, false, L"preview_notebook_toast_english.png", false, kEnglish, Panel::Style::Notebook}};
    D3DPRESENT_PARAMETERS present{};
    present.Windowed = TRUE;
    present.SwapEffect = D3DSWAPEFFECT_DISCARD;
    present.BackBufferFormat = D3DFMT_X8R8G8B8;
    present.hDeviceWindow = window;
    present.EnableAutoDepthStencil = TRUE;
    present.AutoDepthStencilFormat = D3DFMT_D24S8;
    present.BackBufferWidth = 640;
    present.BackBufferHeight = 480;
    IDirect3DDevice9* device = nullptr;
    if (FAILED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING,
                                 &present, &device))) {
        std::printf("no Direct3D 9 device here\n");
        return 1;
    }

    for (const auto& shot : kShots) {
        if (shot.style == Panel::Style::Notebook && !notebook) {
            continue;
        }
        // As the game does on a resize; it fails if the overlay still holds anything.
        Overlay::Release();
        present.BackBufferWidth = shot.width;
        present.BackBufferHeight = shot.height;
        present.MultiSampleType = shot.smooth ? D3DMULTISAMPLE_4_SAMPLES : D3DMULTISAMPLE_NONE;
        CHECK(SUCCEEDED(device->Reset(&present)));

        Overlay::Scene scene;
        Speak(shot.language);
        scene.view.language = shot.language;
        scene.view.style = shot.style;
        scene.open = shot.open;
        scene.view.progress.xp = XpAtLevel(shot.width == 1024 ? 4 : 9) + 300;
        auto& ranks = scene.view.progress.ranks;
        ranks[kVitality] = ranks[kStamina] = 2;
        ranks[kRecovery] = ranks[kFireproof] = ranks[kAdrenaline] = 1;
        scene.view.selected = shot.width == 1024 ? kShadow : shot.width == 3840 ? kSilentKill : kColdBlood;
        scene.toastLevel = 6;
        scene.toastKey = L"K";
        if (!shot.open) {
            scene.feed = {{Say(Phrase::VehicleWithEnemies), 40, 1}, {Say(Phrase::Headshot), 45, 3}, {Say(Phrase::Outpost), 75, 1},
                          {Say(Phrase::TwoMoreDiamonds), 0, 1},
                          {Say(Phrase::DiamondCase), 50, 1}};
            scene.feedAlpha = {1.0f, 1.0f, 1.0f, 1.0f, 0.4f};
        }
        Overlay::Show(scene);

        device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF708090, 1.0f, 0);
        if (shot.open) {
            // Something to blur: hard-edged blocks, a sky over ground.
            for (int y = 0; y < shot.height; y += 60) {
                for (int x = 0; x < shot.width; x += 60) {
                    const int shade = (x * 7 + y * 13) / 60 % 5 * 22;
                    const D3DRECT block{x, y, x + 60, y + 60};
                    device->Clear(1, &block, D3DCLEAR_TARGET,
                                  y < shot.height / 2 ? D3DCOLOR_XRGB(90 + shade, 140 + shade, 160 + shade)
                                                      : D3DCOLOR_XRGB(120 + shade, 100 + shade, 40 + shade), 1.0f, 0);
                }
            }
        }
        const D3DVIEWPORT9 odd{3, 5, 100, 90, 0.0f, 1.0f};
        device->SetViewport(&odd);
        device->SetRenderState(D3DRS_ZENABLE, TRUE);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR);
        const auto start = std::chrono::steady_clock::now();
        Overlay::Draw(device);
        const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
        std::printf("%ls: %.0f ms\n", shot.path, took.count());
        if (shot.open) {  // another skill, as the mouse goes over them
            scene.view.selected = (scene.view.selected + 1) % kSkillCount;
            Overlay::Show(scene);
            const auto again = std::chrono::steady_clock::now();
            Overlay::Draw(device);
            const std::chrono::duration<double, std::milli> next = std::chrono::steady_clock::now() - again;
            std::printf("    the next skill: %.0f ms\n", next.count());
            scene.view.selected = (scene.view.selected + kSkillCount - 1) % kSkillCount;
            Overlay::Show(scene);
            Overlay::Draw(device);
        }
        Overlay::Draw(device);  // from the textures of the first

        // The device is as it was.
        D3DVIEWPORT9 viewport{};
        DWORD z = 0;
        DWORD blend = 0;
        IDirect3DSurface9* depth = nullptr;
        device->GetViewport(&viewport);
        device->GetRenderState(D3DRS_ZENABLE, &z);
        device->GetRenderState(D3DRS_SRCBLEND, &blend);
        CHECK(std::memcmp(&viewport, &odd, sizeof(odd)) == 0);
        CHECK(z == TRUE && blend == D3DBLEND_DESTCOLOR);
        CHECK(SUCCEEDED(device->GetDepthStencilSurface(&depth)) && depth != nullptr);
        if (depth != nullptr) {
            depth->Release();
        }

        std::vector<uint32_t> pixels = Read(device, shot.width, shot.height);
        const uint32_t corner = pixels[0] & 0xFFFFFF;
        const bool blurred = shot.open && shot.style == Panel::Style::Classic;
        CHECK(shot.open ? (corner >> 16) < 0x70 && corner != 0 : corner == 0x708090);
        // No block's edge is left: neighbours along the top are all but alike.
        for (int x = 1; blurred && x < shot.width; ++x) {
            CHECK(std::abs(static_cast<int>(pixels[x] >> 8 & 0xFF) - static_cast<int>(pixels[x - 1] >> 8 & 0xFF)) <= 3);
        }
        CHECK((pixels[pixels.size() / 2 + shot.width / 2] & 0xFFFFFF) != corner || !shot.open);
        Save(pixels, shot.width, shot.height, shot.path);
    }
    // The screen left open across a reset: the world comes back too bright, but the picture behind stays.
    uint32_t before = 0;
    uint32_t after = 0;
    for (const bool again : {false, true}) {
        Overlay::Release();
        present.MultiSampleType = D3DMULTISAMPLE_NONE;
        present.BackBufferWidth = 1920;
        present.BackBufferHeight = 1080;
        CHECK(SUCCEEDED(device->Reset(&present)));
        Overlay::Scene scene;
        if (!again) {
            Overlay::Show(scene);
            Overlay::Draw(device);  // closed: the picture of before is forgotten
        }
        scene.open = true;
        Overlay::Show(scene);
        device->Clear(0, nullptr, D3DCLEAR_TARGET, again ? 0xFFF0F0F0 : 0xFF506070, 1.0f, 0);
        Overlay::Draw(device);
        (again ? after : before) = Read(device, 1920, 1080)[0] & 0xFFFFFF;
    }
    CHECK(before == after && before != 0);

    std::printf(g_failed == 0 ? "the screen draws\n" : "%d failed\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}
