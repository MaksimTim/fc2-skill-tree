#include "overlay.h"

#include "art.h"
#include "gamma.h"

#include <d3d9.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <mutex>
#include <utility>

namespace SkillTree::Overlay {

namespace {
    // Past this the picture is stretched instead: a 4K panel is 24 MB of a 32-bit game's memory.
    constexpr float kLargestScale = 2.0f;
    constexpr DWORD kDim = 0x90000000;
    // The world behind the screen is blurred at an eighth of its size.
    constexpr UINT kBlurShrink = 8;
    constexpr float kBlurSteps[] = {0.5f, 1.5f, 2.5f, 3.5f};  // texels out from the middle, pass by pass
    static_assert(std::size(kBlurSteps) % 2 == 0);
    constexpr DWORD kPlain = 0xFFFFFFFF;

    // What the pause menu has behind its notebook, as its layout (common.mgb) gives it. Its space is 960 x 720
    // in the middle of the window: smoke drifting up, one layer of it down, then a shade darker to the bottom.
    constexpr float kMenuWidth = 960.0f;
    constexpr float kMenuHeight = 720.0f;
    constexpr Panel::Rect kSmokeArea{-248, -168, 1536, 1024};
    constexpr uint64_t kSmokeLoopMs = 15'000;
    constexpr struct {
        float across, down;  // times the picture is repeated over the area
        float shift;
        float loops;         // pictures it moves up by in a loop: whole ones, or it would jump
        DWORD alpha;
    } kSmokeLayers[] = {{6, 4, 0.5f, 1, 0x32}, {4, 4, 0, 2, 0x32}, {4, 2, 0, 3, 0x0A}, {3, 2, 0, -1, 0x32}};
    constexpr float kShadeTop = -63.0f;
    constexpr float kShadeBottom = 777.0f;
    constexpr float kShadeTopAlpha = 100.0f;
    constexpr float kShadeBottomAlpha = 200.0f;

    std::mutex g_lock;
    Scene g_scene;

    // The render thread's own from here on.
    IDirect3DDevice9* g_device = nullptr;
    IDirect3DStateBlock9* g_saved = nullptr;
    IDirect3DTexture9* g_panel = nullptr;
    IDirect3DTexture9* g_toast = nullptr;
    IDirect3DTexture9* g_cursor = nullptr;
    IDirect3DTexture9* g_feed = nullptr;
    IDirect3DTexture9* g_blur = nullptr;
    bool g_blurTried = false;  // since the screen was opened, or the device reset
    bool g_worldKept = false;  // g_blur was taken before a reset
    IDirect3DTexture9* g_smoke = nullptr;
    IDirect3DTexture9* g_frame = nullptr;
    // The same picture out of the device's reach. After a reset the game's exposure starts anew and, with its
    // time stopped, never settles: a world taken then would be too bright.
    Image g_world;
    Gamma::Ramp g_ramp{};
    Gamma::Table g_undo{};
    std::vector<FeedLine> g_paintedFeed;
    float g_scale = 0.0f;
    Panel::Style g_style = Panel::Style::Classic;
    Panel::View g_painted;
    int g_paintedToast = 0;
    Language g_paintedLanguage = kEnglish;
    const wchar_t* g_paintedKey = nullptr;

    template <class T>
    void Drop(T*& object) {
        if (object != nullptr) {
            object->Release();
            object = nullptr;
        }
    }

    // Default pool, dynamic: the managed pool does not exist on a 9Ex device, which a wrapper may give.
    IDirect3DTexture9* Texture(IDirect3DDevice9* device, const Image& image) {
        IDirect3DTexture9* texture = nullptr;
        if (FAILED(device->CreateTexture(image.width, image.height, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8,
                                         D3DPOOL_DEFAULT, &texture, nullptr))) {
            return nullptr;
        }
        D3DLOCKED_RECT locked{};
        if (FAILED(texture->LockRect(0, &locked, nullptr, D3DLOCK_DISCARD))) {
            texture->Release();
            return nullptr;
        }
        for (int row = 0; row < image.height; ++row) {
            std::memcpy(static_cast<uint8_t*>(locked.pBits) + row * locked.Pitch,
                        image.pixels.data() + static_cast<size_t>(row) * image.width, image.width * 4u);
        }
        texture->UnlockRect(0);
        return texture;
    }

    IDirect3DTexture9* Upload(IDirect3DDevice9* device, Image image) {
        Gamma::Apply(image.pixels, g_undo);
        return Texture(device, image);
    }

