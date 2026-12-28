// The glass conservatory and its formal garden.
#include "builder.h"

// Layout (metres, +z is the front):
//   rotunda   round, 14 across, centred on the origin: a low stone wall, 16 iron posts and glass, with a gallery
//             at 4.2 and the dome springing from 7.15 up to a cupola at 14
//   wings     vaulted glass houses along x, from the rotunda out to |x| = 15.2, 5.2 wide
//   garden    lawn, gravel walks and flower beds; the ground itself is drawn by garden() in shaders.h
// Doors at sector 0 (front) and in the end of each wing; sectors 4 and 12 open into the wings.

namespace {

struct ConservatoryGen : Gen {
    static constexpr int N = 16;
    static constexpr float PI = 3.14159265f, F = 0.45f, G = 4.2f, EAVES = 7.15f, R = 6.9f;  // floor, gallery, foot of the dome, its radius
    static constexpr float WZ = 2.6f, END = 15.2f, SPRING = 3.9f;                          // wings: half width, end, foot of the vault
    const float step = 2 * PI / N, vertex = 1 / std::cos(PI / N);
    V3 white{0.88f, 0.88f, 0.84f}, cream{0.82f, 0.77f, 0.67f}, sage{0.36f, 0.45f, 0.42f}, copper{0.30f, 0.52f, 0.45f}, soil{0.20f, 0.14f, 0.10f};
    V3 green{0.17f, 0.31f, 0.11f}, gold{0.75f, 0.58f, 0.22f}, clay{0.62f, 0.34f, 0.22f}, pane{0.92f, 0.92f, 0.92f};
    const V3 petals[6] = {{0.86f, 0.30f, 0.42f}, {0.92f, 0.88f, 0.82f}, {0.90f, 0.62f, 0.18f}, {0.62f, 0.34f, 0.72f}, {0.84f, 0.18f, 0.16f}, {0.95f, 0.80f, 0.35f}};

    static V3 polar(float a, float r, float y) { return {std::sin(a) * r, y, std::cos(a) * r}; }

    // A bar from p to q.
    int bar(const V3& p, const V3& q, float hx, float hy, Mat mat, const V3& col) {
        V3 d = norm(q - p);
        Q rot = axisAngle({0, 1, 0}, std::atan2(d.x, d.z)) * axisAngle({1, 0, 0}, -std::asin(clampf(d.y, -1, 1)));
        return w.addPiece((p + q) * 0.5f, {hx, hy, len(q - p) / 2}, mat, jit(col), rot);
    }
    // Paving of a ring in n blocks (n even). They are as wide as the outer edge needs and overlap further in,
    // so every other one is a hair higher.
    std::vector<int> paving(float ri, float t, float y, float h, int n, Mat mat, const V3& c0, const V3& c1, bool hold) {
        std::vector<int> ids;
        for (int i = 0; i < n; i++) {
            float hh = h / 2 + (i & 1) * 0.004f;
            ids.push_back(rbox(polar(i * 2 * PI / n, ri + t / 2, y + hh), {(ri + t) * std::tan(PI / n), hh, t / 2}, i * 2 * PI / n, mat, i & 1 ? c1 : c0));
            if (hold) w.P[ids.back()].hold = FLOOR_HOLD;
        }
        return ids;
    }
    // Two squares, one turned by an eighth: close to round.
    void disc(const V3& c, float r, float h, Mat mat, const V3& col, std::vector<int>& ids) {
        for (int i = 0; i < 2; i++) ids.push_back(rbox(c + V3(0, h / 2 + i * 0.003f, 0), {r, h / 2 + i * 0.003f, r}, i * PI / 4, mat, col));
    }
    void bush(const V3& p, float s, int flowers) {
        V3 c = green * rng.r(0.8f, 1.3f);
        rbox(p + V3(0, s * 0.35f, 0), {s * 0.38f, s * 0.35f, s * 0.38f}, rng.r(0, 1.5f), M_LEAF, c * 0.9f);
        for (int i = 0; i < 2; i++)
            w.addPiece(p + V3(0, s * 0.62f, 0), {s * 0.40f, s * 0.36f, s * 0.40f}, M_LEAF, jit(c * (1 + 0.15f * i)), axisAngle({0, 1, 0}, rng.r(0, 1.5f)) * axisAngle({1, 0, 0}, 0.6f + 0.5f * i) * axisAngle({0, 0, 1}, 0.5f * i));
        V3 col = petals[rng.i(6)];
        for (int i = 0; i < flowers; i++) {
            float a = rng.r(0, 2 * PI);
            rbox(p + polar(a, s * rng.r(0.32f, 0.5f), s * rng.r(0.75f, 1.0f)), V3(0.075f), rng.r(0, 1.5f), M_LEAF, col);
        }
    }

    // ---------------------------------------------------------------- rotunda

