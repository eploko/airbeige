#include "snapshot.h"

#include <QDOffscreen.h>
#include <Quickdraw.h>

int ab_snapshot(FILE *out, const char *name, WindowRef window)
{
    return ab_snapshot_rect(out, name, &(**((WindowPeek)window)->strucRgn).rgnBBox);
}

int ab_snapshot_rect(FILE *out, const char *name, const Rect *area)
{
    GWorldPtr world;
    CGrafPtr saved_port;
    GDHandle saved_device, screen = GetMainDevice();
    PixMapHandle pixels;
    Rect global = *area, local;
    short width = (short)(global.right - global.left), height = (short)(global.bottom - global.top), x, y;
    long row_bytes;
    unsigned char *base;

    SetRect(&local, 0, 0, width, height);
    if (NewGWorld(&world, 32, &local, NULL, NULL, 0) != noErr) return 0;
    pixels = GetGWorldPixMap(world);
    LockPixels(pixels);
    GetGWorld(&saved_port, &saved_device);
    SetGWorld(world, NULL);
    ForeColor(blackColor);
    BackColor(whiteColor);
    CopyBits((BitMap *)*(**screen).gdPMap, (BitMap *)*pixels, &global, &local, srcCopy, NULL);
    SetGWorld(saved_port, saved_device);

    base = (unsigned char *)GetPixBaseAddr(pixels);
    row_bytes = (**pixels).rowBytes & 0x3FFF;
    fprintf(out, "SNAP %s %d %d\n", name, width, height);
    for (y = 0; y < height; y++) {
        const unsigned char *p = base + y * row_bytes;
        unsigned long run_colour = 0;
        int run = 0;
        for (x = 0; x < width; x++) {
            unsigned long c = (unsigned long)p[x * 4 + 1] << 16 | (unsigned long)p[x * 4 + 2] << 8 | p[x * 4 + 3];
            if (run && c == run_colour) {
                run++;
                continue;
            }
            if (run) fprintf(out, "%d*%06lX ", run, run_colour);
            run_colour = c;
            run = 1;
        }
        fprintf(out, "%d*%06lX\n", run, run_colour);
    }
    UnlockPixels(pixels);
    DisposeGWorld(world);
    return 1;
}
