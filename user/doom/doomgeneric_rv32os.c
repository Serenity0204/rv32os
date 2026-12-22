// Doom (doomgeneric) running on rv32os; needs the shareware doom1.wad on the disk.
// ram: 32
#include "doomgeneric.h"
#include "i_video.h"
#include "stdlib.h"
#include "string.h"
#undef SYSCALL_NO_KEYS // set for the whole Doom build; only this file wants our codes
#include "syscall.h"

// our key codes clash with doomkeys.h names: keep them under other names first
enum
{
    OS_UP = KEY_UP,
    OS_DOWN = KEY_DOWN,
    OS_LEFT = KEY_LEFT,
    OS_RIGHT = KEY_RIGHT,
    OS_CTRL = KEY_CTRL,
    OS_SHIFT = KEY_SHIFT,
    OS_ALT = KEY_ALT,
    OS_BACKSPACE = KEY_BACKSPACE,
    OS_F1 = KEY_F1,
    OS_F10 = KEY_F10,
    OS_F11 = KEY_F11,
    OS_F12 = KEY_F12
};
#undef KEY_UP
#undef KEY_DOWN
#undef KEY_LEFT
#undef KEY_RIGHT
#undef KEY_CTRL
#undef KEY_SHIFT
#undef KEY_ALT
#undef KEY_BACKSPACE
#undef KEY_TAB
#undef KEY_ENTER
#undef KEY_ESCAPE
#undef KEY_F1
#undef KEY_F2
#undef KEY_F3
#undef KEY_F4
#undef KEY_F5
#undef KEY_F6
#undef KEY_F7
#undef KEY_F8
#undef KEY_F9
#undef KEY_F10
#undef KEY_F11
#undef KEY_F12
#include "doomkeys.h"

#define MAX_ARGS 16

void DG_Init()
{
}

static int exit_after; // -exitafter N: quit after N presented frames (smoke tests)
static int frames;

static uint32_t screen[DOOMGENERIC_RESX * DOOMGENERIC_RESY];

// CMAP256: DG_ScreenBuffer holds palette indices and each colors[] entry is an XRGB8888 word
void DG_DrawFrame()
{
    const uint32_t* src = (const uint32_t*)DG_ScreenBuffer; // malloc: 8-byte aligned
    const uint32_t* palette = (const uint32_t*)colors;
    for (int i = 0; i < DOOMGENERIC_RESX * DOOMGENERIC_RESY; i += 4)
    {
        uint32_t four = *src++;
        screen[i] = palette[four & 0xFF];
        screen[i + 1] = palette[(four >> 8) & 0xFF];
        screen[i + 2] = palette[(four >> 16) & 0xFF];
        screen[i + 3] = palette[four >> 24];
    }
    fb_present(screen, sizeof(screen));
    if (exit_after > 0 && ++frames >= exit_after) exit(0);
}

void DG_SleepMs(uint32_t ms)
{
    uint32_t start = time_ms();
    while (time_ms() - start < ms);
}

uint32_t DG_GetTicksMs()
{
    return time_ms();
}

static int map_key(int code)
{
    // F1..F10 are consecutive in both; F11/F12 are not
    if (code >= OS_F1 && code <= OS_F10) return KEY_F1 + (code - OS_F1);
    switch (code)
    {
    case OS_UP: return KEY_UPARROW;
    case OS_DOWN: return KEY_DOWNARROW;
    case OS_LEFT: return KEY_LEFTARROW;
    case OS_RIGHT: return KEY_RIGHTARROW;
    case OS_CTRL: return KEY_FIRE;
    case OS_SHIFT: return KEY_RSHIFT;
    case OS_ALT: return KEY_RALT;
    case OS_F11: return KEY_F11;
    case OS_F12: return KEY_F12;
    case OS_BACKSPACE: return KEY_BACKSPACE;
    case ' ': return KEY_USE;
    }
    if (code >= 'A' && code <= 'Z') return code - 'A' + 'a';
    return code;
}

int DG_GetKey(int* pressed, unsigned char* key)
{
    int ev = key_poll();
    if (ev < 0) return 0;
    *pressed = (ev & KEY_EVENT_PRESSED) != 0;
    *key = (unsigned char)map_key(ev & 0xFF);
    return 1;
}

void DG_SetWindowTitle(const char* title)
{
    (void)title;
}

static int arg_index(int argc, char** argv, const char* name)
{
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], name) == 0) return i;
    }
    return 0;
}

int main(int argc, char** argv)
{
    char* args[MAX_ARGS];
    int n = 0;
    for (int i = 0; i < argc && n < MAX_ARGS - 2; ++i) args[n++] = argv[i];
    int i = arg_index(argc, argv, "-exitafter");
    if (i > 0 && i + 1 < argc) exit_after = atoi(argv[i + 1]);
    if (!arg_index(argc, argv, "-iwad"))
    {
        args[n++] = "-iwad";
        args[n++] = "doom1.wad";
    }

    doomgeneric_Create(n, args);
    while (1) doomgeneric_Tick();
    return 0;
}
