// Headless checks for the destruction physics: build, stability, damage, settling, timing.
#include <cstdio>
#include <cstdlib>
#include "../src/mansion.h"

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
        bool ok = i < 600 && p.pos.y > s.y - 0.12f && p.pos.y < s.y + 0.5f;  // may be standing on a door it knocked flat
        if (s.what || !ok) { std::string t = std::string(name) + ": " + (s.what ? s.what : "waypoint"); check(ok, t.c_str()); }
        if (!ok) { printf("    wanted %.2f %.2f %.2f, at %.2f %.2f %.2f\n", s.x, s.y, s.z, p.pos.x, p.pos.y, p.pos.z); return false; }
    }
    return true;
}
static void walkTest(uint32_t seed) {
    World w;
    Mansion m;
    buildMansion(w, m, seed, 7);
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
        Mansion m;
        buildMansion(w, m, seed, 7);
        int n0 = stairsLeft(w);
        w.fireBall(t.from, norm(t.to - t.from) * 52, 0.24f, 1);
        for (int i = 0; i < 1500; i++) w.step(1 / 60.0f);  // long enough for fragments to clear
        printf("  %s: %d of %d stair blocks lost\n", t.name, n0 - stairsLeft(w), n0);
        check(n0 - stairsLeft(w) <= 6, "one ball only chips the stairs");
        route(w, t.name, t.start, t.path, true);
    }
    World w;
    Mansion m;
    buildMansion(w, m, seed, 7);
    int n0 = stairsLeft(w);
    for (int k = 0; k < 2; k++) {
        w.fireBall({0, 2.6f, 1}, norm(V3(0, 2.2f, -2.5f) - V3(0, 2.6f, 1)) * 52, 0.24f, 2);
        for (int i = 0; i < 200; i++) w.step(1 / 60.0f);
    }
    printf("  two shells: %d stair blocks lost\n", n0 - stairsLeft(w));
    check(n0 - stairsLeft(w) > 25, "shells still destroy stairs");
}

// Usage: physics_test [seed]   (no argument: seeds 1-4 one after another)
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    uint32_t first = argc > 1 ? (uint32_t)atoi(argv[1]) : 1, last = argc > 1 ? first : 4;
    for (uint32_t seed = first; seed <= last; seed++) {
        printf("seed %u\n", seed);
        walkTest(seed);
        stairTest(seed);
        World w;
        Mansion m;
        buildMansion(w, m, seed, 7);
        int n0 = attachedCount(w), orbs = 0;
        for (auto& s : m.spots) orbs += s.orb;
        printf("  pieces %d, hiding places %zu, orbs %d, floating at build %d\n", n0, m.spots.size(), orbs, w.unsupportedAtBuild);
        if (w.unsupportedAtBuild)
            for (int i = 0, k = 0; i < w.origPieces && k < 6; i++)
                if (w.P[i].body == 0 && w.P[i].limit == 0) { auto& p = w.P[i]; printf("    floating mat %d at %.2f %.2f %.2f half %.2f %.2f %.2f\n", p.mat, p.pos.x, p.pos.y, p.pos.z, p.half.x, p.half.y, p.half.z); k++; }
        check(w.unsupportedAtBuild == 0, "every piece is supported");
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
        check(n3 < n0 * 0.85f, "bombardment brings a lot down");
    }
    if (fails) printf("%d FAILED\n", fails); else printf("all passed\n");
    return fails != 0;
}