    // From one colour at the top to another at the bottom.
    void Quad(IDirect3DDevice9* device, IDirect3DTexture9* texture, const Panel::Rect& at, DWORD color, DWORD below,
              const Panel::Rect& part) {
        struct Vertex {
            float x, y, z, rhw;
            DWORD color;
            float u, v;
        };
        // Direct3D 9 samples a texel at a pixel's corner, half a pixel off.
        const float left = at.x - 0.5f;
        const float top = at.y - 0.5f;
        const float right = left + at.width;
        const float bottom = top + at.height;
        const Vertex corners[] = {{left, top, 0, 1, color, part.x, part.y},
                                  {right, top, 0, 1, color, part.x + part.width, part.y},
                                  {left, bottom, 0, 1, below, part.x, part.y + part.height},
                                  {right, bottom, 0, 1, below, part.x + part.width, part.y + part.height}};
        const DWORD blend = texture != nullptr ? D3DTOP_MODULATE : D3DTOP_SELECTARG2;
        device->SetTexture(0, texture);
        device->SetTextureStageState(0, D3DTSS_COLOROP, blend);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, blend);
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Vertex));
    }

    void Quad(IDirect3DDevice9* device, IDirect3DTexture9* texture, const Panel::Rect& at, DWORD color,
              const Panel::Rect& part = {0, 0, 1, 1}) {
        Quad(device, texture, at, color, color, part);
    }

    void Prepare(IDirect3DDevice9* device, const D3DSURFACE_DESC& target) {
        const D3DVIEWPORT9 viewport{0, 0, target.Width, target.Height, 0.0f, 1.0f};
        device->SetViewport(&viewport);
        device->SetVertexShader(nullptr);
        device->SetPixelShader(nullptr);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
        constexpr struct {
            D3DRENDERSTATETYPE state;
            DWORD value;
        } kStates[] = {{D3DRS_ZENABLE, FALSE},
                       {D3DRS_ZWRITEENABLE, FALSE},
                       {D3DRS_ALPHATESTENABLE, FALSE},
                       {D3DRS_ALPHABLENDENABLE, TRUE},
                       {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
                       {D3DRS_BLENDOP, D3DBLENDOP_ADD},
                       {D3DRS_SRCBLEND, D3DBLEND_ONE},
                       {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
                       {D3DRS_CULLMODE, D3DCULL_NONE},
                       {D3DRS_FILLMODE, D3DFILL_SOLID},
                       {D3DRS_LIGHTING, FALSE},
                       {D3DRS_FOGENABLE, FALSE},
                       {D3DRS_STENCILENABLE, FALSE},
                       {D3DRS_SCISSORTESTENABLE, FALSE},
                       {D3DRS_CLIPPLANEENABLE, 0},
                       {D3DRS_SRGBWRITEENABLE, FALSE},
                       {D3DRS_WRAP0, 0},
                       {D3DRS_COLORWRITEENABLE, 0xF}};
        for (const auto& each : kStates) {
            device->SetRenderState(each.state, each.value);
        }
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
    }

    IDirect3DTexture9* Target(IDirect3DDevice9* device, UINT width, UINT height, D3DFORMAT format) {
        IDirect3DTexture9* texture = nullptr;
        device->CreateTexture(std::max(width, 1u), std::max(height, 1u), 1, D3DUSAGE_RENDERTARGET, format,
                              D3DPOOL_DEFAULT, &texture, nullptr);
        return texture;
    }

    bool Copy(IDirect3DDevice9* device, IDirect3DSurface9* from, IDirect3DTexture9* to, D3DTEXTUREFILTERTYPE filter) {
        IDirect3DSurface9* surface = nullptr;
        const bool copied = from != nullptr && to != nullptr && SUCCEEDED(to->GetSurfaceLevel(0, &surface)) &&
                            SUCCEEDED(device->StretchRect(from, nullptr, surface, nullptr, filter));
        Drop(surface);
        return copied;
    }

    bool Copy(IDirect3DDevice9* device, IDirect3DTexture9* from, IDirect3DTexture9* to, D3DTEXTUREFILTERTYPE filter) {
        IDirect3DSurface9* surface = nullptr;
        const bool copied = from != nullptr && SUCCEEDED(from->GetSurfaceLevel(0, &surface)) &&
                            Copy(device, surface, to, filter);
        Drop(surface);
        return copied;
    }

    // `to` becomes `from` with each texel the mean of four around it, `step` texels out.
    bool Soften(IDirect3DDevice9* device, IDirect3DTexture9* from, IDirect3DTexture9* to, const D3DSURFACE_DESC& size,
                float step) {
        IDirect3DSurface9* surface = nullptr;
        const bool ready = SUCCEEDED(to->GetSurfaceLevel(0, &surface)) && SUCCEEDED(device->SetRenderTarget(0, surface));
        if (ready && SUCCEEDED(device->BeginScene())) {
            Prepare(device, size);
            device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
            const auto width = static_cast<float>(size.Width);
            const auto height = static_cast<float>(size.Height);
            for (int corner = 0; corner < 4; ++corner) {
                const float x = (corner & 1) != 0 ? step : -step;
                const float y = (corner & 2) != 0 ? step : -step;
                Quad(device, from, {0, 0, width, height}, 0x40404040, {x / width, y / height, 1, 1});
                device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
            }
            device->EndScene();
        }
        device->SetTexture(0, nullptr);
        Drop(surface);
        return ready;
    }

    // Takes the world as it is in `back` into g_blur. The world stands still, so once is enough.
    void Blur(IDirect3DDevice9* device, IDirect3DSurface9* back, const D3DSURFACE_DESC& size) {
        // Same size first: the back buffer may be multisampled, and only then can it be read at another.
        IDirect3DTexture9* whole = Target(device, size.Width, size.Height, size.Format);
        IDirect3DTexture9* half = Target(device, size.Width / 2, size.Height / 2, size.Format);
        IDirect3DTexture9* quarter = Target(device, size.Width / 4, size.Height / 4, size.Format);
        IDirect3DTexture9* tiny = Target(device, size.Width / kBlurShrink, size.Height / kBlurShrink, size.Format);
        IDirect3DTexture9* other = Target(device, size.Width / kBlurShrink, size.Height / kBlurShrink, size.Format);
        bool done = other != nullptr && Copy(device, back, whole, D3DTEXF_NONE) &&
                    Copy(device, whole, half, D3DTEXF_LINEAR) && Copy(device, half, quarter, D3DTEXF_LINEAR) &&
                    Copy(device, quarter, tiny, D3DTEXF_LINEAR);
        if (done) {
            D3DSURFACE_DESC tinySize{};
            tiny->GetLevelDesc(0, &tinySize);
            for (const float step : kBlurSteps) {
                done = done && Soften(device, tiny, other, tinySize, step);
                std::swap(tiny, other);
            }
        }
        if (done) {
            std::swap(g_blur, tiny);
        }
        Drop(whole);
        Drop(half);
        Drop(quarter);
        Drop(tiny);
        Drop(other);
    }

    void KeepBlur(IDirect3DDevice9* device) {
        D3DSURFACE_DESC size{};
        IDirect3DSurface9* from = nullptr;
        IDirect3DSurface9* copy = nullptr;
        D3DLOCKED_RECT locked{};
        if (g_blur != nullptr && SUCCEEDED(g_blur->GetLevelDesc(0, &size)) &&
            (size.Format == D3DFMT_X8R8G8B8 || size.Format == D3DFMT_A8R8G8B8) &&
            SUCCEEDED(g_blur->GetSurfaceLevel(0, &from)) &&
            SUCCEEDED(device->CreateOffscreenPlainSurface(size.Width, size.Height, size.Format, D3DPOOL_SYSTEMMEM,
                                                          &copy, nullptr)) &&
            SUCCEEDED(device->GetRenderTargetData(from, copy)) &&
            SUCCEEDED(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY))) {
            g_world.width = static_cast<int>(size.Width);
            g_world.height = static_cast<int>(size.Height);
            g_world.pixels.resize(static_cast<size_t>(size.Width) * size.Height);
            for (UINT row = 0; row < size.Height; ++row) {
                std::memcpy(g_world.pixels.data() + static_cast<size_t>(row) * size.Width,
                            static_cast<const uint8_t*>(locked.pBits) + static_cast<ptrdiff_t>(row) * locked.Pitch,
                            size.Width * 4u);
            }
            copy->UnlockRect();
        }
        Drop(copy);
        Drop(from);
    }

    // The ramp the device sends its picture through, which only full screen has.
    void ReadGamma(IDirect3DDevice9* device) {
        static_assert(sizeof(D3DGAMMARAMP) == sizeof(Gamma::Ramp));
        Gamma::Ramp ramp;
        for (auto& channel : ramp) {
            for (int level = 0; level < 256; ++level) {
                channel[level] = static_cast<uint16_t>(level * 257);
            }
        }
        IDirect3DSwapChain9* chain = nullptr;
        D3DPRESENT_PARAMETERS present{};
        if (SUCCEEDED(device->GetSwapChain(0, &chain)) && SUCCEEDED(chain->GetPresentParameters(&present)) &&
            !present.Windowed) {
            D3DGAMMARAMP set{};
            device->GetGammaRamp(0, &set);
            if (set.red[255] > set.red[0]) {
                std::memcpy(&ramp, &set, sizeof set);
            }
        }
        Drop(chain);
        if (ramp != g_ramp) {
            g_ramp = ramp;
            g_undo = Gamma::Undo(ramp);
            Drop(g_panel);
            Drop(g_toast);
            Drop(g_cursor);
            Drop(g_feed);
        }
    }

    // Straight from the game's files, with no gamma undone: the pause menu draws them so.
    void PauseBackdrop(IDirect3DDevice9* device, float width, float height) {
        if (g_smoke == nullptr) {
            g_smoke = Texture(device, Art::Of(Art::kSmoke));
        }
        if (g_frame == nullptr) {
            g_frame = Texture(device, Art::Of(Art::kFrame));
        }
        const Panel::Rect window{0, 0, width, height};
        // The window in the menu's space, however wide it is.
        const float wide = kMenuHeight * width / height;
        const float left = (kMenuWidth - wide) / 2;
        if (g_smoke != nullptr) {
            const float moved = static_cast<float>(GetTickCount64() % kSmokeLoopMs) / static_cast<float>(kSmokeLoopMs);
            device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
            device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
            for (const auto& layer : kSmokeLayers) {
                const float u = layer.across / kSmokeArea.width;
                const float v = layer.down / kSmokeArea.height;
                Quad(device, g_smoke, window, layer.alpha * 0x01010101u,
                     {(left - kSmokeArea.x) * u + layer.shift, -kSmokeArea.y * v + layer.loops * moved, wide * u,
                      kMenuHeight * v});
            }
            device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        }
        const auto shade = [](float y) {
            const float share = (y - kShadeTop) / (kShadeBottom - kShadeTop);
            return static_cast<DWORD>(kShadeTopAlpha + (kShadeBottomAlpha - kShadeTopAlpha) * share) << 24;
        };
        Quad(device, nullptr, window, shade(0.0f), shade(kMenuHeight), {0, 0, 1, 1});
        if (g_frame != nullptr) {
            // The scratched frame of an old photograph, stretched to the window with its dark edges in sight.
            // Twice the product of the two: its grey leaves things as they are.
            device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR);
            device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
            Quad(device, g_frame, window, kPlain);
            device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
            device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        }
    }

    void Compose(IDirect3DDevice9* device, const Scene& scene, const D3DSURFACE_DESC& target) {
        const auto width = static_cast<float>(target.Width);
        const auto height = static_cast<float>(target.Height);
        const Panel::Style style = scene.view.style;
        const bool notebook = scene.open && style == Panel::Style::Notebook;
        const Panel::Fit fit(width, height, notebook);
        const float scale = std::min(fit.scale, kLargestScale);
        if (scale != g_scale || style != g_style) {
            Drop(g_panel);
            Drop(g_toast);
            Drop(g_cursor);
            Drop(g_feed);
            g_scale = scale;
            g_style = style;
        }
        const auto place = [&](const Panel::Rect& at) {
            return Panel::Rect{std::round(fit.left + at.x * fit.scale), std::round(fit.top + at.y * fit.scale),
                               std::ceil(at.width * fit.scale), std::ceil(at.height * fit.scale)};
        };

        if (scene.open) {
            if (g_panel == nullptr || !(g_painted == scene.view)) {
                Drop(g_panel);
                g_panel = Upload(device, PaintPanel(scene.view, scale));
                g_painted = scene.view;
            }
            if (g_cursor == nullptr) {
                g_cursor = Upload(device, Panel::PaintCursor(style, scale));
            }
            // The pause menu blurs nothing, but a world after a reset is not fit to be seen.
            if (g_blur != nullptr && (!notebook || g_worldKept)) {
                device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
                Quad(device, g_blur, {0, 0, width, height}, kPlain);
                device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            }
            if (notebook) {
                PauseBackdrop(device, width, height);
            } else {
                Quad(device, nullptr, {0, 0, width, height}, kDim);
            }
            if (g_panel != nullptr) {
                Quad(device, g_panel, place(Panel::PanelOf(style)), kPlain);
            }
            if (g_cursor != nullptr) {
                const float size = std::ceil(Panel::kCursorSize * fit.scale);
                Quad(device, g_cursor, {std::round(scene.cursorX * width), std::round(scene.cursorY * height), size, size},
                     kPlain);
            }
            return;
        }
        if (!scene.feed.empty()) {
            if (g_feed == nullptr || g_paintedFeed != scene.feed) {
                Drop(g_feed);
                g_feed = Upload(device, Panel::PaintFeed(scene.feed, style, scale));
                g_paintedFeed = scene.feed;
            }
            for (size_t i = 0; g_feed != nullptr && i < std::min(scene.feed.size(), scene.feedAlpha.size()); ++i) {
                Panel::Rect row = Panel::kFeed;
                row.y += Panel::kFeedRow * static_cast<float>(i);
                row.height = Panel::kFeedRow;
                row.x += fit.left / fit.scale;  // from the centred space out to the window's edge
                // Premultiplied: the colour fades along with the alpha.
                const auto alpha = static_cast<DWORD>(std::clamp(scene.feedAlpha[i], 0.0f, 1.0f) * 255.0f);
                Quad(device, g_feed, place(row), alpha * 0x01010101u,
                     {0, static_cast<float>(i) / kFeedLines, 1, 1.0f / kFeedLines});
            }
        }
        if (scene.toastLevel != 0) {
            if (g_toast == nullptr || g_paintedToast != scene.toastLevel || g_paintedKey != scene.toastKey ||
                g_paintedLanguage != scene.view.language) {
                Drop(g_toast);
                g_toast = Upload(device, Panel::PaintToast(scene.toastLevel, scene.toastKey, style, scale));
                g_paintedToast = scene.toastLevel;
                g_paintedKey = scene.toastKey;
                g_paintedLanguage = scene.view.language;
            }
            if (g_toast != nullptr) {
                Quad(device, g_toast, place(Panel::kToast), kPlain);
            }
        }
    }
}

