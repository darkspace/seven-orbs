// The lighthouse and its keeper's cottage.
#include "builder.h"

// Layout (metres, +z is the front):
//   tower        round, centred on x=-6 z=0, 7.5 across at the bottom and tapering
//   cottage      x[2,11] z[-4,3.5], foundation and storey heights as in the mansion
// Tower levels: floors at 0.9, 4.5, 8.1, 11.7 and the lamp room at 15.3, which opens onto a gallery.
// Each storey is one turn of the stair, 16 treads against the wall, starting at sector 2.

namespace {

struct LighthouseGen : Gen {
    static constexpr float F0 = 0.9f, STOREY = 3.6f, WIDE = 1.3f;  // WIDE: width of the stair
    static constexpr int N = 16, FIRST = 2;                        // sectors round the tower; the stair's first
    const float step = 6.2831853f / N;
    const V3 at{-6, 0, 0};
    V3 white{0.86f, 0.83f, 0.77f}, red{0.62f, 0.14f, 0.11f}, inside{0.70f, 0.72f, 0.70f}, iron{0.13f, 0.14f, 0.16f}, boards{0.42f, 0.27f, 0.15f};

    static float radius(float y) { return 3.3f - 0.05f * (y - F0); }  // of the inside of the wall
    V3 polar(float sector, float r, float y) const { return at + V3(std::sin(sector * step) * r, y, std::cos(sector * step) * r); }

