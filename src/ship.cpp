// The pirate ship, wrecked on a beach: holed near the bow, mainmast down, and shored up with timbers.
#include "builder.h"

// Layout (metres): the bow points along +x and the player starts off the starboard side (+z).
//   hull         x[-16,16], 9 across, planked in short straight lengths that follow the curve
//   stern cabins x[-16,-9], captain's cabin x[-16,-12.6] above       forecastle x[8,15]
// Decks (top surface): hold 1.4, gun deck 4.2, main deck 7.0, quarterdeck and forecastle 9.8, poop 12.6.
// Every deck is 2.8 above the last, reached by a flight of eight steps.

namespace {

struct ShipGen : Gen {
    static constexpr float D0 = 1.4f, D1 = 4.2f, D2 = 7.0f, D3 = 9.8f, D4 = 12.6f, STERN = -15.85f, BOW = 15.8f, T = 0.3f;
    static constexpr float BREAK = -9, CABIN = -12.6f, FORE = 8;  // bulkheads
    struct Port { float x0, x1, y0, y1; int side; bool glass; };  // side: +1, -1 or 0 for both
    V3 hull{0.27f, 0.16f, 0.09f}, ochre{0.62f, 0.42f, 0.16f}, deckCol{0.50f, 0.36f, 0.22f}, gold{0.78f, 0.58f, 0.20f}, iron{0.13f, 0.13f, 0.14f};
    V3 canvas{0.66f, 0.61f, 0.51f}, spar{0.38f, 0.25f, 0.13f}, cabin{0.46f, 0.18f, 0.14f};
    std::vector<Port> ports = {};

    // Distance from the centre line to the middle of the planking.
    static float beam(float x, float y) {
        float plan = x < 4 ? 4.6f - 0.8f * (4 - x) * (4 - x) / 400 : 4.6f * (1 - (x - 4) * (x - 4) / 144);
        float low = std::max(0.0f, (D1 - y) / 3.2f);
        return plan * (1 - 0.25f * std::pow(low, 1.2f));
    }
    // Clear half width between the planking over x0..x1.
    static float inner(float x0, float x1, float y) {
        auto at = [&](float x) { float s = (beam(x + 0.05f, y) - beam(x - 0.05f, y)) * 10; return beam(x, y) - T / 2 * std::sqrt(1 + s * s); };
        return std::max(0.05f, std::min(at(x0), at(x1)) - 0.03f);
    }
    static float inner(float x, float y) { return inner(x, x, y); }

    void planking() {
        for (int r = 0; r < 25; r++) {
            float y0 = 1 + r * 0.5f, y1 = y0 + 0.5f, ym = y0 + 0.25f;
            std::vector<std::pair<float, float>> runs;
            if (ym < 8) runs = {{STERN, BOW}};
            else if (ym < 10.5f) runs = {{STERN, BREAK + 0.1f}, {FORE - 0.1f, BOW}};
            else runs = {{STERN, CABIN + 0.1f}};
            V3 col = ym > 7.5f && ym < 8 ? gold * 0.9f : ym > 4.5f && ym < 6.5f ? ochre : ym > 8 ? cabin : ym < 3 ? hull * 0.8f : hull;
            for (int side : {-1, 1}) {
                auto seg = runs;
                for (const Port& p : ports) {
                    if (ym < p.y0 || ym > p.y1 || (p.side && p.side != side)) continue;
                    std::vector<std::pair<float, float>> n;
                    for (auto [a, b] : seg) {
                        if (p.x1 <= a || p.x0 >= b) { n.push_back({a, b}); continue; }
                        if (p.x0 > a + 0.02f) n.push_back({a, p.x0});
                        if (p.x1 < b - 0.02f) n.push_back({p.x1, b});
                    }
                    seg = n;
                }
                for (auto [a, b] : seg) {
                    auto c = cuts(a, b, 1.5f, r & 1 ? 0.75f : 0.0f);
                    for (size_t i = 0; i + 1 < c.size(); i++) plank(c[i], c[i + 1], y0, y1, side, T, M_WOOD, col);
                }
            }
        }
        for (const Port& p : ports)
            if (p.glass)
                for (int side : {-1, 1})
                    if (!p.side || p.side == side) plank(p.x0, p.x1, p.y0, p.y1, side, 0.06f, M_GLASS, V3(0.7f));
        // stem and keel
        for (float y = 0.8f; y < 9.7f; y += 0.9f) box({15.7f, y, -0.2f}, {16.2f, y + 0.9f, 0.2f}, M_WOOD, hull);
        for (float x = -15.6f; x < 15.5f; x += 2.07f) box({x, 0.8f, -0.2f}, {std::min(15.7f, x + 2.07f), 1.2f, 0.2f}, M_WOOD, hull * 0.8f);
    }
    int plank(float xa, float xb, float y0, float y1, int side, float t, Mat mat, const V3& col) {
        float ym = (y0 + y1) / 2, za = side * beam(xa, ym), zb = side * beam(xb, ym), dx = xb - xa, dz = zb - za;
        return rbox({(xa + xb) / 2, ym, (za + zb) / 2}, {std::sqrt(dx * dx + dz * dz) / 2, (y1 - y0) / 2, t / 2}, -std::atan2(dz, dx), mat, col);
    }

