#include "audio.h"
#include <cmath>
#include <cstring>
#include <SDL.h>
#include "vmath.h"

static const int SR = 48000;
static const float TAU = 6.2831853f;

bool Audio::init() {
    Rng r(99);
    auto make = [&](Sfx s, float secs) -> std::vector<float>& { buf[s].assign((size_t)(secs * SR), 0); return buf[s]; };
    auto noise = [&] { return r.r(-1, 1); };
    // one-pole filtered noise burst added to a buffer
    auto burst = [&](std::vector<float>& b, float at, float decay, float cutoff, float amp) {
        float y = 0, k = 1 - std::exp(-TAU * cutoff / SR);
        for (size_t i = (size_t)(at * SR), j = 0; i < b.size() && j < (size_t)(decay * 7 * SR); i++, j++) {
            y += k * (noise() - y);
            b[i] += y * amp * std::exp(-(float)j / (decay * SR));
        }
    };
    auto tone = [&](std::vector<float>& b, float at, float f0, float f1, float decay, float amp) {
        float ph = 0;
        for (size_t i = (size_t)(at * SR), j = 0; i < b.size() && j < (size_t)(decay * 7 * SR); i++, j++) {
            float t = (float)j / SR;
            ph += TAU * (f1 + (f0 - f1) * std::exp(-t * 14)) / SR;
            b[i] += std::sin(ph) * amp * std::exp(-t / decay) * std::min(1.0f, t * 800);
        }
    };
    { auto& b = make(S_BOOM, 1.6f); tone(b, 0, 150, 42, 0.30f, 0.9f); burst(b, 0, 0.05f, 5000, 1.0f); burst(b, 0.01f, 0.28f, 500, 2.2f); burst(b, 0.1f, 0.5f, 160, 2.0f); }
    { auto& b = make(S_EXPLODE, 2.4f); tone(b, 0, 110, 30, 0.5f, 1.0f); burst(b, 0, 0.09f, 7000, 1.1f); burst(b, 0, 0.45f, 700, 2.6f); burst(b, 0.15f, 0.8f, 220, 2.6f);
      for (int i = 0; i < 24; i++) burst(b, r.r(0.1f, 1.2f), 0.02f, 3500, r.r(0.1f, 0.4f)); }
    for (Sfx s : {S_CRACK1, S_CRACK2, S_CRACK3}) {
        auto& b = make(s, 0.7f);
        burst(b, 0, 0.03f, 4200, 1.0f); burst(b, 0, 0.09f, 900, 1.8f); tone(b, 0, r.r(150, 220), 70, 0.07f, 0.6f);
        for (int i = 0; i < 9; i++) burst(b, r.r(0.02f, 0.45f), r.r(0.006f, 0.02f), r.r(1500, 5000), r.r(0.15f, 0.55f));
    }
    for (Sfx s : {S_WOOD1, S_WOOD2}) {
        auto& b = make(s, 0.4f);
        burst(b, 0, 0.012f, 6000, 0.8f);
        for (float f : {310.0f, 520.0f, 870.0f}) tone(b, r.r(0, 0.01f), f * r.r(0.9f, 1.15f), f, 0.05f, 0.4f);
        burst(b, r.r(0.05f, 0.1f), 0.01f, 5000, 0.5f);
    }
    { auto& b = make(S_GLASS, 0.9f); burst(b, 0, 0.02f, 9000, 0.5f);
      for (int i = 0; i < 34; i++) { float f = r.r(2200, 7800); tone(b, r.r(0, 0.4f) * r.f(), f, f, r.r(0.02f, 0.11f), r.r(0.04f, 0.16f)); } }
    { auto& b = make(S_RUMBLE, 3.2f); float y = 0, z = 0;
      for (size_t i = 0; i < b.size(); i++) { float t = (float)i / b.size(); y += 0.018f * (noise() - y); z += 0.05f * (y - z); b[i] = z * 9 * std::sin(t * 3.14159f) * (1 - t * 0.4f); }
      for (int i = 0; i < 40; i++) burst(b, r.r(0.1f, 2.4f), r.r(0.01f, 0.05f), r.r(500, 2500), r.r(0.1f, 0.5f)); }
    auto bell = [&](std::vector<float>& b, float at, float f, float a) { tone(b, at, f, f, 0.5f, a); tone(b, at, f * 2.01f, f * 2.01f, 0.28f, a * 0.45f); tone(b, at, f * 3.9f, f * 3.9f, 0.12f, a * 0.25f); };
    { auto& b = make(S_CHIME, 2.6f); int i = 0; for (float f : {523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f}) bell(b, 0.09f * i++, f, 0.28f); }
    { auto& b = make(S_FANFARE, 4.5f); int i = 0; for (float f : {392.0f, 523.25f, 659.25f, 783.99f, 659.25f, 783.99f, 1046.5f}) bell(b, 0.16f * i++, f, 0.3f);
      for (float f : {261.6f, 329.6f, 392.0f, 523.25f}) bell(b, 1.15f, f, 0.3f); }
    { auto& b = make(S_PING, 1.4f); bell(b, 0, 880, 0.22f); bell(b, 0.12f, 1318.5f, 0.18f); }
    { auto& b = make(S_CLICK, 0.08f); burst(b, 0, 0.004f, 5000, 0.8f); tone(b, 0, 900, 700, 0.01f, 0.4f); }
    { auto& b = make(S_BELL, 4.5f); burst(b, 0, 0.012f, 6000, 0.7f);  // a big bell: hum, strike note and clashing overtones
      float a = 0.30f, d = 1.1f; for (float f : {146.8f, 293.7f, 349.2f, 440.0f, 587.3f, 881.0f, 1210.0f}) { tone(b, 0, f, f, d, a); d *= 0.72f; a *= 0.85f; } }

    { auto& b = make(S_SPLASH, 1.6f); burst(b, 0, 0.05f, 1800, 1.4f); burst(b, 0.03f, 0.22f, 2600, 0.9f); burst(b, 0.12f, 0.35f, 1100, 0.8f);
      for (int i = 0; i < 16; i++) { float f = r.r(500, 1400); tone(b, r.r(0.15f, 1.0f), f, f * 1.5f, 0.02f, r.r(0.02f, 0.07f)); } }

    voices.reserve(64);
    SDL_AudioSpec want;
    memset(&want, 0, sizeof want);
    want.freq = SR; want.format = AUDIO_F32; want.channels = 2; want.samples = 512; want.callback = callback; want.userdata = this;
    dev = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
    if (!dev) return false;
    SDL_PauseAudioDevice(dev, 0);
    return true;
}
void Audio::shutdown() { if (dev) SDL_CloseAudioDevice(dev); dev = 0; }