    // A flat part of the dome between two heights, facing outwards at angle a. dx shifts it sideways.
    void slope(float a, float r0, float y0, float r1, float y1, float dx, float hw, float th, Mat mat, const V3& col) {
        float dr = r1 - r0, dy = y1 - y0;
        w.addPiece(polar(a, (r0 + r1) / 2, (y0 + y1) / 2) + V3(std::cos(a), 0, -std::sin(a)) * dx, {hw, std::sqrt(dr * dr + dy * dy) / 2, th}, mat, jit(col),
                   axisAngle({0, 1, 0}, a) * axisAngle({1, 0, 0}, std::atan2(dr, dy)));
    }

    void rotunda() {
        // ---- floor, in rings of two colours, and steps at the front
        for (int i = 0; i < 2; i++) w.P[rbox({0, F / 2 - 0.01f, 0}, {0.75f, F / 2 - 0.01f + i * 0.003f, 0.75f}, i * PI / 4, M_STONE, cream)].hold = FLOOR_HOLD;
        const struct { float r, t; int n; } bands[] = {{0.7f, 1.1f, 16}, {1.8f, 1.1f, 24}, {2.9f, 1.1f, 32}, {4.0f, 1.1f, 32}, {5.1f, 1.1f, 48}, {6.2f, 1.15f, 48}};
        for (int b = 0; b < 6; b++) paving(bands[b].r, bands[b].t, 0, F, bands[b].n, M_STONE, b == 5 ? cream : b & 1 ? sage : cream, b == 5 ? cream : b & 1 ? cream : sage, true);
        for (int s = 0; s < 2; s++) box({-1.5f, 0, 7.3f + s * 0.4f}, {1.5f, 0.3f - s * 0.15f, 7.7f + s * 0.4f}, M_STONE, cream);

        // ---- the wall: stone, then posts, bars and glass
        auto gap = [&](int s) { return std::pair<float, float>{(s - 0.43f) * step, (s + 0.43f) * step}; };
        auto open = [](int s) { return s == 0 || s == 4 || s == 12; };
        for (int k = 0; k < 2; k++) ring({0, F + k * 0.45f, 0}, 6.72f, 0.42f, 0.45f, 32, k, M_COLUMN, cream, {gap(0), gap(4), gap(12)});
        const float rows[5] = {1.35f, 2.7f, G - 0.15f, 5.55f, 6.9f}, rp = 6.95f, wide = rp * std::tan(step / 2);
        for (int s = 0; s < N; s++) {
            const float a = s * step, av = (s + 0.5f) * step;
            if (open(s))  // jambs beside the doorways
                for (float e : {-0.445f, 0.445f}) rbox(polar(a + e * step, rp / std::cos(e * step), 0.9f), {0.08f, 0.45f, 0.1f}, a, M_STEEL, white);
            for (int k = 0; k < 4; k++) {
                float y0 = k == 2 ? G : rows[k], y1 = rows[k + 1];
                rbox(polar(av, rp * vertex, (y0 + y1) / 2), {0.08f, (y1 - y0) / 2, 0.08f}, av, M_STEEL, white);
                if (k == 0 && open(s)) continue;
                for (float side : {-0.5f, 0.5f})
                    rbox(polar(a, rp, (y0 + y1) / 2) + V3(std::cos(a), 0, -std::sin(a)) * (side * (wide - 0.07f)), {(wide - 0.07f) / 2 - 0.004f, (y1 - y0) / 2 - 0.02f, 0.025f}, a, M_GLASS, pane);
            }
        }
        for (float y : {2.7f, 5.55f}) ring({0, y - 0.03f, 0}, rp - 0.05f, 0.1f, 0.06f, N, false, M_STEEL, white);
        paving(6.76f, 0.30f, G - 0.15f, 0.15f, N, M_STEEL, white, white, false);
        paving(6.60f, 0.62f, 6.9f, EAVES - 6.9f, N, M_STEEL, white, white, false);
        for (float x : {-0.555f, 0.555f}) w.P[box({x - 0.555f, F, 6.90f}, {x + 0.555f, F + 2.2f, 6.98f}, M_FURN, sage)].door = true;

        // ---- gallery on slender columns, with a rail that opens where the stairs arrive
        paving(5.0f, 0.9f, G - 0.15f, 0.15f, 32, M_STEEL, white * 0.92f, white * 0.92f, true);
        paving(5.9f, 0.86f, G - 0.15f, 0.15f, 32, M_STEEL, white * 0.85f, white * 0.85f, true);
        for (int i = 0; i < 8; i++) {
            float a = (i + 0.5f) * PI / 4;
            for (int k = 0; k < 3; k++) rbox(polar(a, 5.2f, F + 0.6f + k * 1.2f), {0.07f, 0.6f, 0.07f}, a, M_STEEL, white);
            rbox(polar(a, 5.2f, G - 0.15f), {0.17f, 0.075f, 0.17f}, a, M_STEEL, white);
        }
        for (int i = 0; i < 32; i++) {
            float a = i * PI / 16;
            if (i < 15 || i > 16) rbox(polar(a + PI / 32, 5.08f, G + 0.45f), {0.03f, 0.45f, 0.03f}, a + PI / 32, M_STEEL, white);
            if (i < 15 || i > 17) {
                arc({0, G + 0.9f, 0}, a - PI / 32, a + PI / 32, 5.03f, 0.1f, 0.07f, M_STEEL, sage);
                arc({0, G + 0.42f, 0}, a - PI / 32, a + PI / 32, 5.06f, 0.04f, 0.04f, M_STEEL, white);
            }
        }
        for (float d : {-75.0f, -45.0f, -22.0f, 22.0f, 45.0f, 75.0f, 110.0f, -110.0f}) {
            float a = d * PI / 180;
            rbox(polar(a, 6.42f, G + 0.2f), {0.24f, 0.2f, 0.24f}, a, M_COLUMN, clay);
            bush(polar(a, 6.42f, G + 0.4f), 0.75f, 3);
        }
        chest(polar(0.58f, 6.35f, G), "BEHIND THE FERNS ON THE GALLERY", 0.3f, 0.6f);

        // ---- a pair of stairs curving up to the back of the gallery
        const int treads = 15;
        const float run = PI / 36, rise = (G - F) / treads, first = 105 * PI / 180;
        for (int side : {-1, 1})
            for (int k = 0; k < treads; k++) {
                float a = side * (first + (k + 0.5f) * run), top = F + rise * (k + 1), under = std::max(F, top - 0.32f);
                for (int i = 0; i < 2; i++) arc({0, under, 0}, a - run / 2, a + run / 2, 3.7f + i * 0.64f, 0.64f, top - under, M_STAIR, white);
                if (k % 3 == 1)
                    for (float y = F; y < under - 0.05f;) {
                        float h = under - y > 1.9f ? 1.3f : under - y;
                        rbox(polar(a, 4.34f, y + h / 2), {0.05f, h / 2, 0.05f}, a, M_STEEL, white);
                        y += h;
                    }
                rbox(polar(a, 3.76f, top + 0.43f), {0.02f, 0.43f, 0.02f}, a, M_FURN, white);
                if (k) bar(polar(a - side * run, 3.76f, top - rise + 0.88f), polar(a, 3.76f, top + 0.88f), 0.035f, 0.03f, M_FURN, sage);
            }
        chest(polar(-150 * PI / 180, 4.3f, F), "UNDER THE CURVING STAIRS", 0.32f);

        // ---- the dome: ribs, rings and glass, with a cupola on top
        const int bands_ = 7;
        auto rad = [&](int j) { return R * std::cos(j * 11 * PI / 180); };
        auto alt = [&](int j) { return EAVES + R * std::sin(j * 11 * PI / 180); };
        for (int j = 0; j < bands_; j++) {
            float r0 = rad(j), r1 = rad(j + 1), y0 = alt(j), y1 = alt(j + 1), half = (r0 + r1) / 2 * std::tan(step / 2);
            for (int s = 0; s < N; s++) {
                float a = s * step;
                slope((s + 0.5f) * step, r0 * vertex, y0, r1 * vertex, y1, 0, 0.065f, 0.09f, M_STEEL, white);
                if (j < 6) {
                    for (float side : {-0.5f, 0.5f}) slope(a, r0, y0, r1, y1, side * (half - 0.05f), (half - 0.05f) / 2 - 0.004f, 0.025f, M_GLASS, pane);
                    if (j < 5) slope(a, r0, y0, r1, y1, 0, 0.025f, 0.05f, M_STEEL, white);
                } else slope(a, r0, y0, r1, y1, 0, half - 0.05f, 0.025f, M_GLASS, pane);
            }
            if (j) ring({0, y0 - 0.05f, 0}, r0 - 0.07f, 0.14f, 0.1f, N, false, M_STEEL, white);
        }
        const float C = alt(bands_);
        paving(0.45f, 1.22f, C, 0.15f, N, M_STEEL, white, white, false);
        box({-0.46f, C, -0.46f}, {0.46f, C + 0.145f, 0.46f}, M_STEEL, white);
        for (int i = 0; i < 8; i++) {
            float a = i * PI / 4, av = a + PI / 8;
            rbox(polar(av, 1.35f, C + 0.8f), {0.06f, 0.65f, 0.06f}, av, M_STEEL, white);
            rbox(polar(a, 1.247f, C + 0.8f), {0.45f, 0.63f, 0.025f}, a, M_GLASS, pane);
        }
        float y = C + 1.45f;
        std::vector<int> roof;
        for (float r : {1.42f, 1.18f, 0.82f, 0.42f}) { disc({0, y, 0}, r, 0.24f, M_STEEL, copper, roof); y += 0.24f; }
        box({-0.05f, y, -0.05f}, {0.05f, y + 0.9f, 0.05f}, M_FURN, gold);
        rbox({0, y + 1.02f, 0}, V3(0.14f), PI / 4, M_FURN, gold);
        chest({0, C + 0.15f, 0}, "IN THE CROWN OF THE DOME");

        // ---- a flower basket on a long chain
        const float hang = 8.9f;
        for (int k = 0; k < 4; k++) { float h = (C - hang) / 4; box({-0.03f, hang + k * h, -0.03f}, {0.03f, hang + (k + 1) * h, 0.03f}, M_STEEL, gold); }
        chest({0, hang - 0.6f, 0}, "IN THE HANGING FLOWER BASKET", 0.3f, 0.6f);
        for (int i = 0; i < 4; i++) {
            float a = i * PI / 2;
            rbox(polar(a, 0.33f, hang + 0.14f), {0.33f, 0.14f, 0.3f}, a, M_LEAF, green * 1.2f);
            rbox(polar(a, 0.47f, hang - 0.2f), {0.4f, 0.3f, 0.12f}, a, M_LEAF, green * rng.r(0.9f, 1.3f));
            for (int k = 0; k < 4; k++) rbox(polar(a + rng.r(-0.5f, 0.5f), 0.6f, hang + rng.r(-0.4f, 0.2f)), V3(0.08f), a, M_LEAF, petals[(i + k) % 2 * 3]);
        }

        fountain();
        for (int side : {-1, 1}) bigPalm(polar(side * PI / 4, 3.75f, F), side * PI / 4, side < 0 ? "UNDER THE LEFT PALM" : "UNDER THE RIGHT PALM");

        // ---- planted beds under the gallery
        for (int s = 0; s < N; s++) {
            if (open(s)) continue;
            float a0 = (s - 0.5f) * step, a1 = a0 + step;
            arc({0, F, 0}, a0, a1, 5.75f, 0.14f, 0.35f, M_COLUMN, cream);
            arc({0, F, 0}, a0, a1, 5.89f, 0.8f, 0.27f, M_STONE, soil);
            for (int i = 0; i < 3; i++) bush(polar(a0 + (i + 0.5f) * step / 3, rng.r(6.15f, 6.35f), F + 0.27f), rng.r(0.5f, 1.0f), rng.i(4));
        }
        // lamps at the foot of the stairs
        for (int side : {-1, 1}) lamp(polar(side * 99 * PI / 180, 3.75f, F), 2.0f);
    }