    // Planks across the ship from xa to xb, shaped to the hull, with rectangular hatches left out.
    void deck(float xa, float xb, float top, const std::vector<Rect>& hatches = {}) {
        for (float x = xa; x < xb - 0.05f;) {
            float n = std::min(xb, x + (x > 7.9f ? 0.5f : 1.0f));
            for (const Rect& h : hatches) for (float e : {h.x0, h.x1}) if (e > x + 0.02f && e < n - 0.02f) n = e;
            float half = inner(x, n, top - 0.1f);
            std::vector<std::pair<float, float>> seg{{-half, half}};
            for (const Rect& h : hatches)
                if (x < h.x1 - 0.02f && n > h.x0 + 0.02f) {
                    std::vector<std::pair<float, float>> k;
                    for (auto [a, b] : seg) {
                        if (h.z1 <= a || h.z0 >= b) { k.push_back({a, b}); continue; }
                        if (h.z0 > a + 0.05f) k.push_back({a, h.z0});
                        if (h.z1 < b - 0.05f) k.push_back({h.z1, b});
                    }
                    seg = k;
                }
            int odd = (int)std::floor(x + 100) & 1;
            for (auto [a, b] : seg) {
                auto c = cuts(a, b, 2.2f, odd ? 1.1f : 0.0f);
                for (size_t i = 0; i + 1 < c.size(); i++) box({x, top - 0.2f, c[i]}, {n, top, c[i + 1]}, M_FLOOR, deckCol);
            }
            x = n;
        }
    }
    // A wall across the ship, five rows high, that follows the sides.
    void bulkhead(float x, float y, float t, const V3& col, const std::vector<Open>& ops) {
        std::vector<Open> holes = ops;
        for (Open& o : holes) o.kind = HOLE;
        for (int r = 0; r < 5; r++) {
            float ya = y + r * 0.52f, h = inner(x, ya);
            wall(false, x, -h, h, ya, 1, t, M_WOOD, col, 0, col, holes, 0.52f);
        }
        wall(false, x, 0, 0, y, 0, t, M_WOOD, col, 0, col, ops);  // just the doors and panes
    }
    void posts(float y, float x, float z, float r) {
        for (int i = 0; i < 2; i++) box({x - r, y + i * 1.3f, z - r}, {x + r, y + (i + 1) * 1.3f, z + r}, M_WOOD, spar);
    }

