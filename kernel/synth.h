#ifndef SYNTH_H
#define SYNTH_H
#include <stdint.h>

// Программный синтезатор: 48 кГц, стерео, 16 бит. Чистая арифметика (без FPU
// и 64-битного деления), поэтому линкуется в ядро и тестируется на хосте.
#define SYN_RATE 48000u

typedef enum { WAVE_SINE = 0, WAVE_SQUARE, WAVE_SAW, WAVE_TRI, WAVE_BELL } syn_wave_t;

// Добавляет ноту в буфер (смешивание с насыщением). vol 0..100.
// decay_ms > 0 - экспоненциальное затухание (колокольчик/пианино), 0 - ровная нота.
void syn_add_note(int16_t* buf, uint32_t buf_frames, uint32_t start_frame,
                  uint32_t freq, uint32_t dur_ms, syn_wave_t w, int vol, uint32_t decay_ms);

// Нота вида "C4", "F#5:300", "R:200" -> частота (0 = пауза) и длительность. 1 = разобрано.
int syn_note_parse(const char* tok, uint32_t* freq, uint32_t* ms);

#endif
