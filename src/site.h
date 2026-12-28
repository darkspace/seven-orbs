// The structures to break open, and where their orbs are hidden.
#pragma once
#include <string>
#include <vector>
#include "physics.h"

enum { MANSION, LIGHTHOUSE, SHIP, KINDS };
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
    int lamp = -1;             // piece that glows, if any
};

void buildSite(World& w, Site& m, int kind, uint32_t seed, int orbs);