    void tower() {
        // ---- plinth: slabs on two rings of stone, hollow in between, with steps at the front
        for (int layer = 0; layer < 2; layer++) {
            ring(at + V3(0, layer * 0.35f, 0), 3.2f, 0.6f, 0.35f, N, layer, M_STONE, stone);
            ring(at + V3(0, layer * 0.35f, 0), 4.2f, 0.4f, 0.35f, N, layer, M_STONE, stone);
            box(at + V3(-0.4f, layer * 0.35f, -0.4f), at + V3(0.4f, layer * 0.35f + 0.35f, 0.4f), M_STONE, stone);
        }
        for (int i = -5; i < 5; i++)
            for (int j = -5; j < 5; j++) {
                float x = i + 0.5f, z = j + 0.5f;
                if (x * x + z * z < 4.6f * 4.6f) w.P[box(at + V3((float)i, 0.7f, (float)j), at + V3(i + 1.0f, F0, j + 1.0f), M_STONE, stone)].hold = FLOOR_HOLD;
            }
        chest(at + V3(-2.1f, 0, 1.4f), "UNDER THE TOWER FLOOR");
        for (int s = 0; s < 2; s++)
            box(at + V3(-1, 0, 5 + s * 0.45f), at + V3(1, 0.6f - s * 0.3f, 5.45f + s * 0.45f), M_STONE, stone * 1.1f);

        // ---- wall: bands of white and red, a door at the front and windows up the side
        const float rowH = 0.45f, thick = 0.45f;
        const int rows = 31;
        auto gap = [&](float sector) { return std::pair<float, float>{(sector - 0.5f) * step, (sector + 0.5f) * step}; };
        for (int k = 0; k < rows; k++) {
            float y = F0 + k * rowH;
            std::vector<std::pair<float, float>> gaps;
            if (k < 5) gaps.push_back(gap(0));
            for (int s = 0; s < 4; s++)
                for (int side : {4, 12})
                    if (k % 8 >= 4 && k % 8 < 7 && k / 8 == s) gaps.push_back(gap((float)((side + s * 2) % N)));
            ring(at + V3(0, y, 0), radius(y), thick, rowH, N, k & 1, M_COLUMN, k / 8 % 2 ? red : white, gaps, true, inside);
        }
        ring(at + V3(0, F0 + rows * rowH, 0), radius(15), thick, 0.25f, N, true, M_COLUMN, white, {}, true, inside);
        for (int s = 0; s < 4; s++)
            for (int side : {4, 12}) {
                float y = F0 + (s * 8 + 4) * rowH, a = (float)((side + s * 2) % N), r = radius(y) + thick / 2;
                for (int h = 0; h < 2; h++)
                    rbox(polar(a, r, y + 0.675f * (h + 0.5f)), {r * std::tan(step / 2) - 0.03f, 0.3375f, 0.03f}, a * step, M_GLASS, V3(0.7f));
            }
        for (float dx : {-0.34f, 0.34f})
            w.P[box(at + V3(dx - 0.34f, F0, 3.45f), at + V3(dx + 0.34f, F0 + 2.25f, 3.55f), M_FURN, mahogany)].door = true;

        // ---- stairs, floors and the pillar in the middle
        for (int s = 0; s < 4; s++) {
            float y = F0 + s * STOREY;
            for (int k = 0; k < N; k++) {
                float top = y + STOREY / N * (k + 1), bottom = std::max(y, top - 0.5f), ro = radius(top) - 0.01f;
                float a = (FIRST + k) * step;
                for (int i = 0; i < 2; i++)
                    arc(at + V3(0, bottom, 0), a - step / 2, a + step / 2, ro - WIDE * (1 - i * 0.5f), WIDE / 2, top - bottom, M_STAIR, oak);
            }
            float up = y + STOREY - 0.2f, ro = radius(y + STOREY - 0.45f) - 0.005f, rc = ro - WIDE - 0.02f;
            for (int k = 0; k < 5; k++)  // the floor above, left open over the upper treads for headroom
                for (int i = 0; i < 2; i++)
                    arc(at + V3(0, up, 0), (FIRST + k - 0.5f) * step, (FIRST + k + 0.5f) * step, ro - WIDE * (1 - i * 0.5f), WIDE / 2, 0.2f, M_FLOOR, boards);
            const int planks = 7;
            for (int i = 0; i < planks; i++) {
                float z0 = -rc + 2 * rc * i / planks, z1 = z0 + 2 * rc / planks, far = std::max(std::fabs(z0), std::fabs(z1));
                float half = std::sqrt(std::max(0.05f, rc * rc - far * far * 0.85f));
                for (int e = 0; e < 2; e++)
                    box(at + V3(e ? 0 : -half, up, z0), at + V3(e ? half : 0, up + 0.2f, z1), M_FLOOR, boards, 3, plaster);
            }
            for (int h = 0; h < 4; h++)
                box(at + V3(-0.22f, y + h * 0.85f, -0.22f), at + V3(0.22f, y + (h + 1) * 0.85f, 0.22f), M_COLUMN, trim);
        }
        const float a1 = 11, a2 = 12;
        chest(polar(a1, 1.05f, F0 + STOREY), "ON THE FIRST LANDING");
        chest(polar(a2, 0.98f, F0 + 3 * STOREY), "ON THE TOP LANDING");
        chest(polar(5, 0.9f, F0) + V3(0, 0, -0.5f), "AT THE FOOT OF THE TOWER STAIRS");
        crate(at.x - 0.9f, F0 + 2 * STOREY, at.z - 0.6f, 0.25f);
        crate(at.x + 0.8f, F0 + 2 * STOREY, at.z - 0.8f, 0.3f);

        // ---- gallery round the lamp room
        const float G = F0 + 4 * STOREY, rl = radius(G);
        ring(at + V3(0, G - 0.65f, 0), radius(14.4f) + thick, 0.4f, 0.45f, N, false, M_COLUMN, trim);
        for (float r : {rl, rl + 0.8f})
            for (int id : ring(at + V3(0, G - 0.2f, 0), r, 0.8f, 0.2f, N, false, M_COLUMN, trim)) w.P[id].hold = FLOOR_HOLD;
        for (int i = 0; i < N; i++) {
            rbox(polar(i + 0.5f, rl + 1.5f, G + 0.45f), {0.05f, 0.45f, 0.05f}, (i + 0.5f) * step, M_COLUMN, white);
            arc(at + V3(0, G + 0.9f, 0), (i - 0.5f) * step, (i + 0.5f) * step, rl + 1.44f, 0.12f, 0.1f, M_COLUMN, red);
        }

        // ---- lamp room: low wall, glass between posts, and a stepped red roof
        const float door = 4;  // sector with the way out to the gallery
        for (int k = 0; k < 2; k++) ring(at + V3(0, G + k * rowH, 0), rl, 0.3f, rowH, N, k & 1, M_COLUMN, red, {gap(door)}, true, inside);
        const float g0 = G + 0.9f, g1 = G + 2.9f, rg = rl + 0.15f;
        for (int i = 0; i < N; i++) {
            for (int h = 0; h < 2; h++) rbox(polar(i + 0.5f, rg / std::cos(step / 2), g0 + 0.5f + h), {0.08f, 0.5f, 0.08f}, (i + 0.5f) * step, M_COLUMN, iron * 2);
            if (i != (int)door)
                for (int h = 0; h < 2; h++) rbox(polar((float)i, rg, g0 + 0.5f + h), {rg * std::tan(step / 2) - 0.09f, 0.5f, 0.03f}, i * step, M_GLASS, V3(0.7f));
        }
        float y = g1;
        for (float ro = rl + 0.6f; ro > 0.2f; ro -= 0.4f, y += 0.35f) {
            float t = std::min(0.9f, ro);
            if (ro > 0.7f) ring(at + V3(0, y, 0), ro - t, t, 0.35f, ro > 1.5f ? N : 8, false, M_WOOD, red);
            else rbox(at + V3(0, y + 0.175f, 0), {ro, 0.175f, ro}, 0, M_WOOD, red);
        }
        box(at + V3(-0.05f, y, -0.05f), at + V3(0.05f, y + 1.3f, 0.05f), M_FURN, {0.75f, 0.58f, 0.22f});

        // the lamp, and a chest beside it
        box(at + V3(-0.45f, G, -0.45f), at + V3(0.45f, G + 0.8f, 0.45f), M_STONE, stone);
        box(at + V3(-0.3f, G + 0.8f, -0.3f), at + V3(0.3f, G + 0.9f, 0.3f), M_FURN, iron * 2);
        m.lamps.push_back(box(at + V3(-0.2f, G + 0.9f, -0.2f), at + V3(0.2f, G + 1.6f, 0.2f), M_FURN, {1, 0.93f, 0.7f}));
        box(at + V3(-0.3f, G + 1.6f, -0.3f), at + V3(0.3f, G + 1.7f, 0.3f), M_FURN, iron * 2);
        chest(polar(6, 1.95f, G), "BESIDE THE GREAT LAMP");

        // ---- the fog bell, on a gallows over the gallery rail at the front
        for (float dx : {-0.9f, 0.9f}) {
            float r = rl + 1.05f;
            for (int h = 0; h < 2; h++) box(at + V3(dx - 0.1f, G + h * 1.05f, r - 0.1f), at + V3(dx + 0.1f, G + (h + 1) * 1.05f, r + 0.1f), M_WOOD, oak);
            box(at + V3(dx - 0.1f, G + 2.1f, r - 0.2f), at + V3(dx + 0.1f, G + 2.35f, r + 1.6f), M_WOOD, oak);
        }
        float zb = rl + 2.4f;
        box(at + V3(-1.0f, G + 2.35f, zb - 0.15f), at + V3(1.0f, G + 2.6f, zb + 0.15f), M_WOOD, oak);
        bell(at + V3(0, G + 2.35f, zb), "INSIDE THE FOG BELL");
    }

