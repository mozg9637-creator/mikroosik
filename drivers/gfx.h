#ifndef GFX_H
#define GFX_H
#include <stdint.h>

typedef struct {
    uint32_t* framebuffer;
    uint32_t* backbuffer;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint8_t  bpp;
} gfx_context_t;

void gfx_init(gfx_context_t* ctx, uint64_t fb_addr, uint32_t width, uint32_t height, uint32_t pitch, uint8_t bpp);
void gfx_put_pixel(gfx_context_t* ctx, int x, int y, uint32_t color);
void gfx_fill_rect(gfx_context_t* ctx, int x, int y, int w, int h, uint32_t color);
void gfx_draw_rect(gfx_context_t* ctx, int x, int y, int w, int h, uint32_t color);
void gfx_draw_char(gfx_context_t* ctx, int x, int y, char c, uint32_t color);
void gfx_draw_string(gfx_context_t* ctx, int x, int y, const char* str, uint32_t color);
void gfx_clear(gfx_context_t* ctx, uint32_t color);
void gfx_swap_buffers(gfx_context_t* ctx);

// Рисует bitmap (src_w x src_h пикселей ARGB) в прямоугольник dst_w x dst_h,
// с масштабированием методом ближайшего соседа. Используется для иконок и обоев.
void gfx_draw_bitmap_scaled(gfx_context_t* ctx, int x, int y, int dst_w, int dst_h,
                             const uint32_t* src, int src_w, int src_h);
void gfx_fill_gradient_v(gfx_context_t* ctx, int x, int y, int w, int h, uint32_t top, uint32_t bottom);
void gfx_fill_rounded_rect(gfx_context_t* ctx, int x, int y, int w, int h, int r, uint32_t color);

// --- Яркая, современная цветовая тема MiniOS ---
#define COLOR_DESKTOP   0x1B2838
#define COLOR_WINDOW_BG 0xF4F6FA
#define COLOR_TITLEBAR  0x2E86FF
#define COLOR_TITLEBAR2 0x8A4DFF
#define COLOR_TITLETEXT 0xFFFFFF
#define COLOR_BORDER    0x1B2838
#define COLOR_BLACK     0x000000
#define COLOR_WHITE     0xFFFFFF
#define COLOR_TASKBAR   0x151E2B
#define COLOR_ACCENT    0x00E5A0
#define COLOR_CURSOR    0x000000
#define COLOR_DANGER    0xFF5C7A

// --- Терминал (окно CMD и полноэкранный DOS-режим) ---
#define COLOR_TERM_BG   0x0C0C0C
#define COLOR_TERM_FG   0x2FE86B

// --- Экран синего "смерти" (аппаратные исключения) ---
#define COLOR_BSOD_BG   0x0A1F6B
#define COLOR_BSOD_FG   0xFFFFFF

#endif
