// The structures to break open, and where their orbs are hidden.
#pragma once
#include <string>
#include <vector>
#include "physics.h"

enum { MANSION, LIGHTHOUSE, SHIP, CONSERVATORY, KINDS };
struct Kind {
    const char *name, *noun, *arg;  // on the title screen, in sentences, on the command line
    const char* hint;               // shown at the start of a game
    float lookY;                    // height the title camera looks at
};
extern const Kind kKind[KINDS];

struct Spot {
    V3 pos;                    // where the orb sits
    std::string name;
    std::vector<int> chest;    // pieces of the chest around it
    bool orb = false;
    bool sure = false;         // always holds an orb
};

struct Rect { float x0, x1, z0, z1; };

struct Site {
    std::vector<Spot> spots;
    std::vector<int> lamps;    // pieces that glow
    float glow = 1;            // how strongly
    struct Jet { V3 pos; float r, up; int basin; };  // drops rise at speed `up` from a circle, while that basin holds water
    std::vector<Jet> jets;
};

void buildSite(World& w, Site& m, int kind, uint32_t seed, int orbs);
