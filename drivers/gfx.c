#include "gfx.h"
#include "font8x8.h"

#define BACKBUFFER_MAX_PIXELS (1024 * 768)
static uint32_t backbuffer_storage[BACKBUFFER_MAX_PIXELS];

void gfx_init(gfx_context_t* ctx, uint64_t fb_addr, uint32_t width, uint32_t height, uint32_t pitch, uint8_t bpp) {
    ctx->framebuffer = (uint32_t*)(uintptr_t)fb_addr;
    ctx->backbuffer = backbuffer_storage;
    ctx->width = width;
    ctx->height = height;
    ctx->pitch = pitch;
    ctx->bpp = bpp;
}

void gfx_put_pixel(gfx_context_t* ctx, int x, int y, uint32_t color) {
    if (x < 0 || y < 0 || (uint32_t)x >= ctx->width || (uint32_t)y >= ctx->height) return;
    ctx->backbuffer[y * ctx->width + x] = color;
}

void gfx_fill_rect(gfx_context_t* ctx, int x, int y, int w, int h, uint32_t color) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w; if (x1 > (int)ctx->width) x1 = (int)ctx->width;
    int y1 = y + h; if (y1 > (int)ctx->height) y1 = (int)ctx->height;

    for (int row = y0; row < y1; row++) {
        uint32_t* dst = &ctx->backbuffer[row * ctx->width + x0];
        for (int col = x0; col < x1; col++) {
            *dst++ = color;
        }
    }
}

void gfx_draw_rect(gfx_context_t* ctx, int x, int y, int w, int h, uint32_t color) {
    for (int i = 0; i < w; i++) {
        gfx_put_pixel(ctx, x + i, y, color);
        gfx_put_pixel(ctx, x + i, y + h - 1, color);
    }
    for (int j = 0; j < h; j++) {
        gfx_put_pixel(ctx, x, y + j, color);
        gfx_put_pixel(ctx, x + w - 1, y + j, color);
    }
}

void gfx_draw_char(gfx_context_t* ctx, int x, int y, char c, uint32_t color) {
    const uint8_t* glyph = font8x8_get(c);
    for (int row = 0; row < 8; row++) {
        uint8_t bits = glyph[row];
        for (int col = 0; col < 8; col++) {
            if (bits & (0x80 >> col)) {
                gfx_put_pixel(ctx, x + col, y + row, color);
            }
        }
    }
}

void gfx_draw_string(gfx_context_t* ctx, int x, int y, const char* str, uint32_t color) {
    int cx = x;
    while (*str) {
        if (*str == '\n') { y += 10; cx = x; }
        else { gfx_draw_char(ctx, cx, y, *str, color); cx += 8; }
        str++;
    }
}

void gfx_clear(gfx_context_t* ctx, uint32_t color) {
    uint32_t total_pixels = ctx->width * ctx->height;
    for (uint32_t i = 0; i < total_pixels; i++) {
        ctx->backbuffer[i] = color;
    }
}

void gfx_draw_bitmap_scaled(gfx_context_t* ctx, int x, int y, int dst_w, int dst_h,
                             const uint32_t* src, int src_w, int src_h) {
    for (int row = 0; row < dst_h; row++) {
        int sy = (row * src_h) / dst_h;
        if (sy >= src_h) sy = src_h - 1;
        for (int col = 0; col < dst_w; col++) {
            int sx = (col * src_w) / dst_w;
            if (sx >= src_w) sx = src_w - 1;
            gfx_put_pixel(ctx, x + col, y + row, src[sy * src_w + sx]);
        }
    }
}

void gfx_fill_gradient_v(gfx_context_t* ctx, int x, int y, int w, int h, uint32_t top, uint32_t bottom) {
    int tr = (top >> 16) & 0xFF, tg = (top >> 8) & 0xFF, tb = top & 0xFF;
    int br = (bottom >> 16) & 0xFF, bg = (bottom >> 8) & 0xFF, bb = bottom & 0xFF;
    for (int row = 0; row < h; row++) {
        int r = tr + ((br - tr) * row) / (h > 1 ? h - 1 : 1);
        int g = tg + ((bg - tg) * row) / (h > 1 ? h - 1 : 1);
        int b = tb + ((bb - tb) * row) / (h > 1 ? h - 1 : 1);
        uint32_t color = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        for (int col = 0; col < w; col++) {
            gfx_put_pixel(ctx, x + col, y + row, color);
        }
    }
}

void gfx_fill_rounded_rect(gfx_context_t* ctx, int x, int y, int w, int h, int r, uint32_t color) {
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    gfx_fill_rect(ctx, x + r, y, w - 2 * r, h, color);
    gfx_fill_rect(ctx, x, y + r, w, h - 2 * r, color);
    for (int cy = 0; cy < r; cy++) {
        for (int cx = 0; cx < r; cx++) {
            int dx = r - cx, dy = r - cy;
            if (dx * dx + dy * dy <= r * r) {
                gfx_put_pixel(ctx, x + cx, y + cy, color);
                gfx_put_pixel(ctx, x + w - 1 - cx, y + cy, color);
                gfx_put_pixel(ctx, x + cx, y + h - 1 - cy, color);
                gfx_put_pixel(ctx, x + w - 1 - cx, y + h - 1 - cy, color);
            }
        }
    }
}

void gfx_swap_buffers(gfx_context_t* ctx) {
    uint8_t* dst_row = (uint8_t*)ctx->framebuffer;
    uint32_t* src = ctx->backbuffer;

    for (uint32_t y = 0; y < ctx->height; y++) {
        uint32_t* dst = (uint32_t*)dst_row;
        uint32_t* s = src;
        uint32_t count = ctx->width;
        while (count--) {
            *dst++ = *s++;
        }
        src += ctx->width;
        dst_row += ctx->pitch;
    }
}
