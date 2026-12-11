#pragma once
// A PNG writer for the desktop (tests, screenshots): an RGB565 frame (the colour canvas's, ui/canvas.h), each pixel `scale` x `scale`,
// uncompressed (zlib's "stored" blocks): big files, no dependency. Desktop only (stdio, malloc). Portable C (header only: static
// inline), usable from C++.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline uint32_t png__crc_add(uint32_t c, const uint8_t *p, size_t n) {
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t k = 0; k < 256; k++) {
            uint32_t v = k;
            for (int b = 0; b < 8; b++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            table[k] = v;
        }
        made = true;
    }
    for (size_t i = 0; i < n; i++) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c;
}
static inline void png__be32(uint8_t *p, uint32_t x) { p[0] = (uint8_t)(x >> 24); p[1] = (uint8_t)(x >> 16); p[2] = (uint8_t)(x >> 8); p[3] = (uint8_t)x; }
static inline bool png__chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n) {
    uint8_t h[8];
    png__be32(h, n);
    memcpy(h + 4, type, 4);
    bool ok = fwrite(h, 1, 8, f) == 8 && (!n || fwrite(data, 1, n, f) == n);
    png__be32(h, png__crc_add(png__crc_add(0xFFFFFFFFu, (const uint8_t *)type, 4), data, n) ^ 0xFFFFFFFFu);
    return ok && fwrite(h, 1, 4, f) == 4;
}

// `frame`: w x h pixels, row by row. False when the file could not be written.
static inline bool png_write_rgb565(const char *path, const uint16_t *frame, int w, int h, int scale) {
    if (scale < 1) scale = 1;
    const int pw = w * scale, ph = h * scale;
    const size_t row = 1 + 3 * (size_t)pw, raw_n = row * (size_t)ph;
    const size_t z_cap = 2 + raw_n + (raw_n / 65535 + 1) * 5 + 4;
    uint8_t *raw = (uint8_t *)malloc(raw_n ? raw_n : 1), *z = (uint8_t *)malloc(z_cap);
    if (!raw || !z) { free(raw); free(z); return false; }
    for (int y = 0; y < ph; y++) {
        uint8_t *r = raw + (size_t)y * row;
        *r++ = 0;                                               // the row's filter: none
        for (int x = 0; x < pw; x++) {
            const uint16_t v = frame[(y / scale) * w + x / scale];
            const uint8_t R = (uint8_t)((v >> 11) << 3), G = (uint8_t)(((v >> 5) & 0x3F) << 2), B = (uint8_t)((v & 0x1F) << 3);
            *r++ = (uint8_t)(R | R >> 5); *r++ = (uint8_t)(G | G >> 6); *r++ = (uint8_t)(B | B >> 5);
        }
    }
    uint8_t *o = z;
    *o++ = 0x78; *o++ = 0x01;
    uint32_t a = 1, b = 0;                                      // Adler-32
    for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t at = 0; at < raw_n || at == 0; at += 65535) {
        const size_t n = raw_n - at < 65535 ? raw_n - at : 65535;
        *o++ = at + n >= raw_n ? 1 : 0;
        *o++ = (uint8_t)n; *o++ = (uint8_t)(n >> 8); *o++ = (uint8_t)~n; *o++ = (uint8_t)(~n >> 8);
        memcpy(o, raw + at, n);
        o += n;
        if (n == 0) break;
    }
    png__be32(o, (b << 16) | a);
    o += 4;
    uint8_t ihdr[13];
    png__be32(ihdr, (uint32_t)pw); png__be32(ihdr + 4, (uint32_t)ph);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;    // 8 bits, RGB
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    FILE *f = fopen(path, "wb");
    bool ok = f && fwrite(sig, 1, 8, f) == 8 && png__chunk(f, "IHDR", ihdr, 13) && png__chunk(f, "IDAT", z, (uint32_t)(o - z)) &&
              png__chunk(f, "IEND", NULL, 0);
    if (f && fclose(f) != 0) ok = false;
    free(raw);
    free(z);
    return ok;
}
