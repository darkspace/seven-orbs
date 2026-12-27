#include "site.h"

void planMansion(World& w, Site& m, Rng& rng);
void planLighthouse(World& w, Site& m, Rng& rng);
void planShip(World& w, Site& m, Rng& rng);

const Kind kKind[KINDS] = {
    {"Mansion", "mansion", "mansion", "Blast a way in or walk through the front door.", 7},
    {"Lighthouse", "lighthouse", "lighthouse", "Climb the tower from inside, or bring it down.", 9},
    {"Pirate ship", "ship", "ship", "Board by the scaffold stairs, or shoot holes in the hull.", 9},
};

void buildSite(World& w, Site& m, int kind, uint32_t seed, int orbs) {
    w.clear();
    m = Site();
    Rng rng(seed);
    (kind == LIGHTHOUSE ? planLighthouse : kind == SHIP ? planShip : planMansion)(w, m, rng);
    w.removeOverlaps(M_ROOF, 0.14f);
    w.finishBuild();

    // Shuffle the hiding places and fill the first few.
    std::vector<int> o;
    for (int i = 0; i < (int)m.spots.size(); i++) o.push_back(i);
    for (int i = (int)o.size() - 1; i > 0; i--) std::swap(o[i], o[rng.i(i + 1)]);
    for (int i = 0; i < orbs && i < (int)o.size(); i++) m.spots[o[i]].orb = true;
}
