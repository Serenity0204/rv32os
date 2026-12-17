// Draws a test pattern on the framebuffer and echoes keyboard events.
#include "stdio.h"
#include "stdlib.h"
#include "syscall.h"

static void drainKeys()
{
    int event;
    while ((event = key_poll()) >= 0)
    {
        int code = event & 0xFF;
        const char* state = (event & KEY_EVENT_PRESSED) ? "down" : "up";
        if (code >= 32 && code < 127) printf("key %c %s\n", code, state);
        else printf("key 0x%02x %s\n", code, state);
    }
}

int main()
{
    int wh[2];
    if (fb_info(wh) != 0) return 1;
    int w = wh[0];
    int h = wh[1];
    printf("fb %dx%d\n", w, h);

    unsigned int* pixels = (unsigned int*)malloc(w * h * 4);
    if (!pixels) return 1;

    for (int k = 0; k < 3; k++)
    {
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++) pixels[y * w + x] = ((x * 255 / w) << 16) | ((y * 255 / h) << 8) | (k * 100);
        }
        if (fb_present(pixels, w * h * 4) != 0) return 1;
        drainKeys();
    }

    printf("presented 3\n");
    return 0;
}
