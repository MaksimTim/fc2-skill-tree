#include "screen.h"

#include "fcse_api.h"
#include "health.h"
#include "input.h"
#include "overlay.h"
#include "panel.h"
#include "sound.h"

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>

struct IDirect3DDevice9;

namespace SkillTree::Screen {

namespace {
    using ResetFn = bool(__fastcall*)(void* device, void* unused);

    // The engine's Direct3D 9 device: its Reset, and where its Present is about to call Direct3D's.
    FCSE::Relocation<ResetFn> g_resetSite{FCSE::Uplay(0x00422630)};
    FCSE::Relocation<uint8_t*> g_presentSite{
        FCSE::Pattern("BD 01 00 00 00 55 6A 02 E8 ?? ?? ?? ?? 8B 54 24 20 8B 46 38 8B 08")};
    ResetFn g_reset = nullptr;
    constexpr ptrdiff_t kDirect3DDevice = 0x38;

    // CTimer: whether the game is paused, and how fast its time runs.
    FCSE::Relocation<uint8_t**> g_timer{FCSE::Uplay(0x01606360)};
    constexpr ptrdiff_t kStopped = 0x48;
    constexpr ptrdiff_t kTimeScale = 0x50;

    constexpr int kKeyCodes[] = {'K', 'L', 'O', 'P', VK_F6, VK_F7, VK_F8};
    constexpr const wchar_t* kKeyNames[] = {L"K", L"L", L"O", L"P", L"F6", L"F7", L"F8"};
    static_assert(std::size(kKeyCodes) == std::size(kKeys) && std::size(kKeyNames) == std::size(kKeys));
    std::atomic<unsigned> g_key{0};

    constexpr uint64_t kToastMs = 5'000;

    bool g_canDraw = false;
    bool g_open = false;
    bool g_captured = false;
    double g_timeScale = 1.0;
    RECT g_clip{};
    int g_selected = 0;
    int g_toastLevel = 0;
    uint64_t g_toastUntil = 0;
    Feed g_feed;
    std::atomic<bool> g_showPopups{true};
    std::atomic<bool> g_classic{false};

    Panel::Style Look() { return Panel::StyleFor(g_classic ? Panel::Style::Classic : Panel::Style::Notebook); }

    void BeforePresent(FCSE_MidHookContext* ctx) {
        Overlay::Draw(*reinterpret_cast<IDirect3DDevice9**>(ctx->esi + kDirect3DDevice));
    }

    bool __fastcall ResetDetour(void* device, void* unused) {
        Overlay::Release();
        return g_reset(device, unused);
    }

    uint8_t* Timer() { return g_timer ? *g_timer.get() : nullptr; }

    void Open(HWND window) {
        uint8_t* timer = Timer();
        if (timer == nullptr || timer[kStopped] != 0) {
            return;  // a menu is up
        }
        static const bool input = Input::Install();
        if (!input) {
            return;
        }
        auto& scale = *reinterpret_cast<double*>(timer + kTimeScale);
        g_timeScale = scale != 0.0 ? scale : 1.0;
        scale = 0.0;

        GetClipCursor(&g_clip);
        RECT client{};
        GetClientRect(window, &client);
        MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
        ClipCursor(&client);
        SetCursorPos((client.left + client.right) / 2, (client.top + client.bottom) / 2);

        Input::Capture(true);
        g_captured = g_open = true;
        g_toastLevel = 0;
    }

    void Close() {
        if (!g_open) {
            return;
        }
        g_open = false;
        if (uint8_t* timer = Timer()) {
            *reinterpret_cast<double*>(timer + kTimeScale) = g_timeScale;
        }
        ClipCursor(&g_clip);
    }

    // The keys that close the screen are kept from the game until they are let go, or Esc would go on
    // to open the pause menu.
    void ReleaseInput() {
        if (g_captured && !g_open && !Input::Held(VK_ESCAPE) && !Input::Held(VK_RETURN) &&
            !Input::Held(VK_LBUTTON) && !Input::Held(kKeyCodes[g_key])) {
            Input::Capture(false);
            g_captured = false;
        }
    }

