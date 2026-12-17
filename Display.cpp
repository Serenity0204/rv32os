#include "Display.hpp"

#ifndef RV32OS_SDL

Display::Display(const Framebuffer* framebuffer, Keyboard* keyboard) : framebuffer(framebuffer), keyboard(keyboard) {}
Display::~Display() {}
bool Display::present() { return false; }
bool Display::poll() { return false; }

#else

#include <SDL.h>
#include <cstdlib>

static const int SCALE = 3;
static const Uint32 FRAME_MS = 16;

struct Display::Impl
{
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    Uint32 lastRender = 0;
    bool rendered = false;
};

// 0 for keys the device does not know
static Word mapKey(SDL_Keycode key)
{
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER) return KEY_ENTER;
    if (key == SDLK_ESCAPE || key == SDLK_TAB || key == SDLK_BACKSPACE) return static_cast<Word>(key);
    if (key >= 0x20 && key <= 0x7E) return static_cast<Word>(key);
    if (key >= SDLK_F1 && key <= SDLK_F12) return KEY_F1 + static_cast<Word>(key - SDLK_F1);
    switch (key)
    {
    case SDLK_UP: return KEY_UP;
    case SDLK_DOWN: return KEY_DOWN;
    case SDLK_LEFT: return KEY_LEFT;
    case SDLK_RIGHT: return KEY_RIGHT;
    case SDLK_LCTRL: case SDLK_RCTRL: return KEY_CTRL;
    case SDLK_LSHIFT: case SDLK_RSHIFT: return KEY_SHIFT;
    case SDLK_LALT: case SDLK_RALT: return KEY_ALT;
    default: return 0;
    }
}

Display::Display(const Framebuffer* framebuffer, Keyboard* keyboard) : framebuffer(framebuffer), keyboard(keyboard) {}

Display::~Display()
{
    if (impl == nullptr) return;
    // debug aid: the rendered window as a BMP
    const char* shot = std::getenv("RV32OS_SCREENSHOT");
    if (shot != nullptr && impl->rendered)
    {
        int w = 0, h = 0;
        SDL_GetRendererOutputSize(impl->renderer, &w, &h);
        SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        if (surface != nullptr)
        {
            if (SDL_RenderReadPixels(impl->renderer, nullptr, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch) == 0) SDL_SaveBMP(surface, shot);
            SDL_FreeSurface(surface);
        }
    }
    SDL_DestroyTexture(impl->texture);
    SDL_DestroyRenderer(impl->renderer);
    SDL_DestroyWindow(impl->window);
    SDL_Quit();
    delete impl;
}

bool Display::present()
{
    if (impl == nullptr)
    {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) return false;
        impl = new Impl;
        int w = static_cast<int>(framebuffer->width());
        int h = static_cast<int>(framebuffer->height());
        impl->window = SDL_CreateWindow("rv32os", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, w * SCALE, h * SCALE, SDL_WINDOW_RESIZABLE);
        if (impl->window != nullptr) impl->renderer = SDL_CreateRenderer(impl->window, -1, 0);
        if (impl->renderer != nullptr)
        {
            SDL_RenderSetLogicalSize(impl->renderer, w, h);
            impl->texture = SDL_CreateTexture(impl->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        }
        if (impl->texture == nullptr)
        {
            SDL_DestroyRenderer(impl->renderer);
            SDL_DestroyWindow(impl->window);
            SDL_Quit();
            delete impl;
            impl = nullptr;
            return false;
        }
    }

    Uint32 now = SDL_GetTicks();
    if (!impl->rendered || now - impl->lastRender >= FRAME_MS)
    {
        impl->lastRender = now;
        impl->rendered = true;
        const std::vector<Byte>& vram = framebuffer->pixels();
        SDL_UpdateTexture(impl->texture, nullptr, vram.data(), static_cast<int>(framebuffer->width() * 4));
        SDL_RenderClear(impl->renderer);
        SDL_RenderCopy(impl->renderer, impl->texture, nullptr, nullptr);
        SDL_RenderPresent(impl->renderer);
    }
    return poll();
}

bool Display::poll()
{
    if (impl == nullptr) return false;
    bool quit = false;
    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
        if (event.type == SDL_QUIT)
        {
            quit = true;
        }
        else if ((event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && event.key.repeat == 0)
        {
            Word code = mapKey(event.key.keysym.sym);
            if (code != 0) keyboard->push(code, event.type == SDL_KEYDOWN);
        }
    }
    return quit;
}

#endif