    void lamp(const V3& p, float h) {
        box(p + V3(-0.12f, 0, -0.12f), p + V3(0.12f, 0.2f, 0.12f), M_STEEL, sage);
        box(p + V3(-0.04f, 0.2f, -0.04f), p + V3(0.04f, h, 0.04f), M_STEEL, sage);
        m.lamps.push_back(box(p + V3(-0.14f, h, -0.14f), p + V3(0.14f, h + 0.3f, 0.14f), M_FURN, {1, 0.93f, 0.75f}));
    }

    void fountain() {
        Basin low, mid, top;
        low.rim = ring({0, F, 0}, 1.62f, 0.3f, 0.45f, 12, false, M_COLUMN, cream);
        const int strips = 6;
        for (int i = 0; i < strips; i++) {
            float z0 = -1.68f + 3.36f * i / strips, z1 = z0 + 3.36f / strips, zm = (z0 + z1) / 2, hx = std::sqrt(1.78f * 1.78f - zm * zm);
            low.water.push_back(box({-hx, F, z0}, {hx, F + 0.33f, z1}, M_WATER, V3(0.5f)));
        }
        for (int k = 0; k < 3; k++) ring({0, F + k * 0.45f, 0}, 0.37f, 0.18f, 0.45f, 8, k & 1, M_COLUMN, cream * 0.95f);
        chest({0, F, 0}, "INSIDE THE FOUNTAIN", 0.26f, 0.55f);
        const float b1 = F + 1.35f, b2 = b1 + 0.95f;
        disc({0, b1, 0}, 0.74f, 0.14f, M_COLUMN, cream, mid.rim);
        for (int id : ring({0, b1 + 0.08f, 0}, 0.86f, 0.13f, 0.2f, 12, false, M_COLUMN, cream)) mid.rim.push_back(id);
        disc({0, b1 + 0.146f, 0}, 0.67f, 0.07f, M_WATER, V3(0.5f), mid.water);
        rbox({0, (b1 + 0.146f + b2) / 2, 0}, {0.15f, (b2 - b1 - 0.146f) / 2, 0.15f}, 0, M_COLUMN, cream);
        disc({0, b2, 0}, 0.36f, 0.12f, M_COLUMN, cream, top.rim);
        for (int id : ring({0, b2 + 0.07f, 0}, 0.42f, 0.09f, 0.16f, 8, false, M_COLUMN, cream)) top.rim.push_back(id);
        disc({0, b2 + 0.126f, 0}, 0.32f, 0.06f, M_WATER, V3(0.5f), top.water);
        w.basins = {low, mid, top};
        m.jets = {{{0, b2 + 0.2f, 0}, 0.03f, 5.0f, 2}, {{0, b2 + 0.2f, 0}, 0.54f, 0.3f, 2}, {{0, b1 + 0.26f, 0}, 1.02f, 0.3f, 1}};
    }

