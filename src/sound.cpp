#include "sound.h"

#include "fcse_api.h"
#include "verbose.h"

#include <atomic>

namespace SkillTree::Sound {

namespace {
    using GetSoundSystemFn = void*(__cdecl*)();
    using PlayFn = int(__fastcall*)(void* system, void* unused, uint32_t sound, uint32_t type, void* object, float fadeIn);

    FCSE::Relocation<GetSoundSystemFn> g_getSoundSystem{FCSE::Uplay(0x006215B0)};
    constexpr size_t kPlaySlot = 0x9C / sizeof(void*);
    constexpr uint32_t kInterface = 20;  // the type of sound that menus play

    std::atomic<bool> g_enabled{true};
}

void Play(Menu sound) {
    if (!g_enabled || !g_getSoundSystem) {
        return;
    }
    void* system = g_getSoundSystem();
    if (system == nullptr) {
        return;
    }
    const auto play = reinterpret_cast<PlayFn>((*static_cast<void***>(system))[kPlaySlot]);
    // No object, as the game does for a sound that comes from nowhere in the world.
    const int handle = play(system, nullptr, static_cast<uint32_t>(sound), kInterface, nullptr, 0.0f);
    if (g_verbose) {
        FCSE::Logf("menu sound %08x: %d", static_cast<uint32_t>(sound), handle);
    }
}

void Enable(bool on) { g_enabled = on; }

}
