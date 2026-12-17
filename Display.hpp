#pragma once
#include "Framebuffer.hpp"
#include "Keyboard.hpp"

// optional SDL2 window for the framebuffer and keyboard, no-ops without RV32OS_SDL
class Display
{
public:
    Display(const Framebuffer* framebuffer, Keyboard* keyboard);
    ~Display();

    // uploads VRAM and renders at most ~60 times per host second, opens the window on the first call, then polls
    bool present();
    // pumps host events, true once the window was closed
    bool poll();

private:
    const Framebuffer* framebuffer;
    Keyboard* keyboard;
    struct Impl;
    Impl* impl = nullptr;
};