    void bigPalm(const V3& p, float a, const char* name) {
        const float h = 0.75f, o = 0.62f;
        const Q turn = axisAngle({0, 1, 0}, a);
        for (int i = 0; i < 4; i++) {
            float b = a + i * PI / 2;
            rbox(p + toM3(turn) * polar(i * PI / 2, o - 0.06f, h / 2), {i & 1 ? o - 0.12f : o, h / 2, 0.06f}, b, M_COLUMN, clay);
        }
        chest(p, name, 0.3f, 0.56f);
        rbox(p + V3(0, h - 0.09f, 0), {o - 0.12f, 0.08f, o - 0.12f}, a, M_STONE, soil);
        palm(p + V3(0, h - 0.01f, 0), 1.0f, 0.10f);
        for (int i = 0; i < 4; i++) bush(p + toM3(turn) * polar((i + 0.5f) * PI / 2, 0.5f, h), 0.4f, 1);
    }

    // ---------------------------------------------------------------- wings

    int bx(float s, float x0, float x1, float y0, float y1, float z0, float z1, Mat mat, const V3& col) {
        return box({s > 0 ? x0 : -x1, y0, z0}, {s > 0 ? x1 : -x0, y1, z1}, mat, col);
    }

    void wing(float s) {
        // ---- floor, low wall and end steps
        for (int j = 0; j < 6; j++) {
            float z0 = j - 3.0f, far = std::max(std::fabs(z0), std::fabs(z0 + 1)), x = std::sqrt(7.3f * 7.3f - far * far);
            for (int i = 0; x < 15.6f; i++) {
                float x1 = std::min(15.6f, 8.4f + i * 1.2f);
                w.P[bx(s, x, x1, 0, F - 0.01f, z0, z0 + 1, M_STONE, (i + j) & 1 ? cream : sage)].hold = FLOOR_HOLD;
                x = x1;
            }
        }
        for (int k = 0; k < 2; k++) bx(s, 15.6f + k * 0.4f, 16 + k * 0.4f, 0, 0.3f - k * 0.15f, -1.4f, 1.4f, M_STONE, cream);
        for (float z : {-WZ, WZ}) wall(true, z, s > 0 ? 7.1f : -END - 0.2f, s > 0 ? END + 0.2f : -7.1f, F, 2, 0.4f, M_COLUMN, cream, 0, cream, {}, 0.45f);
        wall(false, s * END, -WZ + 0.2f, WZ - 0.2f, F, 2, 0.4f, M_COLUMN, cream, 0, cream, {{-1.1f, 1.1f, 0, 3, HOLE}}, 0.45f);

        // ---- piers where the wing meets the rotunda, each with an urn
        for (float z : {-WZ, WZ}) {
            for (int k = 0; k < 4; k++) bx(s, 6.62f, 7.10f, F + k * 0.8625f, F + (k + 1) * 0.8625f, z - 0.25f, z + 0.25f, M_COLUMN, cream);
            bx(s, 6.55f, 7.17f, SPRING, SPRING + 0.12f, z - 0.32f, z + 0.32f, M_COLUMN, cream);
        }

        // ---- sides
        const float posts[5] = {7.2f, 9.2f, 11.2f, 13.2f, END};
        for (float z : {-WZ, WZ}) {
            for (int i = 0; i < 5; i++) {
                for (int k = 0; k < 2; k++) bx(s, posts[i] - 0.07f, posts[i] + 0.07f, k ? 2.8f : 1.35f, k ? SPRING - 0.15f : 2.8f, z - 0.07f, z + 0.07f, M_STEEL, white);
                if (i < 4) bx(s, posts[i], posts[i + 1], SPRING - 0.15f, SPRING, z - 0.1f, z + 0.1f, M_STEEL, white);
                if (i < 4) bx(s, posts[i] + 0.07f, posts[i + 1] - 0.07f, 2.52f, 2.58f, z - 0.03f, z + 0.03f, M_STEEL, white);
                for (int k = 0; k < 4 && i < 4; k++) {
                    float x = posts[i] + 0.07f + (k & 1) * 0.93f, y = k & 2 ? 2.58f : 1.35f;
                    bx(s, x + 0.004f, x + 0.926f, y, k & 2 ? SPRING - 0.15f : 2.52f, z - 0.025f, z + 0.025f, M_GLASS, pane);
                }
            }
        }

        // ---- vault: five flat facets round a half circle
        const float turn = PI / 5, facet = 2 * WZ * std::sin(turn / 2), apothem = WZ * std::cos(turn / 2);
        auto edge = [&](int j, float x) { return V3(s * x, SPRING + WZ * std::sin(j * turn), WZ * std::cos(j * turn)); };
        for (int j = 0; j < 5; j++) {
            float mid = (j + 0.5f) * turn, az = std::fabs(apothem * std::cos(mid));
            float start = (az < 1.38f ? 7.0f : (7.0f - az * std::sin(step)) / std::cos(step)) + 0.05f;  // outside of the rotunda here
            Q q = axisAngle({1, 0, 0}, -mid);
            for (int i = 0; i < 5; i++) {
                bar(edge(j, posts[i]), edge(j + 1, posts[i]), 0.06f, 0.07f, M_STEEL, white);
                for (int k = 0; k < 2; k++) {
                    float x0 = i ? posts[i - 1] + 0.06f + k * 0.94f : start, x1 = i ? x0 + 0.94f : posts[0] - 0.06f;
                    if ((!i && k) || x1 - x0 < 0.1f) continue;
                    w.addPiece({s * (x0 + x1) / 2, SPRING + apothem * std::sin(mid), apothem * std::cos(mid)}, {(x1 - x0) / 2 - 0.004f, 0.025f, facet / 2 - 0.05f}, M_GLASS, jit(pane), axisAngle({1, 0, 0}, PI / 2) * q);
                }
                if (j && i < 4) bar(edge(j, posts[i] + 0.06f), edge(j, posts[i + 1] - 0.06f), 0.05f, 0.05f, M_STEEL, white);
            }
        }
        for (int i = 0; i < 4; i++) bx(s, posts[i], posts[i + 1], SPRING + WZ * std::sin(2 * turn) + 0.05f, SPRING + WZ * std::sin(2 * turn) + 0.2f, -0.05f, 0.05f, M_STEEL, copper);

        // ---- end: a door with glass round it and a fanlight above
        for (float z : {-1.1f, 1.1f})
            for (int k = 0; k < 3; k++) bx(s, END - 0.07f, END + 0.07f, k ? 0.15f + k * 1.2f : F, 1.35f + k * 1.2f, z - 0.07f, z + 0.07f, M_STEEL, white);
        bx(s, END - 0.05f, END + 0.05f, 2.7f, 2.8f, -1.03f, 1.03f, M_STEEL, white);
        for (int i = 0; i < 3; i++) { float z0 = -WZ + 0.1f + i * 1.667f; bx(s, END - 0.08f, END + 0.08f, SPRING - 0.15f, SPRING, z0, z0 + 1.667f, M_STEEL, white); }
        for (float z : {-1.85f, 1.85f})
            for (int k = 0; k < 2; k++) bx(s, END - 0.025f, END + 0.025f, 1.35f + k * 1.2f, 2.55f + k * 1.2f, z - 0.67f, z + 0.67f, M_GLASS, pane);
        for (float z : {-0.51f, 0.51f}) {
            bx(s, END - 0.025f, END + 0.025f, 2.8f, SPRING - 0.15f, z - 0.51f, z + 0.51f, M_GLASS, pane);
            w.P[bx(s, END - 0.04f, END + 0.04f, F, F + 2.23f, z - 0.51f, z + 0.51f, M_FURN, sage)].door = true;
        }
        const V3 hub(s * END, SPRING, 0);
        bx(s, END - 0.08f, END + 0.08f, SPRING, SPRING + 0.3f, -0.3f, 0.3f, M_STEEL, white);
        for (int j = 1; j < 5; j++) { V3 d(0, std::sin(j * turn), std::cos(j * turn)); bar(hub + d * 0.3f, hub + d * (WZ - 0.06f), 0.04f, 0.04f, M_STEEL, white); }
        for (int j = 0; j < 5; j++) {
            float mid = (j + 0.5f) * turn;
            V3 d(0, std::sin(mid), std::cos(mid));
            const float cut[3] = {0.42f, 1.35f, apothem - 0.07f};
            for (int k = 0; k < 2; k++) {
                float r = (cut[k] + cut[k + 1]) / 2;
                w.addPiece(hub + d * r, {0.025f, r * std::tan(turn / 2) - 0.03f, (cut[k + 1] - cut[k]) / 2}, M_GLASS, jit(pane), axisAngle({1, 0, 0}, -mid));
            }
        }

        // ---- hanging lamp
        const float crown = SPRING + WZ * std::sin(2 * turn) + 0.05f;
        bx(s, 11.17f, 11.23f, 4.3f, crown, -0.03f, 0.03f, M_STEEL, gold);
        m.lamps.push_back(bx(s, 11.05f, 11.35f, 4.0f, 4.3f, -0.15f, 0.15f, M_FURN, {1, 0.93f, 0.75f}));
    }