void Audio::play(Sfx s, float vol, float pan, float rate) {
    if (!dev || muted || vol < 0.01f) return;
    pan = clampf(pan, -1, 1);
    Voice v{&buf[s], 0, rate, vol * std::sqrt(0.5f * (1 - pan * 0.8f)), vol * std::sqrt(0.5f * (1 + pan * 0.8f))};
    SDL_LockAudioDevice(dev);
    if (voices.size() < 48) voices.push_back(v);
    SDL_UnlockAudioDevice(dev);
}
void Audio::callback(void* self, unsigned char* out, int bytes) {
    Audio& a = *(Audio*)self;
    float* o = (float*)out;
    int n = bytes / 8;
    memset(out, 0, (size_t)bytes);
    for (size_t k = 0; k < a.voices.size();) {
        Voice& v = a.voices[k];
        const auto& b = *v.b;
        bool end = false;
        for (int i = 0; i < n; i++) {
            size_t p = (size_t)v.pos;
            if (p + 1 >= b.size()) { end = true; break; }
            float f = (float)(v.pos - (double)p), s = b[p] + (b[p + 1] - b[p]) * f;
            o[i * 2] += s * v.l; o[i * 2 + 1] += s * v.r;
            v.pos += v.rate;
        }
        if (end) { v = a.voices.back(); a.voices.pop_back(); } else k++;
    }
    for (int i = 0; i < n * 2; i++) o[i] = std::tanh(o[i] * 0.9f);
}
