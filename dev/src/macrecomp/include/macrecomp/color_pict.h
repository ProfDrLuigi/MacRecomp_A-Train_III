#ifndef CLASSIC_COLOR_PICT_H
#define CLASSIC_COLOR_PICT_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    unsigned width, height;
    uint32_t *pixels;
} ClassicColorPicture;

/* Decode a version-2 indexed PackBitsRect picture with a source-copy transfer. */
int classic_color_pict_decode(const uint8_t *bytes, size_t length, ClassicColorPicture *result);
void classic_color_pict_dispose(ClassicColorPicture *picture);

#endif