    void cottage() {
        const Rect C{2, 11, -4, 3.5f};
        const std::vector<Open> none;
        V3 wash(0.80f, 0.78f, 0.72f), paper(0.40f, 0.48f, 0.50f);
        shell(C, 0, 2, 0.5f, M_STONE, stone, stone, 15, none, none, none, none);
        wall(false, 6.3f, -3.5f, 3.0f, 0, 2, 0.4f, M_STONE, stone, 0, stone, none);
        slab(C, 1.0f, boards);
        auto front = windows(6.6f, 10.8f, 2, 1.2f, L1, 1.5f);
        front.push_back({4.8f, 6.0f, L1, L1 + 2.5f, DOOR});
        shell(C, L1, 7, 0.3f, M_BRICK, wash, paper, 15, windows(2, 11, 3, 1.2f, L1, 1.5f), front, windows(-4, 3.5f, 1, 1.2f, L1, 1.5f), none);
        wall(false, 6.4f, -3.7f, 3.2f, L1, 7, 0.2f, M_PLASTER, paper, 0, plaster, {{0.8f, 2.2f, L1, L1 + 2.5f, HOLE}});
        wall(false, 9.9f, -3.7f, 3.2f, L1, 7, 0.2f, M_PLASTER, paper, 0, plaster, none);  // hides a closet
        chest({10.3f, L1, -2.4f}, "BEHIND THE COTTAGE PANTRY");
        Rect hole{2.4f, 3.9f, -2.0f, 1.0f};
        slab(C, 4.7f, boards, &hole);
        stairs(2.45f, 3.85f, -2.0f, L1);
        gable(C, true, L2, 0.85f, 0.4f, 0.4f, 0.3f, wash);
        chimney(11.72f, -0.5f, 10.5f, 5.0f, "INSIDE THE COTTAGE CHIMNEY");
        for (int s = 0; s < 3; s++) box({4.4f, 0, 3.5f + s * 0.4f}, {6.4f, 0.9f - s * 0.3f, 3.9f + s * 0.4f}, M_STONE, stone * 1.1f);
        chest({8.6f, 0, -1.5f}, "UNDER THE COTTAGE FLOOR");
        chest({8.8f, L2, -0.4f}, "IN THE COTTAGE LOFT");
        bed(8.6f, L1, -2.4f, {0.20f, 0.30f, 0.46f});
        table(8.2f, L1, 1.6f, 0.8f, 0.5f);
        for (float x : {7.8f, 8.6f}) chair(x, L1, 2.6f, 1);
        bookcase(6.1f, L1, -2.4f, 2.0f, -1);
        painting(false, 6.5f, -2.0f, L1 + 1.9f, 1);
        for (float x : {5.2f, 7.0f}) crate(x, L2, rng.r(-0.8f, 0.8f), rng.r(0.25f, 0.4f));
    }

