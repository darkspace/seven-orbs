// Headless checks for the destruction physics: build, stability, damage, settling, timing.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "../src/site.h"

static int fails = 0;
static void check(bool ok, const char* what) {
    printf("  [%s] %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) fails++;
}
static int attachedCount(const World& w) {
    int n = 0;
    for (int i = 0; i < w.origPieces; i++) n += w.P[i].body == 0;
    return n;
}
static void supported(const World& w) {
    for (int i = 0, k = 0; i < w.origPieces && k < 6; i++)
        if (w.P[i].body == 0 && w.P[i].limit == 0) { auto& p = w.P[i]; printf("    floating mat %d at %.2f %.2f %.2f half %.2f %.2f %.2f\n", p.mat, p.pos.x, p.pos.y, p.pos.z, p.half.x, p.half.y, p.half.z); k++; }
    check(w.unsupportedAtBuild == 0, "every piece is supported");
}
struct Timing { double sum = 0, worst = 0, structWorst = 0, pr = 0, na = 0, so = 0; int n = 0, maxActive = 0, maxContacts = 0; };
static void run(World& w, float secs, Timing& t) {
    for (int i = 0; i < (int)(secs * 60); i++) {
        w.step(1 / 60.0f);
        t.sum += w.stats.msStep; t.n++;
        if (w.stats.msStep > t.worst) { t.worst = w.stats.msStep; t.pr = w.stats.msPairs; t.na = w.stats.msNarrow; t.so = w.stats.msSolve; }
        t.structWorst = std::max(t.structWorst, w.stats.msStruct);
        t.maxActive = std::max(t.maxActive, w.stats.active);
        t.maxContacts = std::max(t.maxContacts, w.stats.contacts);
    }
}
static bool finite(const World& w) {
    for (auto& p : w.P) if (p.body > 0 && !(std::fabs(p.pos.x) + std::fabs(p.pos.y) + std::fabs(p.pos.z) < 1e4f)) return false;
    return true;
}
static void shoot(World& w, V3 from, V3 to, int kind) { w.fireBall(from, norm(to - from) * 52, 0.32f, kind); }

struct Stop { float x, z, y; const char* what; };
// Walks from stop to stop and checks the player arrives at the right height. A null name is just a waypoint.
static bool route(World& w, const char* name, V3 start, const std::vector<Stop>& stops, bool mayJump = false) {
    Walker p;
    p.pos = p.prev = start;
    for (const Stop& s : stops) {
        int i = 0;
        for (; i < 600; i++) {
            V3 d(s.x - p.pos.x, 0, s.z - p.pos.z);
            if (len(d) < 0.25f) break;
            // With mayJump, hop when something blocks the way, as a player would.
            bool stuck = len(V3(p.pos.x - p.prev.x, 0, p.pos.z - p.prev.z)) < 0.01f && i > 5;
            w.walk(p, norm(d) * 4.5f, mayJump && stuck, 1 / 60.0f);
            w.step(1 / 60.0f);
        }
        for (int k = 0; k < 20; k++) { w.walk(p, V3(), false, 1 / 60.0f); w.step(1 / 60.0f); }
        bool ok = i < 600 && p.pos.y > s.y - 0.12f && p.pos.y < s.y + 0.9f;  // may be standing on a door it knocked down
        if (s.what || !ok) { std::string t = std::string(name) + ": " + (s.what ? s.what : "waypoint"); check(ok, t.c_str()); }
        if (!ok) { printf("    wanted %.2f %.2f %.2f, at %.2f %.2f %.2f\n", s.x, s.y, s.z, p.pos.x, p.pos.y, p.pos.z); return false; }
    }
    return true;
}
static void walkTest(uint32_t seed) {
    World w;
    Site m;
    buildSite(w, m, MANSION, seed, 7);
    route(w, "house", {0, 0, 20}, {{0, 7, 1.2f, "climbs the porch"}, {0, 3, 1.2f, "enters the front door"}, {-5, 2.5f, 1.2f, "west room"},
          {-9.5f, 2.6f, 1.2f, "west wing"}, {-5, 2.5f, 1.2f, nullptr}, {0, 1.5f, 1.2f, "back to the hall"}, {0, -4.35f, 4.9f, "climbs the stairs"},
          {2, -4.35f, 4.9f, nullptr}, {2, 2.5f, 4.9f, "upstairs hall"}, {5, 2.5f, 4.9f, "bedroom"}, {9.5f, 2.6f, 4.9f, "east wing upstairs"}});
    route(w, "main attic", {2, 4.9f, 0}, {{1.8f, 4.3f, 4.9f, nullptr}, {0, 4.3f, 4.9f, nullptr}, {0, 0.2f, 8.6f, "goes up"}, {-3.5f, 0.2f, 8.6f, "walks about"},
          {0, 0.2f, 8.6f, nullptr}, {0, 4.3f, 4.9f, "comes back down"}});
    route(w, "west attic", {-12.75f, 4.9f, 1.5f}, {{-12.75f, 0, 4.9f, nullptr}, {-11.5f, 0, 4.9f, nullptr}, {-11.5f, -4.6f, 8.6f, "goes up"},
          {-10.4f, -4.6f, 8.6f, nullptr}, {-10.4f, -0.7f, 8.6f, "walks past the stairwell"}});
    route(w, "east attic", {10.25f, 4.9f, 1.5f}, {{10.25f, 0, 4.9f, nullptr}, {11.5f, 0, 4.9f, nullptr}, {11.5f, -4.6f, 8.6f, "goes up"},
          {10.4f, -4.6f, 8.6f, nullptr}, {10.4f, -0.7f, 8.6f, "walks past the stairwell"}});
    std::vector<Stop> t{{-13.6f, -5, 1.2f, nullptr}, {-15.87f, -5, 1.2f, "enters from the west wing"}};
    const float cx[] = {-15.87f, -17, -18.13f, -18.13f, -18.13f, -17, -15.87f, -15.87f}, cz[] = {-3.87f, -3.87f, -3.87f, -5, -6.13f, -6.13f, -6.13f, -5};
    for (int l = 0; l < 2; l++)
        for (int k = 0; k < 8; k++) t.push_back({cx[k], cz[k], 1.2f + 3.7f * (l + (k + 1) / 8.0f), k < 7 ? nullptr : l ? "reaches the top room" : "reaches the middle room"});
    for (int k = 6; k >= 0; k--) t.push_back({cx[k], cz[k], 4.9f + 3.7f * (k + 1) / 8.0f, nullptr});
    t.push_back({cx[7], cz[7], 4.9f, "comes back down"});
    route(w, "tower", {-13.6f, 1.2f, -3.2f}, t);
    check(attachedCount(w) > w.origPieces - 80, "walking alone does not damage the house");
    // A wall must stop the player.
    Walker p;
    p.pos = p.prev = {-11, 1.2f, 7};
    for (int i = 0; i < 300; i++) { w.walk(p, {0, 0, 8}, i % 60 == 0, 1 / 60.0f); w.step(1 / 60.0f); }
    check(p.pos.z < 8.75f, "walls are solid");
}

static int stairsLeft(const World& w) {
    int n = 0;
    for (int i = 0; i < w.origPieces; i++) n += w.P[i].mat == M_STAIR && w.P[i].body == 0;
    return n;
}
// One ball at each staircase must leave it climbable; shells must still be able to destroy it.
static void stairTest(uint32_t seed) {
    struct Shot { const char* name; V3 from, to, start; std::vector<Stop> path; };
    const std::vector<Stop> hall{{0, 1.0f, 1.2f, nullptr}, {0, -4.35f, 4.9f, "still climbable after one ball"}};
    const Shot shots[] = {
        {"hall, through the front door", {0, 1.65f, 14}, {0, 2.4f, 5}, {0, 1.2f, 2.5f}, hall},
        {"hall, low through the door", {0.3f, 1.65f, 11}, {0.3f, 1.7f, 0}, {0, 1.2f, 2.5f}, hall},
        {"hall, point blank", {0, 2.6f, 1}, {0.4f, 2.2f, -2}, {0, 1.2f, 2.5f}, hall},
        {"hall, from the side", {2.4f, 2.6f, -2}, {0, 2.2f, -2.4f}, {0, 1.2f, 2.5f}, hall},
        {"main attic", {0.3f, 6.5f, 4.5f}, {0, 6.2f, 2}, {1.8f, 4.9f, 4.3f}, {{0, 4.3f, 4.9f, nullptr}, {0, 0.2f, 8.6f, "still climbable after one ball"}}},
        {"west attic", {-11.5f, 6.5f, 0.5f}, {-11.5f, 6.2f, -3}, {-12.75f, 4.9f, 0.3f}, {{-11.5f, 0, 4.9f, nullptr}, {-11.5f, -4.6f, 8.6f, "still climbable after one ball"}}},
    };
    for (const Shot& t : shots) {
        World w;
        Site m;
        buildSite(w, m, MANSION, seed, 7);
        int n0 = stairsLeft(w);
        w.fireBall(t.from, norm(t.to - t.from) * 52, 0.24f, 1);
        for (int i = 0; i < 1500; i++) w.step(1 / 60.0f);  // long enough for fragments to clear
        printf("  %s: %d of %d stair blocks lost\n", t.name, n0 - stairsLeft(w), n0);
        check(n0 - stairsLeft(w) <= 6, "one ball only chips the stairs");
        route(w, t.name, t.start, t.path, true);
    }
    World w;
    Site m;
    buildSite(w, m, MANSION, seed, 7);
    int n0 = stairsLeft(w);
    for (int k = 0; k < 2; k++) {
        w.fireBall({0, 2.6f, 1}, norm(V3(0, 2.2f, -2.5f) - V3(0, 2.6f, 1)) * 52, 0.24f, 2);
        for (int i = 0; i < 200; i++) w.step(1 / 60.0f);
    }
    printf("  two shells: %d stair blocks lost\n", n0 - stairsLeft(w));
    check(n0 - stairsLeft(w) > 25, "shells still destroy stairs");
}

static void lighthouseTest(uint32_t seed) {
    World w;
    Site m;
    buildSite(w, m, LIGHTHOUSE, seed, 7);
    supported(w);
    // One turn of 16 treads per storey, starting at sector 2; see lighthouse.cpp.
    std::vector<Stop> up{{-6, 4.6f, 0.9f, "climbs the plinth"}, {-6, 2.3f, 0.9f, "enters the tower"}}, down;
    const char* names[] = {"reaches the first landing", "reaches the second landing", "reaches the top landing", "reaches the lamp room"};
    for (int s = 0; s < 4; s++)
        for (int k = 0; k < 16; k++) {
            float y = 0.9f + 3.6f * s + 0.225f * (k + 1), a = (2 + k) * 6.2831853f / 16, r = 3.3f - 0.05f * (y - 0.9f) - 0.66f;
            up.push_back({-6 + std::sin(a) * r, std::cos(a) * r, y, k == 15 ? names[s] : nullptr});
        }
    down.assign(up.begin() + 2, up.end() - 1);
    std::reverse(down.begin(), down.end());
    for (Stop& s : down) s.what = nullptr;
    down.back().what = "comes all the way down";
    up.push_back({-6 + 1.7f * std::sin(1.17f), 1.7f * std::cos(1.17f), 15.3f, nullptr});
    up.push_back({-4.3f, 0, 15.3f, nullptr});
    up.push_back({-2.6f, 0, 15.3f, "goes out to the gallery"});
    for (int k = 5; k < 16; k++) { float a = k * 6.2831853f / 16; up.push_back({-6 + std::sin(a) * 3.35f, std::cos(a) * 3.35f, 15.3f, k == 15 ? "walks round the gallery" : nullptr}); }
    route(w, "lighthouse", {-6, 0, 12}, up);
    route(w, "lighthouse", {up[65].x, 15.35f, up[65].z}, down);
    route(w, "cottage", {5.4f, 0, 9}, {{5.4f, 2, 1.2f, "enters"}, {8, 0.2f, 1.2f, "bedroom"}, {5.4f, 1.6f, 1.2f, nullptr}, {3.15f, 1.7f, 1.2f, nullptr},
          {3.15f, -2.5f, 4.9f, "goes up to the loft"}, {4.6f, -2.0f, 4.9f, nullptr}, {8, -0.4f, 4.9f, "walks about the loft"}}, true);
    check(attachedCount(w) > w.origPieces - 60, "walking alone does not damage it");
}
static void shipTest(uint32_t seed) {
    World w;
    Site m;
    buildSite(w, m, SHIP, seed, 7);
    supported(w);
    route(w, "ship", {-14, 0, 5.6f}, {{-2.8f, 5.6f, 7, "climbs the scaffold"}, {-2.8f, 2.5f, 7, "steps aboard"}, {-5.6f, 2.1f, 7, nullptr}, {-9.3f, 2.1f, 9.8f, "climbs to the quarterdeck"},
          {-10.2f, 0.9f, 9.8f, nullptr}, {-12.0f, 0, 9.8f, nullptr}, {-13.6f, 0, 9.8f, "enters the captain's cabin"}, {-12.0f, 0, 9.8f, nullptr}, {-10.2f, -0.9f, 9.8f, nullptr},
          {-9.4f, -1.4f, 9.8f, nullptr}, {-9.75f, -2.1f, 10.15f, nullptr}, {-13.2f, -2.1f, 12.6f, "climbs to the poop deck"}});
    route(w, "bow", {-1, 7, 0.9f}, {{1, -2.1f, 7, nullptr}, {4.6f, -2.1f, 7, nullptr}, {8.6f, -2.1f, 9.8f, "climbs to the forecastle"}});
    route(w, "cabins", {-6, 7, 0}, {{-10.2f, 0, 7, "enters the officers' cabin"}, {-6, 0, 7, nullptr}, {1, 1.3f, 7, nullptr}, {5.4f, 1.1f, 7, nullptr}, {7, 0, 7, nullptr}, {9.5f, 0, 7, "enters the forecastle"}});
    route(w, "hole", {3, 0, 16.5f}, {{7.8f, 15.6f, 0, nullptr}, {10.3f, 7.4f, 0, nullptr}, {9.1f, 5.5f, 0, "reaches the hole in the hull"}, {9.0f, 1.2f, 1.4f, "walks through it into the hold"}, {6.2f, 1.2f, 1.4f, "and along the hold"}}, true);
    route(w, "below", {-1, 7, 1.3f}, {{1.5f, 1.2f, 7, nullptr}, {1.6f, 0, 7, nullptr}, {5.6f, 0, 4.2f, "climbs down to the gun deck"}, {5.6f, 1.2f, 4.2f, nullptr}, {-2.9f, 1.2f, 4.2f, nullptr},
          {-3.0f, 0, 4.2f, nullptr}, {-7.2f, 0, 1.4f, "climbs down to the hold"}, {-7.2f, 1.2f, 1.4f, nullptr}, {5, 1.2f, 1.4f, "walks along the hold"}, {-7.2f, 1.2f, 1.4f, nullptr}, {-7.2f, 0, 1.4f, nullptr},
          {-3.0f, 0, 4.2f, "comes back up"}});
    check(attachedCount(w) > w.origPieces - 60, "walking alone does not damage it");
}
// Walks the conservatory, and checks that the fountain drains and the glass breaks without taking the dome down.
static void conservatoryTest(uint32_t seed) {
    World w;
    Site m;
    buildSite(w, m, CONSERVATORY, seed, 7);
    printf("  pieces %d, hiding places %zu\n", attachedCount(w), m.spots.size());
    supported(w);
    auto at = [](float deg, float r, float y, const char* what = nullptr) { float a = deg * 0.01745329f; return Stop{std::sin(a) * r, std::cos(a) * r, y, what}; };
    for (int side : {1, -1}) {
        const char* name = side > 0 ? "right" : "left";
        std::vector<Stop> up{{0, 8.8f, 0, nullptr}, {0, 5, 0.45f, "enters the front door"}, at(side * 20.0f, 2.6f, 0.45f), at(side * 60.0f, 2.6f, 0.45f), at(side * 90.0f, 3.0f, 0.45f), at(side * 102.0f, 4.4f, 0.45f)};
        for (int k = 0; k < 15; k++) up.push_back(at(side * (107.5f + 5 * k), 4.4f, 0.45f + 0.25f * (k + 1), k == 14 ? "climbs the stairs" : nullptr));
        up.push_back(at(180, 5.6f, 4.2f, "steps onto the gallery"));
        for (int k = 1; k <= 24; k++) up.push_back(at(180 + side * k * 15.0f, 5.6f, 4.2f, k == 24 ? "walks right round it" : nullptr));
        up.push_back(at(180, 4.4f, 4.2f));
        for (int k = 14; k >= 0; k--) up.push_back(at(side * (107.5f + 5 * k), 4.4f, 0.45f + 0.25f * (k + 1)));
        up.push_back(at(side * 98.0f, 4.5f, 0.45f, "comes back down"));
        route(w, name, {0, 0, 12}, up);
        route(w, name, {side * 3.0f, 0.45f, 0}, {{side * 8.0f, 0, 0.45f, "goes into the wing"}, {side * 14.4f, 0, 0.45f, nullptr}, {side * 17.5f, 0, 0, "and out of the end door"}, {side * 12.0f, 0, 0.45f, "and back in"}});
    }
    route(w, "fountain", {0, 0.45f, 4}, {{0.9f, 0.9f, 0.45f, "wades in the fountain"}}, true);
    check(attachedCount(w) > w.origPieces - 60, "walking alone does not damage it");

    check(w.full(0) && w.full(1) && w.full(2), "the fountain is full");
    int splashes = 0, panes = 0, iron = 0;
    auto count = [&] { panes = iron = 0; for (int i = 0; i < w.origPieces; i++) if (w.P[i].body == 0) { panes += w.P[i].mat == M_GLASS; iron += w.P[i].mat == M_STEEL && w.P[i].pos.y > 7; } };
    w.fireBall({0, 1.6f, 5}, norm(V3(0, 0.7f, 1.8f) - V3(0, 1.6f, 5)) * 52, 0.24f, 1);
    for (int i = 0; i < 200; i++) { w.step(1 / 60.0f); for (auto& e : w.events) splashes += e.type == EV_SPLASH; }
    check(!w.full(0) && splashes > 0, "it drains when its rim is broken");

    buildSite(w, m, CONSERVATORY, seed, 7);
    count();
    int p0 = panes, i0 = iron;
    w.fireBall({3, 2, 30}, norm(V3(1.5f, 9.5f, 6) - V3(3, 2, 30)) * 52, 0.24f, 1);
    for (int i = 0; i < 400; i++) w.step(1 / 60.0f);
    count();
    printf("  one ball through the dome: %d of %d panes, %d of %d pieces of its ironwork\n", p0 - panes, p0, i0 - iron, i0);
    check(iron > i0 * 0.85f, "the dome stands after one ball");
    w.fireBall({3, 2, 30}, norm(V3(1.5f, 6.5f, 7) - V3(3, 2, 30)) * 52, 0.24f, 2);
    for (int i = 0; i < 400; i++) w.step(1 / 60.0f);
    int p1 = panes, i1 = iron;
    count();
    printf("  then a shell: %d more panes, %d more pieces of ironwork\n", p1 - panes, i1 - iron);
    check(p1 - panes > 8, "a shell blows out the glass around it");
    check(iron > i0 * 0.5f, "and most of the dome still stands");
}
// Iron balls bounce off a bell until it has had enough; shot off its mounting it falls whole.
static void bellTest(int kind, uint32_t seed) {
    World w;
    Site m;
    buildSite(w, m, kind, seed, 7);
    check(w.bells.size() == 1, "has a bell");
    auto centre = [&] { V3 c; for (int id : w.bells[0].pieces) c += w.P[id].pos; return c / (float)w.bells[0].pieces.size(); };
    auto whole = [&] { int n = 0; for (int id : w.bells[0].pieces) n += w.P[id].body >= 0 && w.P[id].body == w.P[w.bells[0].pieces[0]].body; return n == (int)w.bells[0].pieces.size(); };
    auto hit = [&](int ammo) {
        V3 c = centre(), from = c + (kind == SHIP ? V3(-3, 0.3f, 0.1f) : V3(0.1f, -1, 6));
        if (w.P[w.bells[0].pieces[0]].body > 0) from = c + V3(0.1f, 4, 0.5f);  // it has fallen
        int rings = 0;
        w.fireBall(from, norm(c - from) * 52, 0.24f, ammo);
        for (int i = 0; i < 180; i++) { w.step(1 / 60.0f); for (auto& e : w.events) rings += e.type == EV_BELL; }
        return rings;
    };
    int chest = -1;
    for (auto& s : m.spots) if (s.name.find("BELL") != std::string::npos) chest = s.chest[0];
    bool rang = true, held = true;
    for (int i = 1; i < Bell::HITS; i++) { rang &= hit(1) > 0; held &= whole() && w.P[w.bells[0].pieces[0]].body == 0 && w.P[chest].body == 0; }
    check(rang, "the bell rings when hit");
    check(held, "it survives three balls and protects what is inside");
    hit(1);
    bool broken = true;
    for (int id : w.bells[0].pieces) broken &= w.P[id].body < 0;
    check(broken, "the fourth breaks it");
    for (int i = 0; i < 120; i++) w.step(1 / 60.0f);
    check(w.P[chest].body != 0, "and frees what was inside");

    buildSite(w, m, kind, seed, 7);
    hit(2);
    check(whole(), "one shell does not break it");
    hit(2);
    check(!whole(), "a second shell does");

    buildSite(w, m, kind, seed, 7);
    V3 c = centre();
    for (int i = 0; i < w.origPieces; i++) {  // take its mounting away
        const Piece& p = w.P[i];
        if (p.mat == M_WOOD && len(p.pos - c) < 2.6f) w.explode(p.pos, 0.3f, 1);
    }
    float low = c.y;
    bool together = true;
    for (int i = 0; i < 240; i++) { w.step(1 / 60.0f); together &= whole(); low = std::min(low, centre().y); }
    printf("  fell %.1f m\n", c.y - low);
    check(low < c.y - 0.4f, "without its mounting it falls");
    check(together, "in one piece");
}

// Fires one shot from the shoulder in all directions, standing on every kind of floor. The floor must hold.
static void floorTest(uint32_t seed) {
    static const std::vector<V3> spots[KINDS] = {
        {{1.8f, 1.2f, 3}, {-5, 1.2f, 2.8f}, {-9.5f, 1.2f, 3}, {5, 4.9f, 1.5f}, {-5, 4.9f, 2.5f}, {9.5f, 4.9f, 2.6f}, {-13, 4.9f, 0.4f}, {-3.5f, 8.6f, 0.2f}, {10.4f, 8.6f, 0}, {0, 4.9f, 7}},
        {{-6.8f, 0.9f, 1.4f}, {-6.8f, 4.5f, 1}, {-6.8f, 8.1f, 1}, {-6.8f, 11.7f, 1}, {-4.7f, 15.3f, 0.6f}, {-2.6f, 15.3f, 0}, {8, 1.2f, 0.2f}, {8, 4.9f, -1}},
        {{5, 1.4f, 1.2f}, {-7.2f, 1.4f, 1.2f}, {0, 4.2f, 1.3f}, {7.5f, 4.2f, 0}, {-3, 7, 0}, {3.5f, 7, 1.8f}, {-11, 7, 1}, {-10.5f, 9.8f, 0.5f}, {9.6f, 9.8f, 0}, {-14, 12.6f, 1}},
        {{0, 0.45f, 3.2f}, {3, 0.45f, -0.5f}, {-11, 0.45f, 0}, {12, 0.45f, 0}, {0, 4.2f, 5.7f}, {5.6f, 4.2f, 0}, {-4, 4.2f, 4}, {0, 4.2f, -5.8f}}};
    for (int kind = 0; kind < KINDS; kind++)
        for (int ammo = 1; ammo <= 2; ammo++) {
            Rng r(seed * 31 + ammo);
            int falls = 0, shots = 0;
            std::string where;
            for (const V3& at : spots[kind])
                for (int k = 0; k < 5; k++) {
                    World w;
                    Site m;
                    buildSite(w, m, kind, seed, 7);
                    Walker p;
                    p.pos = p.prev = at;
                    float yaw = 6.283f * (k + r.f()) / 5, pitch = k == 0 ? -1.3f : r.r(-1.0f, 0.25f);
                    V3 d(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
                    for (int i = 0; i < 10; i++) { w.walk(p, V3(), false, 1 / 60.0f); w.step(1 / 60.0f); }
                    float y0 = p.pos.y;
                    w.fireBall(p.pos + V3(0, 1.6f, 0) + d * 0.4f, d * 52, 0.24f, ammo);
                    for (int i = 0; i < 180; i++) { w.walk(p, V3(), false, 1 / 60.0f); w.step(1 / 60.0f); }
                    shots++;
                    if (p.pos.y < y0 - 0.6f) { falls++; char b[80]; snprintf(b, sizeof b, " (%.1f %.1f %.1f)", at.x, at.y, at.z); where += b; }
                }
            printf("  %s, %s: fell through after %d of %d single shots%s\n", kKind[kind].arg, ammo == 1 ? "ball" : "shell", falls, shots, where.c_str());
            check(falls == 0, "the floor holds after one shot");
        }
}

// The car always hides an orb, debris that goes over the edge sinks, and the banked sand can be walked on.
static void coastTest(uint32_t seed) {
    World w;
    Site m;
    buildSite(w, m, MANSION, seed, 7);
    bool car = false;
    int orbs = 0;
    for (auto& s : m.spots) { orbs += s.orb; car |= s.orb && s.name.find("CAR") != std::string::npos; }
    check(car && orbs == 7, "one of the seven orbs is in the car");
    for (int kind : {LIGHTHOUSE, SHIP}) {
        buildSite(w, m, kind, seed, 7);
        orbs = 0;
        for (auto& s : m.spots) orbs += s.orb;
        check(orbs == 7, "seven orbs hidden");
        int splashes = 0;
        V3 from = kind == SHIP ? V3(-24, 2, -4) : V3(8, 2, -8);
        int ball = w.fireBall(from, V3(0.1f, 0.4f, -1) * 40, 0.24f, 1);
        for (int i = 0; i < 300; i++) { w.step(1 / 60.0f); for (auto& e : w.events) splashes += e.type == EV_SPLASH; }
        check(splashes == 1 && !w.B[ball].alive, "a ball shot out to sea splashes once and sinks");
        float t;
        check(w.raycast({30, 3, 30}, norm(V3(0.2f, -1, 0)), 20, t) && std::fabs(3 - t / std::sqrt(1.04f) - w.land.height(30 + 0.2f * t / std::sqrt(1.04f), 30)) < 0.05f, "aiming finds the ground");
    }
    route(w, "sand bank", {-14, 0, -9}, {{-14, -4.6f, w.land.height(-14, -4.6f), "climbs it"}, {-14, -9, w.land.height(-14, -9), "comes back down"}});
}
static void bombardTest(uint32_t seed) {
    printf("mansion %u, bombardment\n", seed);
    World w;
    Site m;
    buildSite(w, m, MANSION, seed, 7);
    int n0 = attachedCount(w), orbs = 0;
    for (auto& s : m.spots) orbs += s.orb;
    printf("  pieces %d, hiding places %zu, orbs %d, floating at build %d\n", n0, m.spots.size(), orbs, w.unsupportedAtBuild);
    supported(w);
    check(orbs == 7, "seven orbs hidden");

    // A shot through a window-height wall should do local damage only.
    Timing t;
    shoot(w, {5.7f, 2, 32}, {5.7f, 3.5f, 5}, 1);
    run(w, 6, t);
    int n1 = attachedCount(w);
    printf("  one iron ball: lost %d, avg %.2f ms\n", n0 - n1, t.sum / t.n);
    check(n0 - n1 > 2 && n0 - n1 < 250, "one shot does local damage");

    shoot(w, {-11.5f, 2, 32}, {-11.5f, 2.5f, 9}, 2);
    run(w, 6, t);
    int n2 = attachedCount(w);
    printf("  one shell: lost %d\n", n1 - n2);

    // Sustained bombardment.
    Rng r(seed);
    int prev = n2;
    for (int k = 0; k < 30; k++) {
        float a = r.r(0, 6.283f);
        shoot(w, {std::sin(a) * 34, 2, std::cos(a) * 34}, {r.r(-14, 14), r.r(1.5f, 7), r.r(-5, 7)}, k % 5 == 4 ? 2 : 1);
        run(w, 1.2f, t);
        if (k % 10 == 9) { int c = attachedCount(w); printf("  after %d more shots: standing %d (%.0f%%), lost %d\n", k + 1, c, 100.0 * c / n0, prev - c); prev = c; }
    }
// Everything must come to rest. Big piles take a while: old fragments expire and what lay on them shifts.
    int secs = 0;
    do { run(w, 1, t); secs++; } while (w.stats.active > 0 && secs < 90);
    printf("  fully at rest after %d s\n", secs);
    int n3 = attachedCount(w);
    float maxV = 0;
    for (auto& b : w.B) if (b.alive && !b.asleep) maxV = std::max(maxV, len(b.v));
    printf("  end: standing %d (%.0f%%), active %d, bodies %d, fastest %.2f m/s\n", n3, 100.0 * n3 / n0, w.stats.active, w.stats.bodies, maxV);
    printf("  timing: avg %.2f ms, worst %.2f ms, structure worst %.2f ms, max active %d, max contacts %d\n", t.sum / t.n, t.worst, t.structWorst, t.maxActive, t.maxContacts);
    printf("  worst step split: pairs %.1f, narrow %.1f, solve %.1f ms\n", t.pr, t.na, t.so);
    check(finite(w), "no runaway bodies");
    check(w.stats.active == 0, "all rubble comes to rest within 90 s");
    check(n3 < n0 * 0.92f, "bombardment brings a lot down");
}

// Usage: physics_test [seed] [part]   (default: seed 1, every part)
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    uint32_t seed = argc > 1 ? (uint32_t)atoi(argv[1]) : 1;
    std::string part = argc > 2 ? argv[2] : "all";
    auto want = [&](const char* name) { bool on = part == "all" || part == name; if (on) printf("%s, seed %u\n", name, seed); return on; };
    if (want("walk")) walkTest(seed);
    if (want("stairs")) stairTest(seed);
    if (want("lighthouse")) { lighthouseTest(seed); bellTest(LIGHTHOUSE, seed); }
    if (want("ship")) { shipTest(seed); bellTest(SHIP, seed); }
    if (want("conservatory")) conservatoryTest(seed);
    if (want("floors")) floorTest(seed);
    if (want("coast")) coastTest(seed);
    if (want("bombard")) bombardTest(seed);
    if (fails) printf("%d FAILED\n", fails); else printf("all passed\n");
    return fails != 0;
}