    void orangery() {  // left wing: orange trees in square tubs
        int n = 0;
        for (float x : {8.4f, 10.3f, 12.2f, 14.1f})
            for (float z : {-1.75f, 1.75f}) {
                V3 p(-x, F, z);
                const float o = 0.45f, h = 0.66f;
                if (++n == 3) {  // hollow, with something inside
                    for (int i = 0; i < 4; i++) rbox(p + polar(i * PI / 2, o - 0.04f, h / 2), {i & 1 ? o - 0.08f : o, h / 2, 0.04f}, i * PI / 2, M_WOOD, white);
                    chest(p, "IN THE TUB OF AN ORANGE TREE", 0.3f, 0.5f);
                } else box(p + V3(-o, 0, -o), p + V3(o, h, o), M_WOOD, white);
                box(p + V3(-o - 0.03f, h, -o - 0.03f), p + V3(o + 0.03f, h + 0.07f, o + 0.03f), M_WOOD, sage);
                box(p + V3(-0.06f, h + 0.07f, -0.06f), p + V3(0.06f, 1.5f, 0.06f), M_WOOD, V3(0.30f, 0.22f, 0.14f));
                float t = rng.r(0.50f, 0.58f);
                for (int i = 0; i < 4; i++) {  // blocks turned every way make a round crown
                    Q q = axisAngle({0, 1, 0}, i * 0.8f + rng.r(0, 0.4f)) * axisAngle({1, 0, 0}, i * 0.8f) * axisAngle({0, 0, 1}, i * 0.5f);
                    w.addPiece(p + V3(0, 1.45f + t, 0), V3(t * 0.78f), M_LEAF, jit(green * (0.9f + 0.12f * i)), q);
                }
                for (int i = 0; i < 9; i++) {
                    float a = i * 2.4f + rng.r(0, 0.5f), up = rng.r(-0.6f, 0.7f);
                    Q q = axisAngle({0, 1, 0}, a) * axisAngle({1, 0, 0}, 0.8f);
                    w.addPiece(p + polar(a, t * 1.08f * std::sqrt(1 - up * up), 1.45f + t * (1 + 1.08f * up)), V3(0.055f), M_LEAF, jit({0.95f, 0.50f, 0.10f}), q);
                }
            }
    }