    int Navigate(HWND window, Overlay::Scene& scene) {
        g_selected = Panel::Neighbour(g_selected, Input::Pressed(VK_RIGHT) - Input::Pressed(VK_LEFT),
                                      Input::Pressed(VK_DOWN) - Input::Pressed(VK_UP));

        RECT client{};
        POINT mouse{};
        if (GetClientRect(window, &client) && client.right > 0 && client.bottom > 0 && GetCursorPos(&mouse)) {
            ScreenToClient(window, &mouse);
            const auto width = static_cast<float>(client.right);
            const auto height = static_cast<float>(client.bottom);
            const Panel::Fit fit(width, height, Look() == Panel::Style::Notebook);
            const float x = (static_cast<float>(mouse.x) - fit.left) / fit.scale;
            const float y = (static_cast<float>(mouse.y) - fit.top) / fit.scale;
            scene.cursorX = static_cast<float>(mouse.x) / width;
            scene.cursorY = static_cast<float>(mouse.y) / height;
            scene.view.overLearn = Panel::LearnOf(Look()).Contains(x, y);
            const bool click = Input::Pressed(VK_LBUTTON);
            const int under = Panel::SkillAt(x, y, Look());
            // Not merely under the mouse: it passes over others on its way to the button.
            if (under >= 0 && click) {
                g_selected = under;
            }
            if (click && scene.view.overLearn) {
                return g_selected;
            }
        }
        return Input::Pressed(VK_RETURN) ? g_selected : -1;
    }
}

bool Install() {
    const FCSE_PluginAPI* api = FCSE::ApiPointer();
    // Reset first: with it missed, what is drawn with would make the game's own reset fail.
    g_canDraw = g_timer && g_resetSite && g_presentSite && Health::SafeToStopTime() &&
                api->Hook(reinterpret_cast<void*>(g_resetSite.address()), reinterpret_cast<void*>(&ResetDetour),
                          reinterpret_cast<void**>(&g_reset)) &&
                api->MidHook(g_presentSite.get(), &BeforePresent);
    if (!g_canDraw) {
        FCSE::Logf("the skill screen is not available on this build");
    }
    return g_canDraw;
}

void SetKey(unsigned index) { g_key = index < std::size(kKeyCodes) ? index : 0; }

int Frame(const Progress& progress) {
    if (!g_canDraw) {
        return -1;
    }
    const HWND window = Input::Window();
    Input::Poll(window != nullptr);

    Overlay::Scene scene;
    int learn = -1;
    if (g_open && (Input::Pressed(VK_ESCAPE) || Input::Pressed(kKeyCodes[g_key]))) {
        Close();
        Sound::Play(Sound::Menu::Close);
    } else if (!g_open && window != nullptr && Input::Pressed(kKeyCodes[g_key])) {
        Open(window);
        if (g_open) {
            Sound::Play(Sound::Menu::Open);
        }
    }
    if (g_open && window != nullptr) {
        const int before = g_selected;
        learn = Navigate(window, scene);
        if (learn >= 0 && ObstacleTo(progress, learn) != Obstacle::None) {
            learn = -1;
        }
        if (learn >= 0) {
            Sound::Play(Sound::Menu::Learn);
        } else if (g_selected != before) {
            Sound::Play(Sound::Menu::Choose);
        }
    }
    ReleaseInput();

    if (!g_showPopups) {  // also when switched off while some are up
        g_toastLevel = 0;
        g_feed.Clear();
    }
    if (g_toastLevel != 0 && GetTickCount64() > g_toastUntil) {
        g_toastLevel = 0;
    }
    scene.open = g_open;
    scene.view.progress = progress;
    scene.view.selected = g_selected;
    scene.view.style = Look();
    scene.view.language = Spoken();
    scene.toastLevel = g_toastLevel;
    scene.toastKey = kKeyNames[g_key];
    if (!g_open) {
        const uint64_t now = GetTickCount64();
        g_feed.Forget(now);
        scene.feed = g_feed.Lines();
        scene.feedAlpha = g_feed.Alphas(now);
    }
    Overlay::Show(scene);
    return learn;
}

void NoPlayer() {
    if (g_canDraw) {
        Close();
        Input::Poll(Input::Window() != nullptr);
        ReleaseInput();
        g_toastLevel = 0;
        g_feed.Clear();
        Overlay::Show({});
    }
}

void ShowPopups(bool on) { g_showPopups = on; }

void SetLook(unsigned index) { g_classic = index == 1; }

void AnnounceGain(const wchar_t* label, int xp) {
    if (g_showPopups && g_canDraw) {
        g_feed.Add(label, xp, GetTickCount64());
    }
}

void AnnounceLevel(int level) {
    g_toastLevel = level;
    g_toastUntil = GetTickCount64() + kToastMs;
}

}
