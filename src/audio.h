// All sounds are synthesised at startup and mixed in a callback.
#pragma once
#include <vector>
enum Sfx { S_BOOM, S_EXPLODE, S_CRACK1, S_CRACK2, S_CRACK3, S_WOOD1, S_WOOD2, S_GLASS, S_RUMBLE, S_CHIME, S_FANFARE, S_PING, S_CLICK, S_BELL, S_SPLASH, S_COUNT };
struct Audio {
    bool init();
    void shutdown();
    void play(Sfx s, float vol, float pan = 0, float rate = 1);
    bool muted = false;
private:
    struct Voice { const std::vector<float>* b; double pos; float rate, l, r; };
    static void callback(void* self, unsigned char* out, int bytes);
    std::vector<float> buf[S_COUNT];
    std::vector<Voice> voices;
    unsigned dev = 0;
};