    void flowerHouse() {  // right wing: raised beds on one side, a potting bench on the other
        for (float z : {-1.05f, 1.05f}) {
            float a = z < 0 ? -2.38f : 1.12f, b = z < 0 ? -1.12f : 2.38f, x0 = 8.0f, x1 = z < 0 ? 14.6f : 11.4f;
            for (float x = x0; x < x1 - 0.1f; x += 1.1f) {
                box({x, F, z - 0.07f}, {std::min(x + 1.1f, x1), F + 0.62f, z + 0.07f}, M_COLUMN, cream);
                box({x, F + 0.45f, a}, {std::min(x + 1.1f, x1), F + 0.55f, b}, M_STONE, soil);
                for (int i = 0; i < 4; i++) bush({x + 0.28f + (i & 1) * 0.55f, F + 0.55f, a + 0.3f + (i >> 1) * 0.6f}, rng.r(0.35f, 0.6f), 3);
            }
            for (float x : {x0, x1 - 0.1f}) box({x, F, a}, {x + 0.1f, F + 0.45f, b}, M_COLUMN, cream);
        }
        chest({13.0f, F, -1.75f}, "BURIED IN THE FLOWER BED", 0.3f, 0.42f);
        table(13.2f, F, 1.9f, 1.0f, 0.42f);
        for (float x : {12.5f, 13.0f, 13.6f}) {
            box({x - 0.13f, F + 0.8f, 1.75f}, {x + 0.13f, F + 1.05f, 2.01f}, M_FURN, clay);
            rbox({x, F + 1.19f, 1.88f}, {0.16f, 0.14f, 0.16f}, 0.4f, M_FURN, green);
        }
        chest({13.2f, F, 1.95f}, "UNDER THE POTTING BENCH", 0.3f, 0.6f);
    }

