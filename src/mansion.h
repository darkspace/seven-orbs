// Procedural mansion: walls, floors, roofs, furniture and the orb hiding places.
#pragma once
#include <string>
#include <vector>
#include "physics.h"

struct Spot {
    V3 pos;                    // where the orb sits
    std::string name;
    std::vector<int> chest;    // pieces of the chest around it
    bool orb = false;
};

struct Rect { float x0, x1, z0, z1; };

struct Mansion {
    std::vector<Spot> spots;
};

void buildMansion(World& w, Mansion& m, uint32_t seed, int orbs);
