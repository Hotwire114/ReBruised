#pragma once
// Black & Bruised: what the in-game PC options menu (port/pc_menu.cpp) changes while the game runs. Host-only: the
// picture, the window, the sound device and when the next vblank comes; nothing here reaches guest memory.
#include <atomic>

namespace bnb_live
{
    // The menu writes TEKKEN4_INTERNAL_RES / TEKKEN4_AA / TEKKEN4_ANISO / TEKKEN4_HUD and then raises this number; the GL
    // renderer reads them again before its next picture and resizes its render targets.
    inline std::atomic<unsigned> graphicsSerial{0};
    inline std::atomic<int> windowFilter{-1};   // 0 area, 1 sharp, 2 bilinear, 3 nearest; -1: TEKKEN4_WINDOW_FILTER
    inline std::atomic<int> displayRequest{-1}; // 0 windowed, 1 borderless, 2 exclusive; taken by the window thread
    inline std::atomic<int> displayMode{0};     // the mode the window is in
    // The game waits at its next vblank while this is set (not in movies: their sound runs on its own clock).
    inline std::atomic<bool> paused{false};
    // Vblanks let through while paused, so a changed setting shows behind the menu.
    inline std::atomic<int> pausedSteps{0};
    // The game sees a controller with nothing pressed.
    inline std::atomic<bool> inputBlocked{false};
}