    void build() {
        tower();
        cottage();

        // ---- outside: an oil store, a picket fence and the rocks of the headland
        const Rect O{-4.2f, -1.2f, -9.5f, -6.5f};
        shell(O, 0, 5, 0.3f, M_STONE, stone, stone, 15, {}, {{-3.3f, -2.1f, 0, 2.5f, DOOR}}, {}, {});
        for (float x = O.x0; x < O.x1 - 0.1f; x += 1) box({x, 2.5f, O.z0}, {x + 1, 2.7f, O.z1}, M_WOOD, oak);
        chest({-1.95f, 0, -8.7f}, "IN THE OIL STORE");
        for (float z : {-8.8f, -8.1f}) box({-3.8f, 0, z}, {-3.3f, 0.8f, z + 0.5f}, M_FURN, {0.25f, 0.30f, 0.32f});

        // boulders at the foot of the cliffs, and a few in the grass above
        for (int i = 0; i < 64; i++) {
            float a = rng.r(-0.35f, 3.5f) + 1.5707963f, want = i < 52 ? rng.r(-4.0f, 0.8f) : rng.r(3.5f, 5), r = 14;
            V3 dir(std::sin(a), 0, std::cos(a)), p;
            while (r < 60 && w.land.shore(1 + dir.x * r, 3 + dir.z * r) > want) r += 0.25f;
            p = V3(1, 0, 3) + dir * r;
            if (p.z > 26) continue;
            p.y = w.land.height(p.x, p.z) - 0.15f;
            float s = i < 52 ? rng.r(0.9f, 2.3f) : rng.r(0.3f, 0.6f);
            rock(p + V3(0, s * 0.45f, 0), s);
            if (i & 1) rock(p + V3(dir.z * s * 0.9f, s * 0.2f, -dir.x * s * 0.9f), s * 0.7f);
        }
        for (float x = 2.2f; x < 13; x += 0.45f)
            if (x < 4.4f || x > 6.4f) box({x, 0, 8.0f}, {x + 0.12f, 0.95f, 8.06f}, M_FURN, white);
        for (auto [a, b] : {std::pair{2.1f, 4.4f}, std::pair{6.5f, 12.9f}}) box({a, 0.55f, 8.06f}, {b, 0.67f, 8.12f}, M_FURN, white);
        const V3 trees[] = {{14.5f, 0, -4}, {-16, 0, 34}, {19, 0, 35}, {8, 0, 40}, {-10, 0, 42}};
        for (const V3& t : trees) tree(t.x + rng.r(-1, 1), t.z + rng.r(-1, 1), rng.r(0.7f, 0.95f));
    }
};

}  // namespace

void planLighthouse(World& w, Site& m, Rng& rng) { LighthouseGen{{w, m, rng}}.build(); }
