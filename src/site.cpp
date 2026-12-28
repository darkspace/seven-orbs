#include "site.h"

void planMansion(World& w, Site& m, Rng& rng);
void planLighthouse(World& w, Site& m, Rng& rng);
void planShip(World& w, Site& m, Rng& rng);
void planConservatory(World& w, Site& m, Rng& rng);

const Kind kKind[KINDS] = {
    {"Mansion", "mansion", "mansion", "Blast a way in or walk through the front door.", 7},
    {"Lighthouse", "lighthouse", "lighthouse", "Climb the tower from inside, or bring it down.", 9},
    {"Shipwreck", "wreck", "ship", "Climb in through the hole in the hull, or take the stairs on the left.", 8},
    {"Conservatory", "conservatory", "conservatory", "Go in through any of the three doors, or straight through the glass.", 7},
};

void buildSite(World& w, Site& m, int kind, uint32_t seed, int orbs) {
    w.clear();
    m = Site();
    static const int land[KINDS] = {LAWN, CAPE, BEACH, GARDEN};
    w.land.kind = land[kind];
    if (kind == LIGHTHOUSE) w.reserve = 9;  // or one shell could bring the whole tower down
    if (kind == CONSERVATORY) w.brittle = 0.3f;
    Rng rng(seed);
    (kind == LIGHTHOUSE ? planLighthouse : kind == SHIP ? planShip : kind == CONSERVATORY ? planConservatory : planMansion)(w, m, rng);
    w.removeOverlaps(M_ROOF, 0.14f);
    w.finishBuild();

    // Shuffle the hiding places and fill the first few.
    std::vector<int> o;
    for (int i = 0; i < (int)m.spots.size(); i++) o.push_back(i);
    for (int i = (int)o.size() - 1; i > 0; i--) std::swap(o[i], o[rng.i(i + 1)]);
    std::stable_partition(o.begin(), o.end(), [&](int i) { return m.spots[i].sure; });
    for (int i = 0; i < orbs && i < (int)o.size(); i++) m.spots[o[i]].orb = true;
}