    // Yards and sails are braced round so that they show from the side.
    void sail(float mx, float mr, float y, float len, float drop) {
        const float a = 0.85f;                          // turn from straight across the ship
        V3 along(std::sin(a), 0, std::cos(a)), ahead(std::cos(a), 0, -std::sin(a));
        V3 c = V3(mx, y, 0) + ahead * (mr * 1.35f + 0.1f);
        for (int i = 0; i < 3; i++) rbox(c + along * (len * (i - 1) / 3), {0.11f, 0.11f, len / 6}, a, M_WOOD, spar);
        const int nx = 5, ny = std::max(2, (int)std::lround(drop / 1.3f));
        int torn[nx];
        for (int& t : torn) t = ny - (rng.f() < 0.55f ? 1 + rng.i(2) : 0);  // rows left in each strip
        torn[rng.i(nx)] = ny;
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) {
                if (j >= std::max(1, torn[i])) continue;
                float wd = len * 0.94f / nx, h = drop / ny;
                rbox(c + along * (wd * (i - (nx - 1) / 2.0f)) + V3(0, -0.11f - h * (j + 0.5f), 0), {0.03f, h / 2, wd / 2}, a, M_SAIL, canvas);
            }
    }
    void mast(float x, float y0, float y1, float r) {
        int n = (int)std::lround((y1 - y0) / 1.4f);
        float h = (y1 - y0) / n;
        for (int i = 0; i < n; i++) {
            float q = r * (1 - 0.45f * i / n);
            box({x - q, y0 + i * h, -q}, {x + q, y0 + (i + 1) * h, q}, M_WOOD, spar);
        }
    }
    // The mainmast has snapped: a splintered stump on deck, the rest across the rail with its top in the sand.
    void brokenMast() {
        mast(0, D2, 11.2f, 0.32f);
        for (V3 p : {V3(-0.12f, 0.7f, -0.10f), V3(0.10f, 0.35f, -0.12f), V3(-0.08f, 0.45f, 0.11f), V3(0.12f, 0.9f, 0.08f)})
            box({p.x - 0.08f, 11.2f, p.z - 0.08f}, {p.x + 0.08f, 11.2f + p.y, p.z + 0.08f}, M_WOOD, spar * 1.3f);
        const V3 rail(1.5f, 7.86f, 4.42f), foot(4.0f, 0.22f, 13.0f), d = norm(foot - rail);
        const V3 top = rail - d * (3.8f / d.z);
        const Q lie = axisAngle({0, 1, 0}, std::atan2(d.x, d.z)) * axisAngle({1, 0, 0}, -std::asin(d.y));
        const int n = 9;
        const float seg = len(foot - top) / n;
        for (int i = 0; i < n; i++) {
            float r = 0.29f - 0.012f * i;
            w.addPiece(top + d * (seg * (i + 0.5f)), {r, r, seg / 2}, M_WOOD, jit(spar), lie);
        }
        // the crow's nest, burst open where it landed
        {
            const float x = 4.7f, y = w.land.height(4.7f, 14.5f), z = 14.5f, o = 1.0f;
            for (int i = 0; i < 3; i++) box({x - o + i * 0.667f, y, z - o}, {x - o + (i + 1) * 0.667f, y + 0.15f, z + o}, M_WOOD, oak);
            box({x - o, y + 0.15f, z + 0.9f}, {x + o, y + 0.85f, z + o}, M_WOOD, oak);
            box({x + 0.9f, y + 0.15f, z - 0.9f}, {x + o, y + 0.85f, z + 0.9f}, M_WOOD, oak);
            box({x - o, y + 0.15f, z}, {x - 0.9f, y + 0.55f, z + 0.9f}, M_WOOD, oak);
            chest({x + 0.35f, y + 0.15f, z + 0.35f}, "IN THE FALLEN CROW'S NEST", 0.33f, 0.66f);
        }
        // a yard with what is left of its sail, spread on the sand
        const float a = 1.45f;
        const V3 along(std::sin(a), 0, std::cos(a)), aside(-std::cos(a), 0, std::sin(a)), c(9.5f, 0, 12.2f);
        for (int i = 0; i < 3; i++) rbox(c + along * (2.3f * (i - 1)) + V3(0, 0.11f, 0), {0.11f, 0.11f, 1.15f}, a, M_WOOD, spar);
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 2 - (i == 1 || i == 4); j++)
                rbox(c + along * (1.3f * (i - 2)) + aside * (0.72f + 1.15f * j) + V3(0, 0.035f, 0), {0.56f, 0.03f, 0.64f}, a + rng.r(-0.03f, 0.03f), M_SAIL, canvas);
    }
    void barrel(float x, float y, float z) { rbox({x, y + 0.4f, z}, {0.27f, 0.4f, 0.27f}, rng.r(0, 1.5f), M_FURN, V3(0.40f, 0.26f, 0.13f)); }
    void cannon(float x, float side) {
        float z = side * (beam(x, 5.4f) - 0.95f);
        box({x - 0.3f, D1, z - 0.55f}, {x + 0.3f, D1 + 0.75f, z + 0.55f}, M_FURN, cabin);
        box({x - 0.17f, D1 + 0.75f, z - 0.9f + side * 0.45f}, {x + 0.17f, D1 + 1.1f, z + 0.9f + side * 0.45f}, M_FURN, iron);
    }

    void driftwood(float x, float z, float len) {
        rbox({x, w.land.height(x, z) + 0.07f, z}, {len, 0.08f, rng.r(0.09f, 0.16f)}, rng.r(0, 3.14f), M_WOOD, V3(0.42f, 0.36f, 0.29f));
    }
    void palm(float x, float z, float s) {
        V3 p(x, w.land.height(x, z) - 0.1f, z), lean(rng.r(-0.22f, 0.22f), 0, rng.r(-0.22f, 0.22f));
        for (int i = 0; i < 6; i++) {
            p += lean * (0.2f * i);
            float r = (0.19f - 0.012f * i) * s;
            box(p + V3(-r, 0, -r), p + V3(r, 0.95f * s, r), M_WOOD, V3(0.40f, 0.31f, 0.20f) * (i & 1 ? 0.85f : 1.0f));
            p.y += 0.95f * s;
        }
        float a0 = rng.r(0, 1);
        for (int i = 0; i < 8; i++) {  // each frond rises a little, then droops
            Q turn = axisAngle({0, 1, 0}, a0 + i * 0.7853982f);
            V3 c = p + V3(0, i & 1 ? 0.05f : 0, 0), leaf(0.17f, 0.30f, 0.09f);
            w.addPiece(c + toM3(turn) * V3(0.62f * s, 0.10f, 0), {0.60f * s, 0.035f, 0.17f * s}, M_LEAF, jit(leaf, 0.2f), turn * axisAngle({0, 0, 1}, 0.18f));
            w.addPiece(c + toM3(turn) * V3(1.66f * s, -0.10f * s, 0), {0.52f * s, 0.03f, 0.14f * s}, M_LEAF, jit(leaf, 0.2f), turn * axisAngle({0, 0, 1}, -0.52f));
        }
    }
    // Lies upside down on the sand with a chest under it.
    void rowboat(const V3& at, float yaw) {
        const Q turn = axisAngle({0, 1, 0}, yaw);
        const M3 R = toM3(turn);
        V3 white(0.72f, 0.70f, 0.64f), blue(0.13f, 0.27f, 0.42f);
        auto part = [&](V3 c, V3 h, const V3& col) { w.addPiece(at + R * c, h, M_WOOD, jit(col), turn); };
        for (float s : {-1.0f, 1.0f})
            for (int i = 0; i < 2; i++) {
                part({-0.7f + 1.4f * i, 0.16f, s * 0.62f}, {0.7f, 0.16f, 0.035f}, blue);
                part({-0.7f + 1.4f * i, 0.46f, s * 0.54f}, {0.68f, 0.14f, 0.035f}, white);
            }
        part({-1.43f, 0.30f, 0}, {0.03f, 0.30f, 0.56f}, blue);
        part({1.43f, 0.30f, 0}, {0.03f, 0.30f, 0.50f}, blue);
        part({1.62f, 0.32f, 0}, {0.16f, 0.26f, 0.32f}, white);
        part({1.87f, 0.33f, 0}, {0.09f, 0.22f, 0.14f}, white);
        for (int i = 0; i < 3; i++) part({0, 0.635f, 0.36f * (i - 1)}, {1.40f, 0.035f, 0.175f}, white * 0.9f);
        part({0, 0.70f, 0}, {1.55f, 0.03f, 0.05f}, blue);
        chest(at, "UNDER THE ROWING BOAT", 0.26f, 0.5f);
    }

    void build() {
        for (float x : {-6.0f, -3.0f, 0.0f, 3.0f, 6.0f}) ports.push_back({x - 0.45f, x + 0.45f, 5.0f, 6.0f, 0, false});
        ports.push_back({-13.2f, -12.0f, 8.0f, 9.0f, 0, true});
        ports.push_back({-15.0f, -13.8f, 11.0f, 12.0f, 0, true});
        ports.push_back({9.6f, 10.6f, 8.0f, 9.0f, 0, true});
        ports.push_back({-3.4f, -2.2f, 7.0f, 8.0f, 1, false});  // the way aboard
        ports.push_back({0.7f, 2.4f, 7.5f, 8.0f, 1, false});    // where the mast came down on the rail
        // The hole that sank her, ragged from row to row. It opens into the hold and can be walked through.
        const float torn[5][2] = {{8.1f, 9.8f}, {7.5f, 10.3f}, {7.9f, 10.7f}, {7.3f, 10.2f}, {8.3f, 9.7f}};
        for (int i = 0; i < 5; i++) ports.push_back({torn[i][0], torn[i][1], 1.5f + 0.5f * i, 2.0f + 0.5f * i, 1, false});
        planking();

        // ---- stern: planks across, with windows in the cabins
        {
            const std::vector<Open> panes{{-1.7f, -0.4f, 8.0f, 9.0f, WINDOW}, {0.4f, 1.7f, 8.0f, 9.0f, WINDOW}, {-1.7f, -0.4f, 11.0f, 12.0f, WINDOW}, {0.4f, 1.7f, 11.0f, 12.0f, WINDOW}};
            auto holes = panes;
            for (Open& o : holes) o.kind = HOLE;
            for (int r = 0; r < 25; r++) {
                float y = 1 + r * 0.5f, z = beam(-16, y + 0.25f) + T / 2;
                bool trim = r == 13 || r == 18 || r == 24;
                wall(false, -16, -z, z, y, 1, T, M_WOOD, trim ? gold : y > 8 ? cabin : hull, 0, cabin, holes);
            }
            wall(false, -16, 0, 0, 0, 0, T, M_WOOD, hull, 0, hull, panes);
        }

        // ---- decks, and the steps between them
        const Rect toHold{-6.5f, -3.6f, -0.75f, 0.75f}, toGuns{2.1f, 5.0f, -0.75f, 0.75f};
        deck(STERN, 15.5f, D0);
        deck(STERN, 15.5f, D1, {toHold});
        deck(STERN, 15.5f, D2, {toGuns});
        deck(STERN, BREAK + 0.1f, D3);
        deck(FORE - 0.1f, 15.5f, D3);
        deck(STERN, CABIN + 0.1f, D4);
        const float rise = 0.35f, run = 0.36f;
        flight(-6.5f, 1, -0.7f, 0.7f, D0, 8, rise, run);
        flight(5.0f, -1, -0.7f, 0.7f, D1, 8, rise, run);
        flight(-6.0f, -1, 1.5f, 2.7f, D2, 8, rise, run);
        flight(5.0f, 1, -2.7f, -1.5f, D2, 8, rise, run);
        flight(CABIN + 3.0f, -1, -2.7f, -1.5f, D3, 8, rise, run);

        // ---- bulkheads and the pillars that carry the masts
        const Open door{-0.6f, 0.6f, 0, 0, DOOR};
        auto doorAt = [&](float y) { Open o = door; o.y0 = y; o.y1 = y + 2.08f; return std::vector<Open>{o}; };
        bulkhead(BREAK, D2, 0.2f, cabin, doorAt(D2));
        bulkhead(CABIN, D3, 0.2f, cabin, doorAt(D3));
        bulkhead(FORE, D2, 0.2f, cabin, doorAt(D2));
        bulkhead(10, D1, 0.15f, spar, doorAt(D1));
        bulkhead(-13.4f, D0, 0.15f, spar, {});
        bulkhead(-10, D1, 0.15f, spar, doorAt(D1));
        for (float y : {D0, D1}) {
            for (float x : {-11.4f, 0.0f, 11.0f}) posts(y, x, 0, 0.25f);
            for (float x : {-8.0f, -2.0f, 6.0f}) for (float z : {-2.0f, 2.0f}) posts(y, x, z, 0.12f);
        }
        posts(D2, -11.4f, 0, 0.22f);
        posts(D2, 11.0f, 0, 0.22f);

        // ---- masts, sails, bowsprit and flag
        brokenMast();
        mast(11, D3, 20.5f, 0.27f);
        sail(11, 0.22f, 17.0f, 7.5f, 5.0f);
        mast(-11.4f, D3, 20.5f, 0.25f);
        sail(-11.4f, 0.2f, 18.7f, 6, 3.8f);  // clear of heads on the poop deck
        {
            const float a = 0.42f;
            V3 d(std::cos(a), std::sin(a), 0), p(14.6f, D3 + 0.12f, 0);
            for (int i = 0; i < 4; i++) w.addPiece(p + d * (2.0f * (i + 0.5f)), {1.0f, 0.17f - 0.025f * i, 0.17f - 0.025f * i}, M_WOOD, jit(spar), axisAngle({0, 0, 1}, a));
        }
        for (int i = 0; i < 3; i++) box({-11.24f + i * 0.7f, 19.4f, -0.03f}, {-11.24f + (i + 1) * 0.7f, 20.4f, 0.03f}, M_SAIL, V3(0.05f));
        for (float z : {-0.05f, 0.03f}) {  // skull and bones
            box({-10.4f, 19.9f, z}, {-10.04f, 20.2f, z + 0.02f}, M_SAIL, canvas);
            box({-10.55f, 19.65f, z}, {-9.9f, 19.75f, z + 0.02f}, M_SAIL, canvas);
        }
        // figurehead
        box({16.2f, 7.0f, -0.18f}, {16.55f, 8.3f, 0.18f}, M_FURN, gold);
        box({16.25f, 8.3f, -0.15f}, {16.55f, 8.65f, 0.15f}, M_FURN, gold);

        // ---- the ship's bell, in a frame on the main deck
        for (float z : {1.45f, 3.15f})
            for (int i = 0; i < 2; i++) box({6.2f, D2 + i * 1.05f, z - 0.1f}, {6.4f, D2 + (i + 1) * 1.05f, z + 0.1f}, M_WOOD, spar);
        box({6.15f, D2 + 2.1f, 1.3f}, {6.45f, D2 + 2.35f, 3.3f}, M_WOOD, spar);
        bell({6.3f, D2 + 2.1f, 2.3f}, "INSIDE THE SHIP'S BELL");

        // ---- hiding places and cargo
        chest({-14.7f, D0, 0.9f}, "BEHIND A FALSE BULKHEAD IN THE HOLD");
        chest({12.6f, D0, 0}, "IN THE BOW OF THE HOLD");
        chest({12.8f, D1, 0}, "IN THE SAIL LOCKER");
        chest({-14.6f, D1, -1.8f}, "IN THE POWDER ROOM");
        chest({13.2f, D2, 0}, "IN THE FORECASTLE");
        chest({-14.8f, D2, 2.4f}, "IN THE OFFICERS' CABIN");
        chest({-15.0f, D3, -2.2f}, "IN THE CAPTAIN'S CABIN");
        chest({-14.8f, D4, 0}, "ON THE POOP DECK");
        for (float x : {-6.0f, -3.0f, 3.0f, 6.0f}) for (float s : {-1.0f, 1.0f}) cannon(x, s);
        for (int i = 0; i < 5; i++) { barrel(-11.0f + 0.7f * i, D0, -2.2f); barrel(1.5f + 0.7f * i, D0, 2.3f); }
        for (float x : {3.0f, 4.4f, 7.5f, 9.0f}) crate(x, D0, rng.r(-2.0f, -1.2f), rng.r(0.3f, 0.45f));
        barrel(-14.9f, D1, 1.6f); barrel(-14.2f, D1, 1.9f); barrel(8.6f, D1, -1.8f);
        crate(-1.5f, D2, -2.8f, 0.4f); crate(-0.5f, D2, -2.9f, 0.35f); barrel(3.8f, D2, 3.2f);
        bed(-13.8f, D2, -2.0f, {0.18f, 0.22f, 0.34f});
        table(-12.2f, D2, 2.4f, 0.8f, 0.5f);
        table(-14.4f, D3, 1.2f, 0.5f, 0.9f);
        chair(-13.6f, D3, 1.2f, 0);
        for (float z : {-2.2f, 2.2f}) box({-15.6f, D4, z - 0.12f}, {-15.36f, D4 + 1.5f, z + 0.12f}, M_FURN, gold);

        // ---- the beach: the hull sits in banked-up sand (see terrain.h) with timbers against it and stairs up to the main deck
        for (float x : {-12.0f, -6.0f, 0.5f, 6.0f, 9.5f})
            for (float s : {-1.0f, 1.0f}) {
                if (s > 0 && (x < 0 || x == 0.5f)) continue;  // the stairs are here, and the fallen mast
                if (s > 0 && x == 9.5f) x = 12;               // clear of the hole
                float z0 = beam(x, 4) + 2.6f, z1 = beam(x, 4) + T / 2 + 0.08f, dy = 4.0f, dz = z0 - z1, L = std::sqrt(dy * dy + dz * dz);
                w.addPiece({x, dy / 2, s * (z0 + z1) / 2}, {0.12f, L / 2, 0.12f}, M_WOOD, jit(spar), axisAngle({1, 0, 0}, -s * std::atan2(dz, dy)));
            }
        const float z0 = 4.95f, z1 = 6.25f, x1 = -3.6f;
        const int n = 19;
        flight(x1 - n * 0.4f, 1, z0, z1, 0, n, D2 / (n + 1), 0.4f);
        for (int k = 3; k < n; k += 4)
            for (float z : {z0 + 0.12f, z1 - 0.12f}) {
                float x = x1 - (n - k - 0.5f) * 0.4f, h = D2 / (n + 1) * (k + 1) - 0.6f;
                if (h < 0.3f) continue;
                int parts = std::max(1, (int)std::lround(h / 1.5f));
                for (int i = 0; i < parts; i++) box({x - 0.1f, h * i / parts, z - 0.1f}, {x + 0.1f, h * (i + 1) / parts, z + 0.1f}, M_WOOD, oak);
            }
        for (int i = 0; i < 4; i++) {  // landing by the gap in the rail
            float x = x1 + (i & 1 ? 1.5f : 0.1f), z = i & 2 ? z1 - 0.1f : z0 + 0.1f;
            for (int k = 0; k < 4; k++) box({x - 0.1f, k * 1.7f, z - 0.1f}, {x + 0.1f, (k + 1) * 1.7f, z + 0.1f}, M_WOOD, oak);
        }
        for (int i = 0; i < 4; i++) box({x1 + 0.4f * i, D2 - 0.2f, 4.45f}, {x1 + 0.4f * (i + 1), D2, z1}, M_FLOOR, deckCol);

        for (int i = 0; i < 6; i++) { barrel(-14 + 0.8f * (i % 3) + rng.r(0, 0.2f), 0, 8.0f + 0.8f * (i / 3)); crate(11 + 1.1f * (i % 3), 0, 8.5f + 1.1f * (i / 3), rng.r(0.35f, 0.5f)); }
        for (int i = 0; i < 4; i++) box({4.5f, i * 0.25f, 9 + 0.3f * (i & 1)}, {9.5f, (i + 1) * 0.25f, 10 - 0.3f * (i & 1)}, M_WOOD, oak);  // timber
        for (int i = 0; i < 11; i++) {  // planks burst out of the hole
            float x = rng.r(6.6f, 11.4f), z = rng.r(4.6f, 7.6f);
            if (std::fabs(x - 9) < 0.8f) z += 1.2f;
            rbox({x, w.land.height(x, z) + 0.06f, z}, {rng.r(0.3f, 0.7f), 0.07f, rng.r(0.1f, 0.22f)}, rng.r(0, 3.14f), M_WOOD, hull);
        }
        rock({7.0f, w.land.height(7, 5.4f) + 0.25f, 5.4f}, 0.75f);
        rock({11.0f, w.land.height(11, 4.4f) + 0.2f, 4.4f}, 0.6f);
        rowboat({14.8f, 0, 15.5f}, 0.5f);
        for (const V3& t : {V3(-23, 0, 13), V3(21, 0, 5), V3(25, 0, 14), V3(-15, 0, 27), V3(9, 0, 29), V3(-30, 0, 24), V3(17, 0, 33), V3(-3, 0, 36)})
            palm(t.x + rng.r(-1, 1), t.z + rng.r(-1, 1), rng.r(0.9f, 1.2f));
        for (int i = 0; i < 16; i++) {  // timbers washed up along the tide line
            float x = rng.r(-34, 38), z = -30;
            while (w.land.shore(x, z) < 1) z += 0.5f;
            z += rng.r(0, 5);
            if (z > -9 && x > -20 && x < 19) z = -9.5f;
            driftwood(x, z, rng.r(0.6f, 1.6f));
        }
        for (int i = 0; i < 7; i++) driftwood(rng.r(4, 24), rng.r(17, 24), rng.r(0.5f, 1.2f));
        for (int i = 0; i < 9; i++) {  // rocks in the shallows
            float x = rng.r(-45, 45), z = -40, s = rng.r(0.8f, 2.0f), out = rng.r(-9, -3);
            while (w.land.shore(x, z) < out) z += 0.5f;
            rock({x, w.land.height(x, z) + s * 0.4f, z}, s);
        }
    }
};

}  // namespace

void planShip(World& w, Site& m, Rng& rng) { ShipGen{{w, m, rng}}.build(); }
