// The game holds the mouse exclusively, so Windows sends its window no mouse messages: the keys and
// the buttons are asked for instead.
#include "input.h"

#include "fcse_api.h"

#include <atomic>
#include <cstring>

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

namespace SkillTree::Input {

namespace {
    using CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, void**, IUnknown*);
    using StateFn = HRESULT(__stdcall*)(IDirectInputDevice8A* device, DWORD bytes, void* state);
    using DataFn = HRESULT(__stdcall*)(IDirectInputDevice8A* device, DWORD stride, DIDEVICEOBJECTDATA* events,
                                       DWORD* count, DWORD flags);

    // Places in IDirectInputDevice8A's table of functions, by dinput.h.
    constexpr size_t kGetDeviceState = 9;
    constexpr size_t kGetDeviceData = 10;

    StateFn g_state = nullptr;
    DataFn g_data = nullptr;
    std::atomic<bool> g_captured{false};

    bool g_now[256]{};
    bool g_before[256]{};

    bool IsMouse(IDirectInputDevice8A* device) {
        DIDEVCAPS caps{};
        caps.dwSize = sizeof(caps);
        return SUCCEEDED(device->GetCapabilities(&caps)) && GET_DIDEVICE_TYPE(caps.dwDevType) == DI8DEVTYPE_MOUSE;
    }

    HRESULT __stdcall StateDetour(IDirectInputDevice8A* device, DWORD bytes, void* state) {
        const HRESULT result = g_state(device, bytes, state);
        if (g_captured && SUCCEEDED(result) && state != nullptr) {
            std::memset(state, 0, bytes);
        }
        return result;
    }

    HRESULT __stdcall DataDetour(IDirectInputDevice8A* device, DWORD stride, DIDEVICEOBJECTDATA* events,
                                 DWORD* count, DWORD flags) {
        const HRESULT result = g_data(device, stride, events, count, flags);
        if (!g_captured || FAILED(result) || events == nullptr || count == nullptr) {
            return result;
        }
        const bool mouse = IsMouse(device);
        auto* bytes = reinterpret_cast<uint8_t*>(events);
        DWORD kept = 0;
        for (DWORD i = 0; i < *count; ++i) {
            const auto* event = reinterpret_cast<const DIDEVICEOBJECTDATA*>(bytes + i * stride);
            const bool axis = mouse && event->dwOfs < DIMOFS_BUTTON0;
            if (!axis && (event->dwData & 0x80) == 0) {
                std::memmove(bytes + kept * stride, event, stride);
                ++kept;
            }
        }
        *count = kept;
        return result;
    }
}

bool Install() {
    const HMODULE library = LoadLibraryA("dinput8.dll");
    const auto create = library != nullptr
                            ? reinterpret_cast<CreateFn>(reinterpret_cast<void*>(GetProcAddress(library, "DirectInput8Create")))
                            : nullptr;
    IDirectInput8A* input = nullptr;
    IDirectInputDevice8A* keyboard = nullptr;
    bool hooked = false;
    // A device made only to read its table, which every device of the interface shares.
    if (create != nullptr &&
        SUCCEEDED(create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A,
                         reinterpret_cast<void**>(&input), nullptr)) &&
        SUCCEEDED(input->CreateDevice(GUID_SysKeyboard, &keyboard, nullptr))) {
        void** table = *reinterpret_cast<void***>(keyboard);
        const FCSE_PluginAPI* api = FCSE::ApiPointer();
        hooked = api->Hook(table[kGetDeviceState], reinterpret_cast<void*>(&StateDetour),
                           reinterpret_cast<void**>(&g_state)) &&
                 api->Hook(table[kGetDeviceData], reinterpret_cast<void*>(&DataDetour),
                           reinterpret_cast<void**>(&g_data));
    }
    if (keyboard != nullptr) {
        keyboard->Release();
    }
    if (input != nullptr) {
        input->Release();
    }
    if (!hooked) {
        FCSE::Logf("the game's input could not be taken over");
    }
    return hooked;
}

void Capture(bool on) { g_captured = on; }

HWND Window() {
    const HWND window = GetForegroundWindow();
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return window != nullptr && process == GetCurrentProcessId() ? window : nullptr;
}

void Poll(bool inFront) {
    std::memcpy(g_before, g_now, sizeof(g_now));
    for (int key = 1; key < 256; ++key) {
        const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
        g_now[key] = down;
        if (!inFront) {
            g_before[key] = down;
        }
    }
}

bool Pressed(int key) { return g_now[key] && !g_before[key]; }
bool Held(int key) { return g_now[key]; }

}
