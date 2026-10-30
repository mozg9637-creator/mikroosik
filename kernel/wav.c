#include "wav.h"

static uint32_t r32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t r16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static int tag(const uint8_t* p, const char* t) { return p[0] == (uint8_t)t[0] && p[1] == (uint8_t)t[1] && p[2] == (uint8_t)t[2] && p[3] == (uint8_t)t[3]; }

const char* wav_to_pcm48(const uint8_t* f, uint32_t size, int16_t* out, uint32_t max_frames, uint32_t* out_frames) {
    *out_frames = 0;
    if (size < 12 || !tag(f, "RIFF") || !tag(f + 8, "WAVE")) return "not a WAV file";
    uint32_t pos = 12, rate = 0, data = 0, dlen = 0; uint16_t fmt = 0, ch = 0, bits = 0; int have_fmt = 0;
    while (pos + 8 <= size) {
        uint32_t cl = r32(f + pos + 4), body = pos + 8;
        if (tag(f + pos, "fmt ") && cl >= 16 && body + 16 <= size) {
            fmt = r16(f + body); ch = r16(f + body + 2); rate = r32(f + body + 4); bits = r16(f + body + 14); have_fmt = 1;
            if (fmt == 0xFFFE && cl >= 26 && body + 26 <= size) fmt = r16(f + body + 24);
        } else if (tag(f + pos, "data")) {
            data = body; dlen = (body + cl > size || cl == 0xFFFFFFFFu) ? size - body : cl; break;
        }
        pos = body + cl + (cl & 1);
    }
    if (!have_fmt) return "WAV: no fmt chunk";
    if (!data) return "WAV: no data chunk";
    if (fmt != 1) return "WAV: only uncompressed PCM is supported";
    if (bits != 8 && bits != 16) return "WAV: only 8/16-bit supported";
    if (ch != 1 && ch != 2) return "WAV: only mono/stereo supported";
    if (rate < 4000 || rate > 192000) return "WAV: unsupported sample rate";
    uint32_t fb = (uint32_t)ch * (bits / 8), in_frames = dlen / fb;
    if (in_frames == 0) return "WAV: empty";
    const uint8_t* d = f + data;
    uint32_t src = 0, acc = 0, n = 0;
    while (n < max_frames && src < in_frames) {
        int32_t l[2], r[2]; uint32_t nx = src + 1 < in_frames ? src + 1 : src;
        for (int k = 0; k < 2; k++) {
            uint32_t idx = k ? nx : src; const uint8_t* p = d + idx * fb;
            if (bits == 16) { l[k] = (int16_t)r16(p); r[k] = ch == 2 ? (int16_t)r16(p + 2) : l[k]; }
            else { l[k] = ((int32_t)p[0] - 128) * 256; r[k] = ch == 2 ? ((int32_t)p[1] - 128) * 256 : l[k]; }
        }
        int32_t fr = (int32_t)((acc << 8) / 48000u);
        out[n * 2]     = (int16_t)(l[0] + (((l[1] - l[0]) * fr) >> 8));
        out[n * 2 + 1] = (int16_t)(r[0] + (((r[1] - r[0]) * fr) >> 8));
        n++; acc += rate;
        while (acc >= 48000u) { acc -= 48000u; src++; }
    }
    *out_frames = n;
    return 0;
}
