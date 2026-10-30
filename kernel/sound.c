#include "sound.h"
#include "synth.h"
#include "ac97.h"
#include "heap.h"
#include "io.h"
#include "pit.h"

static int g_on = 1;
int snd_note_parse(const char* t, uint32_t* f, uint32_t* ms) { return syn_note_parse(t, f, ms); }

int snd_init(void) { return ac97_init(); }
int snd_hw(void) { return ac97_ready(); }
const char* snd_device(void) { return ac97_ready() ? ac97_name() : "PC speaker"; }
void snd_enable(int on) { g_on = on; if (!on) snd_stop(); }
int  snd_enabled(void) { return g_on; }
void snd_set_volume(int v) { ac97_set_volume(v); }
int  snd_get_volume(void) { return ac97_get_volume(); }

/* ---------- PC-speaker (запасной вариант) ---------- */
static void spk_stop(void) { outb(0x61, (uint8_t)(inb(0x61) & 0xFC)); }
static void spk_on(uint32_t freq) {
    if (freq < 20) freq = 20;
    if (freq > 20000) freq = 20000;
    uint32_t div = 1193182u / freq;
    outb(0x43, 0xB6); outb(0x42, (uint8_t)(div & 0xFF)); outb(0x42, (uint8_t)(div >> 8));
    outb(0x61, (uint8_t)(inb(0x61) | 0x03));
}
static void wait_ms(uint32_t ms) { uint32_t t = (ms * 60u + 999u) / 1000u; pit_wait_ticks(t ? t : 1); }

void snd_stop(void) { spk_stop(); ac97_stop(); }

/* ---------- AC'97: рендер в буфер и воспроизведение ---------- */
typedef struct { uint16_t freq, start, dur; uint8_t wave, vol; uint16_t decay; } nt_t;

static int render_play(const nt_t* n, int count, int wait) {
    uint32_t end = 0;
    for (int i = 0; i < count; i++) { uint32_t e = (uint32_t)n[i].start + n[i].dur + 50; if (e > end) end = e; }
    if (end > 20000) end = 20000;
    uint32_t frames = end * 48u;
    int16_t* b = (int16_t*)kcalloc(frames * 2, sizeof(int16_t));
    if (!b) return 0;
    for (int i = 0; i < count; i++)
        syn_add_note(b, frames, (uint32_t)n[i].start * 48u, n[i].freq, n[i].dur, (syn_wave_t)n[i].wave, n[i].vol, n[i].decay);
    return ac97_play_owned(b, frames, wait);
}

int snd_play_pcm48(int16_t* kbuf, uint32_t frames, int wait) {
    if (!ac97_ready()) { if (kbuf) kfree(kbuf); return 0; }
    return ac97_play_owned(kbuf, frames, wait);
}

void snd_tone(uint32_t freq, uint32_t ms) {
    if (!g_on) return;
    if (ac97_ready()) { nt_t n = { (uint16_t)freq, 0, (uint16_t)ms, WAVE_SINE, 70, 0 }; render_play(&n, 1, 1); return; }
    spk_on(freq); wait_ms(ms); spk_stop();
}

int snd_play(const char* m) {
    char tok[24]; uint32_t f, ms;
    static nt_t list[256]; int cnt = 0, n = 0; uint32_t t = 0;
    const char* s = m;
    while (*s) {                                   /* разбор целиком, чтобы не играть полмелодии при ошибке */
        while (*s == ' ') s++;
        if (!*s) break;
        int k = 0; while (*s && *s != ' ') { if (k < 23) tok[k++] = *s; s++; }
        tok[k] = 0;
        if (!syn_note_parse(tok, &f, &ms)) return -1;
        if (cnt < 256 && t + ms <= 20000) {
            nt_t x = { (uint16_t)f, (uint16_t)t, (uint16_t)ms, WAVE_BELL, 70, (uint16_t)(ms < 150 ? 150 : ms) };
            if (f) list[cnt++] = x;
        }
        t += ms; n++;
    }
    if (!g_on) return n;
    if (ac97_ready()) { if (cnt) render_play(list, cnt, 1); return n; }
    for (int i = 0, tcur = 0; i < cnt; i++) {      /* PC-speaker: последовательно, с паузами */
        if (list[i].start > tcur) wait_ms((uint32_t)(list[i].start - tcur));
        spk_on(list[i].freq); wait_ms(list[i].dur); spk_stop(); tcur = list[i].start + list[i].dur;
    }
    return n;
}

/* ---------- готовые звуки ---------- */
void snd_boot(void) {
    if (!g_on) return;
    if (ac97_ready()) {
        static const nt_t c[] = { {523,0,900,WAVE_BELL,60,500}, {659,130,900,WAVE_BELL,60,500}, {784,260,1000,WAVE_BELL,60,550}, {1047,390,1400,WAVE_BELL,65,700}, {262,0,1200,WAVE_SINE,25,600} };
        render_play(c, 5, 0); return;
    }
    spk_on(523); wait_ms(90); spk_on(659); wait_ms(90); spk_on(784); wait_ms(90); spk_on(1047); wait_ms(220); spk_stop();
}
void snd_ok(void) {
    if (!g_on) return;
    if (ac97_ready()) { static const nt_t c[] = { {1319,0,300,WAVE_BELL,55,120}, {1760,90,500,WAVE_BELL,55,220} }; render_play(c, 2, 0); return; }
    spk_on(880); wait_ms(100); spk_stop();
}
void snd_error(void) {
    if (!g_on) return;
    if (ac97_ready()) { static const nt_t c[] = { {196,0,220,WAVE_SAW,45,0}, {147,200,420,WAVE_SAW,45,0} }; render_play(c, 2, 0); return; }
    spk_on(220); wait_ms(160); spk_on(165); wait_ms(240); spk_stop();
}
void snd_notify(void) {
    if (!g_on) return;
    if (ac97_ready()) { static const nt_t c[] = { {784,0,500,WAVE_BELL,55,250}, {1047,140,700,WAVE_BELL,55,350} }; render_play(c, 2, 0); return; }
    spk_on(784); wait_ms(80); spk_on(1047); wait_ms(120); spk_stop();
}
void snd_click(void) {
    if (!g_on || !ac97_ready()) return;            /* на PC-speaker щелчки раздражают - только настоящий звук */
    static const nt_t c[] = { {1800,0,30,WAVE_SINE,35,8} };
    render_play(c, 1, 0);
}
void snd_shutdown(void) {
    if (!g_on) return;
    if (ac97_ready()) {
        static const nt_t c[] = { {784,0,600,WAVE_BELL,60,300}, {659,160,600,WAVE_BELL,60,300}, {523,320,700,WAVE_BELL,60,350}, {262,480,1300,WAVE_BELL,65,700} };
        render_play(c, 4, 1); return;
    }
    spk_on(784); wait_ms(120); spk_on(659); wait_ms(120); spk_on(523); wait_ms(220); spk_stop();
}
