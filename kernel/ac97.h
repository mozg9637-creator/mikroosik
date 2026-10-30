#ifndef AC97_H
#define AC97_H
#include <stdint.h>

// Драйвер Intel AC'97 (QEMU -device AC97, VirtualBox, VMware и многие ПК):
// настоящее PCM-воспроизведение 48 кГц стерео 16 бит через DMA (bus mastering).
int  ac97_init(void);                 // 1 = карта найдена и инициализирована (нужна куча ядра)
int  ac97_ready(void);
const char* ac97_name(void);
// Воспроизведение: buf (kmalloc, 16-бит стерео, frames кадров) передаётся драйверу
// и освобождается им. wait=1 - вернуться после окончания звука. Макс. ~21 с.
int  ac97_play_owned(int16_t* buf, uint32_t frames, int wait);
void ac97_stop(void);
int  ac97_playing(void);
void ac97_set_volume(int percent);    // 0..100
int  ac97_get_volume(void);

#endif