void Show(const Scene& scene) {
    const std::scoped_lock guard(g_lock);
    g_scene = scene;
}

void Draw(IDirect3DDevice9* device) {
    Scene scene;
    {
        const std::scoped_lock guard(g_lock);
        scene = g_scene;
    }
    if (!scene.open) {
        Panel::Forget();
        Drop(g_blur);
        Drop(g_smoke);
        Drop(g_frame);
        g_world = {};
        g_blurTried = false;
        g_worldKept = false;
    }
    if (device == nullptr || (!scene.open && scene.toastLevel == 0 && scene.feed.empty())) {
        return;
    }
    if (device != g_device) {
        Release();
        g_device = device;
    }
    if (g_saved == nullptr && FAILED(device->CreateStateBlock(D3DSBT_ALL, &g_saved))) {
        g_saved = nullptr;
        return;
    }

    IDirect3DSurface9* back = nullptr;
    IDirect3DSurface9* target = nullptr;
    IDirect3DSurface9* depth = nullptr;
    if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) &&
        SUCCEEDED(device->GetRenderTarget(0, &target)) && SUCCEEDED(g_saved->Capture())) {
        device->GetDepthStencilSurface(&depth);  // fails when there is none
        D3DSURFACE_DESC size{};
        back->GetDesc(&size);
        ReadGamma(device);
        device->SetDepthStencilSurface(nullptr);
        if (scene.open && !g_blurTried) {
            g_blurTried = true;
            if (!g_world.pixels.empty()) {
                g_blur = Texture(device, g_world);
                g_worldKept = true;
            } else {
                Blur(device, back, size);
                KeepBlur(device);
            }
        }
        if (SUCCEEDED(device->SetRenderTarget(0, back))) {
            if (SUCCEEDED(device->BeginScene())) {
                Prepare(device, size);
                Compose(device, scene, size);
                device->EndScene();
            }
        }
        device->SetRenderTarget(0, target);
        device->SetDepthStencilSurface(depth);
        g_saved->Apply();  // last: setting a target resets the viewport
    }
    Drop(depth);
    Drop(target);
    Drop(back);
}

void Release() {
    Drop(g_saved);
    Drop(g_panel);
    Drop(g_toast);
    Drop(g_cursor);
    Drop(g_feed);
    Drop(g_blur);
    Drop(g_smoke);
    Drop(g_frame);
    g_blurTried = false;
    g_device = nullptr;
}

}
