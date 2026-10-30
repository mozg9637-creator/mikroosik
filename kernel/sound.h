#ifndef SOUND_H
#define SOUND_H
#include <stdint.h>

// Звук: если найдена карта AC'97 - настоящий PCM-звук (синтезатор, WAV);
// иначе запасной вариант - PC-speaker (канал 2 PIT).
int         snd_init(void);                    // 1 = аппаратная звуковая карта
int         snd_hw(void);                      // 1 = AC'97, 0 = PC-speaker
const char* snd_device(void);
void snd_enable(int on);
int  snd_enabled(void);
void snd_set_volume(int percent);
int  snd_get_volume(void);
void snd_stop(void);
void snd_tone(uint32_t freq_hz, uint32_t ms);  // блокирующий тон
int  snd_play(const char* melody);             // "C4 E4 G4:500 R C5"; нот сыграно или -1
int  snd_play_pcm48(int16_t* kbuf, uint32_t frames, int wait);  // буфер из kmalloc, отдаётся драйверу
int  snd_note_parse(const char* tok, uint32_t* freq, uint32_t* ms);
void snd_boot(void);
void snd_ok(void);
void snd_error(void);
void snd_notify(void);
void snd_click(void);
void snd_shutdown(void);

#endif