    // ---------------------------------------------------------------- garden

    void cypress(float x, float z, float h) {
        box({x - 0.13f, 0, z - 0.13f}, {x + 0.13f, 0.5f, z + 0.13f}, M_WOOD, V3(0.26f, 0.19f, 0.13f));
        const int n = 6;
        const float shape[n] = {0.62f, 0.78f, 0.74f, 0.60f, 0.42f, 0.22f}, d = (h - 0.4f) / n;
        for (int k = 0; k < n; k++) {
            V3 c = V3(0.10f, 0.19f, 0.09f) * rng.r(0.85f, 1.2f);
            float r = shape[k] * h / 6.5f, a = rng.r(0, 1.5f);
            for (int i = 0; i < 2; i++) rbox({x, 0.4f + d * (k + 0.5f), z}, {r, d / 2 + i * 0.03f, r * 0.8f}, a + i * PI / 4, M_LEAF, c);
        }
    }
    void topiary(float x, float z, const char* name) {  // a clipped cone; hollow if it hides something
        const float h = 0.45f;
        for (int k = 0; k < 6; k++) {
            float r = 1.05f - k * 0.16f, a = k * 0.3f;
            V3 c = V3(0.13f, 0.27f, 0.10f) * rng.r(0.9f, 1.15f);
            if (k < 2 && name) ring({x, k * h, z}, 0.45f, r - 0.42f, h, 8, k, M_LEAF, c);
            else for (int i = 0; i < 2; i++) rbox({x, (k + 0.5f) * h, z}, {r * 0.92f, h / 2 + i * 0.004f, r * 0.92f}, a + i * PI / 4, M_LEAF, c);
        }
        rbox({x, 6 * h + 0.2f, z}, V3(0.2f), 0.4f, M_LEAF, V3(0.15f, 0.30f, 0.11f));
        if (name) chest({x, 0, z}, name, 0.3f, 0.7f);
    }
    void urn(float x, float z, const char* name) {
        box({x - 0.42f, 0, z - 0.42f}, {x + 0.42f, 0.16f, z + 0.42f}, M_COLUMN, cream);
        box({x - 0.32f, 0.16f, z - 0.32f}, {x + 0.32f, 0.86f, z + 0.32f}, M_COLUMN, cream * 0.95f);
        box({x - 0.40f, 0.86f, z - 0.40f}, {x + 0.40f, 0.96f, z + 0.40f}, M_COLUMN, cream);
        if (name) chest({x, 0.96f, z}, name, 0.25f, 0.5f);
        else rbox({x, 1.23f, z}, {0.3f, 0.27f, 0.3f}, 0, M_STONE, soil);
        ring({x, 0.96f, z}, 0.36f, 0.12f, 0.30f, 8, false, M_COLUMN, cream);
        ring({x, 1.26f, z}, 0.36f, 0.18f, 0.24f, 8, false, M_COLUMN, cream);
        bush({x, 1.5f, z}, 0.85f, 6);
    }
    void bench(float x, float z, float yaw) {
        M3 r = toM3(axisAngle({0, 1, 0}, yaw));
        auto part = [&](V3 c, V3 h, Mat mat, const V3& col) { rbox(V3(x, 0, z) + r * c, h, yaw, mat, col); };
        for (float e : {-0.75f, 0.75f}) part({e, 0.22f, 0}, {0.06f, 0.22f, 0.24f}, M_STEEL, white);
        part({0, 0.47f, 0}, {0.95f, 0.03f, 0.26f}, M_WOOD, white);
        part({0, 0.78f, -0.24f}, {0.95f, 0.28f, 0.03f}, M_WOOD, white);
    }

