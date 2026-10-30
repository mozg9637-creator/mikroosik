#ifndef WAV_H
#define WAV_H
#include <stdint.h>

// Разбор WAV (PCM 8/16 бит, моно/стерео, любая частота 4-192 кГц) и приведение
// к 48 кГц стерео 16 бит с линейной интерполяцией. Возвращает 0 или текст ошибки.
const char* wav_to_pcm48(const uint8_t* file, uint32_t size, int16_t* out, uint32_t max_frames, uint32_t* out_frames);

#endif
