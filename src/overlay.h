// Puts the skill screen over a finished frame with Direct3D 9.
#pragma once

#include "panel.h"

struct IDirect3DDevice9;

namespace SkillTree::Overlay {

struct Scene {
    bool open = false;
    Panel::View view;
    float cursorX = 0.5f;  // shares of the window
    float cursorY = 0.5f;
    int toastLevel = 0;    // 0 for none
    const wchar_t* toastKey = L"";
    std::vector<FeedLine> feed;    // newest first
    std::vector<float> feedAlpha;  // of each line
};

// Any thread: what the next frames show.
void Show(const Scene& scene);

// The thread that owns the device: draws over the back buffer and leaves the device as it was.
void Draw(IDirect3DDevice9* device);
// Before the device is reset: lets go of everything on it.
void Release();

}