    void garden() {
        for (float s : {-1.0f, 1.0f}) {
            // low hedges along the front path, and round beds of flowers with a clipped cone in each
            hedge(std::min(s * 2.0f, s * 2.45f), std::max(s * 2.0f, s * 2.45f), 9.9f, 15.4f);
            for (int k = 0; k < 2; k++) {
                int n = k ? 15 : 10;
                for (int i = 0; i < n; i++) bush(V3(s * 7.6f, 0, 14.2f) + polar((i + 0.5f * k) * 2 * PI / n, k ? 2.2f : 1.45f, 0), k ? 0.5f : 0.6f, 4);
            }
            topiary(s * 7.6f, 14.2f, s > 0 ? "INSIDE THE TOPIARY" : nullptr);
            urn(s * 2.25f, 8.95f, nullptr);
            urn(s * 5.4f, 19.0f, s < 0 ? "IN THE GARDEN URN" : nullptr);
            bench(s * 13, 18.9f, 0);
            topiary(s * 18.6f, 3.4f, nullptr);
            topiary(s * 18.6f, -3.4f, nullptr);
            for (float z : {8.5f, 13.5f, 18.5f, 24.0f}) cypress(s * 22, z, rng.r(5.8f, 6.8f));
            cypress(s * 21, -8, 6.6f);
            hedge(std::min(s * 11.0f, s * 20.0f), std::max(s * 11.0f, s * 20.0f), 23.2f, 23.9f);
        }
        for (int i = 0; i < 7; i++) { float x = -15 + i * 5.0f; cypress(x, -14.5f - 2.5f * (1 - x * x / 225), rng.r(6.0f, 7.4f)); }
        for (float x : {-28.0f, 29.0f}) tree(x, -20, 1.2f);
        tree(-30, 8, 1.1f); tree(32, 12, 1.0f); tree(-14, 38, 1.1f); tree(15, 40, 1.2f);
    }

    void build() {
        m.glow = 0.4f;
        rotunda();
        for (float s : {-1.0f, 1.0f}) wing(s);
        orangery();
        flowerHouse();
        garden();
    }
};

}  // namespace

void planConservatory(World& w, Site& m, Rng& rng) { ConservatoryGen{{w, m, rng}}.build(); }
