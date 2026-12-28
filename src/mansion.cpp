// The mansion.
#include "builder.h"

// Layout (metres, +z is the front):
//   centre block x[-8,8]  z[-5,5]      wings x[-15,-8] and x[8,15], z[-7,9]
//   tower        x[-19,-15] z[-7,-3]   portico x[-4,4] z[5,8.5]
// Levels: foundation 0-1, slab 1-1.2, walls 1.2-4.7, slab 4.7-4.9, walls 4.9-8.4, slab 8.4-8.6, roof above.

namespace {

struct MansionGen : Gen {
    // A 1930s saloon. In its own space +x is forwards, the wheels stand on y=0 and it is centred on z=0.
    void car(const V3& at, float yaw) {
        const Q turn = axisAngle({0, 1, 0}, yaw);
        const M3 R = toM3(turn);
        const V3 paints[4] = {{0.45f, 0.05f, 0.07f}, {0.05f, 0.24f, 0.13f}, {0.07f, 0.13f, 0.36f}, {0.47f, 0.40f, 0.26f}};
        const V3 paint = paints[rng.i(4)], black(0.06f, 0.06f, 0.07f), chrome(0.80f, 0.81f, 0.83f), hide(0.45f, 0.24f, 0.12f), tyre(0.09f, 0.09f, 0.09f);
        auto part = [&](V3 c, V3 h, const V3& col, Mat mat = M_CAR, float tilt = 0) {
            return w.addPiece(at + R * c, h, mat, jit(col, 0.02f), turn * axisAngle({0, 0, 1}, tilt));
        };
        auto span = [&](V3 mn, V3 mx, const V3& col, Mat mat = M_CAR) { return part((mn + mx) * 0.5f, (mx - mn) * 0.5f, col, mat); };
        // running gear
        for (float x : {-1.45f, 1.45f}) {
            span({x - 0.06f, 0.30f, -0.72f}, {x + 0.06f, 0.42f, 0.72f}, black);
            for (float s : {-1.0f, 1.0f}) {
                for (int k = 0; k < 10; k++) {
                    float a = (k * 0.2f - 0.5f) * 3.14159265f;
                    part({x + std::cos(a) * 0.29f, 0.36f + std::sin(a) * 0.29f, s * 0.80f}, {0.07f, 0.108f, 0.09f}, tyre, M_RUBBER, a);
                }
                part({x, 0.36f, s * 0.80f}, {0.155f, 0.155f, 0.07f}, chrome);
            }
        }
        for (int i = 0; i < 4; i++) span({-2.0f + i * 0.9875f, 0.42f, -0.60f}, {-2.0f + (i + 1) * 0.9875f, 0.54f, 0.60f}, black);
        // bonnet, engine and radiator
        for (float s : {-1.0f, 1.0f}) {
            for (int i = 0; i < 2; i++) part({0.8325f + i * 0.745f, 0.77f, s * 0.43f}, {0.3725f, 0.23f, 0.03f}, paint);
            part({1.205f, 1.03f, s * 0.23f}, {0.745f, 0.03f, 0.23f}, paint);
        }
        span({0.46f, 1.06f, -0.02f}, {1.95f, 1.09f, 0.02f}, chrome);
        span({0.7f, 0.54f, -0.25f}, {1.6f, 0.86f, 0.25f}, black * 2);
        span({1.95f, 0.52f, -0.34f}, {2.05f, 1.12f, 0.34f}, chrome);
        for (int i = -2; i <= 2; i++) span({2.05f, 0.60f, i * 0.12f - 0.035f}, {2.07f, 1.04f, i * 0.12f + 0.035f}, black);
        span({1.97f, 1.12f, -0.03f}, {2.03f, 1.22f, 0.03f}, {0.75f, 0.58f, 0.22f});
        // wings, running boards, lamps and bumpers
        for (float s : {-1.0f, 1.0f}) {
            auto wing = [&](float x, float in) {
                float z = s * (in + 0.93f) / 2, h = (0.93f - in) / 2;
                part({x, 0.83f, z}, {0.30f, 0.03f, h}, black);
                part({x + 0.45f, 0.67f, z}, {0.22f, 0.03f, h}, black, M_CAR, -0.80f);
                part({x - 0.45f, 0.67f, z}, {0.22f, 0.03f, h}, black, M_CAR, 0.80f);
            };
            wing(1.45f, 0.47f);
            wing(-1.45f, 0.63f);
            part({0, 0.45f, s * 0.77f}, {0.80f, 0.03f, 0.16f}, black);
            part({1.60f, 0.97f, s * 0.62f}, {0.12f, 0.11f, 0.11f}, chrome);
            part({1.735f, 0.97f, s * 0.62f}, {0.015f, 0.08f, 0.08f}, {1.0f, 0.93f, 0.68f});
            part({2.035f, 0.46f, s * 0.35f}, {0.085f, 0.04f, 0.05f}, black);
            part({2.16f, 0.46f, s * 0.43f}, {0.04f, 0.05f, 0.43f}, chrome);
            part({-2.06f, 0.46f, s * 0.35f}, {0.06f, 0.04f, 0.05f}, black);
            part({-2.16f, 0.46f, s * 0.43f}, {0.04f, 0.05f, 0.43f}, chrome);
            part({-2.08f, 0.85f, s * 0.50f}, {0.02f, 0.05f, 0.05f}, {0.65f, 0.03f, 0.02f});
            // cabin side: two doors, windows and pillars, then the side of the boot
            part({0.02f, 0.77f, s * 0.59f}, {0.43f, 0.23f, 0.03f}, paint);
            part({-0.83f, 0.77f, s * 0.59f}, {0.42f, 0.23f, 0.03f}, paint);
            for (float x : {-0.30f, -1.10f}) part({x, 0.90f, s * 0.635f}, {0.07f, 0.015f, 0.015f}, chrome);
            for (float x : {0.36f, -0.40f, -1.22f}) part({x, 1.19f, s * 0.59f}, {0.03f, 0.19f, 0.03f}, paint);
            part({-0.02f, 1.19f, s * 0.59f}, {0.35f, 0.19f, 0.015f}, V3(0.7f), M_GLASS);
            part({-0.81f, 1.19f, s * 0.59f}, {0.38f, 0.19f, 0.015f}, V3(0.7f), M_GLASS);
            part({0.36f, 1.19f, s * 0.28f}, {0.015f, 0.19f, 0.28f}, V3(0.7f), M_GLASS);
            part({-1.22f, 1.19f, s * 0.41f}, {0.03f, 0.19f, 0.15f}, paint);
            part({-1.63f, 0.75f, s * 0.59f}, {0.37f, 0.21f, 0.03f}, paint);
            part({0.02f, 1.42f, s * 0.33f}, {0.43f, 0.04f, 0.33f}, black);
            part({-0.85f, 1.42f, s * 0.33f}, {0.44f, 0.04f, 0.33f}, black);
        }
        span({-1.15f, 1.46f, -0.5f}, {0.3f, 1.50f, 0.5f}, black);
        part({-1.22f, 1.19f, 0}, {0.015f, 0.19f, 0.26f}, V3(0.7f), M_GLASS);
        span({0.39f, 0.54f, -0.56f}, {0.45f, 1.0f, 0.56f}, paint);
        span({-1.25f, 0.54f, -0.56f}, {-1.19f, 1.0f, 0.56f}, paint);
        // inside
        span({-0.45f, 0.54f, -0.54f}, {-0.05f, 0.78f, 0.54f}, hide, M_FURN);
        span({-0.56f, 0.54f, -0.54f}, {-0.46f, 1.15f, 0.54f}, hide, M_FURN);
        span({-1.18f, 0.54f, -0.54f}, {-0.78f, 0.78f, 0.54f}, hide, M_FURN);
        span({0.23f, 0.80f, -0.55f}, {0.385f, 0.97f, 0.55f}, mahogany, M_FURN);
        span({0.17f, 0.82f, -0.43f}, {0.22f, 1.08f, -0.17f}, black);
        // the boot, with something in it
        span({-2.06f, 0.54f, -0.62f}, {-2.0f, 0.96f, 0.62f}, paint);
        span({-2.06f, 0.96f, -0.62f}, {-1.26f, 1.02f, 0.62f}, paint);
        span({-2.08f, 0.60f, -0.16f}, {-2.06f, 0.71f, 0.16f}, {0.85f, 0.82f, 0.70f}, M_FURN);
        chest(at + R * V3(-1.63f, 0.54f, 0), "IN THE TRUNK OF THE CAR", 0.26f, 0.40f);
        m.spots.back().sure = true;
    }

    void build() {
        const Rect C{-8, 8, -5, 5}, WL{-15, -8, -7, 9}, WR{8, 15, -7, 9}, T{-19, -15, -7, -3};
        const std::vector<Open> none;
        // pick this mansion's colours
        V3 brickPal[4] = {{0.50f, 0.25f, 0.19f}, {0.56f, 0.36f, 0.25f}, {0.44f, 0.24f, 0.22f}, {0.58f, 0.44f, 0.32f}};
        brick = brickPal[rng.i(4)];
        V3 wallpaper[8] = {{0.32f, 0.42f, 0.36f}, {0.52f, 0.24f, 0.24f}, {0.26f, 0.33f, 0.46f}, {0.66f, 0.56f, 0.34f},
                           {0.48f, 0.36f, 0.48f}, {0.62f, 0.50f, 0.42f}, {0.34f, 0.46f, 0.50f}, {0.55f, 0.42f, 0.28f}};
        for (int i = 7; i > 0; i--) std::swap(wallpaper[i], wallpaper[rng.i(i + 1)]);

        // ---- foundations
        for (const Rect& r : {WL, WR, T}) shell(r, 0, 2, 0.5f, M_STONE, stone, stone, 15, none, none, none, none);
        shell(C, 0, 2, 0.5f, M_STONE, stone, stone, 3, none, none, none, none);
        wall(false, -3, -4.5f, 4.5f, 0, 2, 0.4f, M_STONE, stone, 0, stone, none);
        wall(false, 3, -4.5f, 4.5f, 0, 2, 0.4f, M_STONE, stone, 0, stone, none);
        wall(true, 1, -14.5f, -8.5f, 0, 2, 0.4f, M_STONE, stone, 0, stone, none);
        wall(true, 1, 8.5f, 14.5f, 0, 2, 0.4f, M_STONE, stone, 0, stone, none);

        // ---- floors
        Rect stairHole{-1.2f, 1.2f, -4, -1}, atticC{-0.75f, 0.75f, 1, 4}, atticW{-12.25f, -10.75f, -4, -1}, atticE{10.75f, 12.25f, -4, -1};
        for (int l = 0; l < 3; l++) {
            float y = l == 0 ? 1.0f : l == 1 ? 4.7f : 8.4f;
            V3 fc = l == 2 ? V3(0.42f, 0.33f, 0.22f) : V3(0.46f, 0.28f, 0.15f);
            slab(C, y, fc, l == 1 ? &stairHole : l == 2 ? &atticC : nullptr);
            slab(WL, y, fc, l == 2 ? &atticW : nullptr);
            slab(WR, y, fc, l == 2 ? &atticE : nullptr);
            if (l == 0) slab(T, y, fc);  // its upper floors come with the stair
        }

        // ---- outer walls, two storeys
        for (int l = 0; l < 2; l++) {
            float y = l ? L2 : L1;
            auto front = windows(-8, -3.5f, 1, 2.0f, y);
            for (auto& o : windows(3.5f, 8, 1, 2.0f, y)) front.push_back(o);
            if (l == 0) front.push_back({-1.0f, 1.0f, y, y + 2.5f, DOOR});
            else front.push_back({-1.0f, 1.0f, y, y + 2.5f, WINDOW});
            for (float x : {-2.4f, 1.6f}) front.push_back({x, x + 0.8f, y + 1, y + 3, WINDOW});
            shell(C, y, 7, 0.3f, M_BRICK, brick, wallpaper[l], 3, windows(-3, 8, 3, 1.6f, y), front, none, none);

            for (int s = 0; s < 2; s++) {
                const Rect& r = s ? WR : WL;
                // courtyard side only has windows forward of the centre block
                auto inner = windows(5.2f, 8.6f, 1, 1.6f, y);
                inner.push_back({2.0f, 3.5f, y, y + 2.5f, DOOR});
                auto outer = s ? std::vector<Open>{{-5.6f, -4.0f, y + 1, y + 3, WINDOW}, {-1.8f, -0.2f, y + 1, y + 3, WINDOW}, {5.4f, 7.0f, y + 1, y + 3, WINDOW}}
                               : windows(-2.6f, 8.6f, 3, 1.6f, y);
                if (s == 0 && l == 0) outer.push_back({-5.5f, -4.5f, y, y + 2.5f, DOOR});  // into the tower
                shell(r, y, 7, 0.3f, M_BRICK, brick, wallpaper[2 + s * 2 + l], 15, windows(r.x0, r.x1, 2, 1.6f, y), windows(r.x0, r.x1, 2, 2.0f, y),
                      s ? inner : outer, s ? outer : inner);
                wall(true, 1, r.x0 + 0.3f, r.x1 - 0.3f, y, 7, 0.2f, M_PLASTER, wallpaper[2 + s * 2 + l], 0, plaster,
                     {{r.x0 + 1.5f, r.x0 + 3.0f, y, y + 2.5f, l ? HOLE : DOOR}});
            }
            for (float x : {-3.0f, 3.0f})
                wall(false, x, -4.7f, 4.7f, y, 7, 0.2f, M_PLASTER, wallpaper[6 + l], 0, plaster, {{1.5f, 3.0f, y, y + 2.5f, l ? DOOR : HOLE}});
        }

        // The wings' walls facing the centre block are indoors on both sides.
        for (Piece& p : w.P)
            if ((p.mat == M_BRICK || p.mat == M_COLUMN) && std::fabs(std::fabs(p.pos.x) - 8.15f) < 0.02f && std::fabs(p.pos.z) < 5 && p.pos.y > L1) {
                p.mat = M_PLASTER;
                p.color = jit(wallpaper[p.pos.y > L2 ? 7 : 6]);
                p.mass = 8 * p.half.x * p.half.y * p.half.z * kMat[M_PLASTER].density;
            }

        // ---- hidden closets: false walls in the east room of the centre block
        for (int l = 0; l < 2; l++) {
            float y = l ? L2 : L1;
            wall(true, -3.4f, 3.1f, 8.0f, y, 7, 0.2f, M_PLASTER, wallpaper[6 + l], 0, plaster, none);
            chest({l ? 7.0f : 4.6f, y, -4.1f}, l ? "BEHIND A FALSE WALL UPSTAIRS" : "BEHIND A FALSE WALL");
        }

        // ---- tower
        for (int l = 0; l < 3; l++) {
            float y = l == 0 ? L1 : l == 1 ? L2 : L3;
            auto win = [&](float a, float b) { return l == 0 ? none : windows(a, b, 1, 1.2f, y, l == 2 ? 2.0f : 1.5f); };
            // beside the wing the tower wall is blank
            shell(T, y, 7, 0.3f, M_STONE, V3(0.52f, 0.49f, 0.45f), wallpaper[l], 15, win(-19, -15), win(-19, -15), win(-7, -3), l == 2 ? win(-7, -3) : l == 0 ? std::vector<Open>{{-5.5f, -4.5f, y, y + 2.5f, HOLE}} : none);
            if (l < 2) towerStair(T, y);
        }
        slab(T, 12.1f, {0.42f, 0.33f, 0.22f});
        {
            float y = 12.3f;
            for (float hw = 2.35f; hw > 0.2f; hw -= 0.27f, y += 0.45f) {
                auto xs = cuts(-17 - hw, -17 + hw, 1.2f, 0.2f), zs = cuts(-5 - hw, -5 + hw, 1.2f, 0.4f);
                for (size_t i = 0; i + 1 < xs.size(); i++)
                    for (size_t j = 0; j + 1 < zs.size(); j++)
                        box({xs[i], y, zs[j]}, {xs[i + 1], y + 0.45f, zs[j + 1]}, M_WOOD, slate * rng.r(0.85f, 1.1f));
            }
            box({-17.06f, y, -5.06f}, {-16.94f, y + 1.2f, -4.94f}, M_FURN, {0.75f, 0.58f, 0.22f});
        }
        chest({-17.8f, L1, -5.8f}, "UNDER THE TOWER STAIRS");
        chest({-16.2f, L3, -4.2f}, "AT THE TOP OF THE TOWER");

        // ---- portico
        for (int s = 0; s < 3; s++)
            box({-2.0f, 0, 8.5f + s * 0.4f}, {2.0f, 0.75f - s * 0.25f, 8.9f + s * 0.4f}, M_STONE, trim * 0.85f);
        for (int ix = 0; ix < 8; ix++)
            for (int iz = 0; iz < 3; iz++)
                for (int iy = 0; iy < 2; iy++) {
                    if (iz == 1 && (ix == 3 || ix == 4)) continue;  // hollow for a chest
                    float z0 = 5 + iz * 3.5f / 3, z1 = z0 + 3.5f / 3;
                    box({-4.0f + ix, iy * 0.5f, z0}, {-3.0f + ix, iy * 0.5f + 0.5f, z1}, M_STONE, trim * 0.8f);
                }
        slab({-4, 4, 5, 8.5f}, 1.0f, trim * 0.9f);
        chest({0, 0, 6.75f}, "UNDER THE FRONT PORCH");
        for (float x : {-3.6f, -1.6f, 1.6f, 3.6f})
            for (int k = 0; k < 4; k++) {
                float r = k == 0 || k == 3 ? 0.3f : 0.23f;
                box({x - r, L1 + k * 0.875f, 8.1f - r}, {x + r, L1 + (k + 1) * 0.875f, 8.1f + r}, M_COLUMN, trim);
            }
        slab({-4, 4, 5, 8.5f}, 4.7f, trim * 0.9f);
        for (float x = -3.9f; x < 3.95f; x += 0.6f) box({x - 0.07f, L2, 8.25f}, {x + 0.07f, L2 + 0.7f, 8.39f}, M_COLUMN, trim);
        for (int i = 0; i < 4; i++) box({-4.0f + i * 2, L2 + 0.7f, 8.2f}, {-2.0f + i * 2, L2 + 0.85f, 8.44f}, M_COLUMN, trim);

        // ---- roofs
        gable(C, true, L3, 0.70f, 0.45f, 0.45f, 0, brick);
        gable(WL, false, L3, 0.70f, 0.4f, 0, 0.3f, brick);
        gable(WR, false, L3, 0.70f, 0, 0.4f, 0.3f, brick);

        // ---- chimneys
        chimney(-5.5f, -5.72f, 14.0f, 6.0f, "INSIDE THE WEST CHIMNEY");
        chimney(15.72f, 2.2f, 13.0f, 9.0f, "HIGH IN THE EAST CHIMNEY");

        // ---- more hiding places
        chest({0.0f, 0, -2.0f}, "UNDER THE GREAT HALL");
        chest({-11.0f, 0, 5.5f}, "UNDER THE WEST WING");
        chest({12.0f, 0, -3.5f}, "UNDER THE EAST WING");
        chest({3.5f, L3, 0.6f}, "IN THE MAIN ATTIC");
        chest({-11.5f, L3, 6.0f}, "IN THE WEST ATTIC");
        chest({11.5f, L3, -6.0f}, "IN THE EAST ATTIC");
        chest({-14.0f, L2, -6.0f}, "IN THE WEST BEDROOM");
        chest({9.2f, L1, -6.0f}, "IN THE EAST PARLOUR");

        // ---- furniture
        stairs(-1.1f, 1.1f, -4, L1);       // hall, to the upper floor
        stairs(-0.7f, 0.7f, 1, L2);        // upstairs hall, to the main attic
        stairs(-12.2f, -10.8f, -4, L2);    // to the west attic
        stairs(10.8f, 12.2f, -4, L2);      // to the east attic
        chandelier(0, 4.7f, 1.5f);
        for (float z : {0.0f, 3.8f}) { painting(false, -2.9f, z, L1 + 2.2f, 1); painting(false, 2.9f, z, L1 + 2.2f, -1); }
        table(-5.6f, L1, 0, 0.7f, 1.8f);
        for (int i = 0; i < 3; i++) { chair(-5.6f - 1.05f, L1, -1.2f + 1.2f * i, 0); chair(-5.6f + 1.05f, L1, -1.2f + 1.2f * i, 0); }
        sofa(5.5f, L1, 0.2f, {0.18f, 0.32f, 0.24f});
        table(5.5f, L1, 1.8f, 0.6f, 0.35f);
        bookcase(-14.7f, L1, 6.5f, 2.6f, 1);
        bookcase(-14.7f, L1, -1.6f, 2.4f, 1);
        bookcase(-14.7f, L1, 3.0f, 2.4f, 1);
        table(-11.0f, L1, 5.0f, 1.0f, 0.6f);
        chair(-11.0f, L1, 6.0f, 1);
        sofa(-11.0f, L1, -4.0f, {0.42f, 0.14f, 0.12f});
        table(11.6f, L1, 5.5f, 1.3f, 0.7f);
        sofa(11.8f, L1, -2.6f, {0.22f, 0.26f, 0.42f});
        for (int i = 0; i < 2; i++) { chair(10.8f + 1.6f * i, L1, 6.6f, 1); chair(10.8f + 1.6f * i, L1, 4.4f, -1); }
        bed(-5.8f, L2, -2.8f, {0.32f, 0.12f, 0.16f});
        bed(5.6f, L2, -2.0f, {0.16f, 0.22f, 0.38f});
        bed(-11.5f, L2, 3.0f, {0.18f, 0.32f, 0.24f});
        bed(11.5f, L2, 3.0f, {0.5f, 0.42f, 0.2f});
        bed(-11.0f, L2, -5.2f, {0.36f, 0.3f, 0.36f});
        bookcase(-14.7f, L2, 6.2f, 2.2f, 1);
        bookcase(14.7f, L2, -5.4f, 2.0f, -1);
        table(13.4f, L2, -2.6f, 0.8f, 0.5f);
        for (float x : {-5.5f, -1.5f, 1.2f, 6.2f}) crate(x, L3, rng.r(-1.9f, -1.3f), rng.r(0.25f, 0.45f));  // clear of the stairs
        for (float z : {-6.1f, 0.5f, 4.0f}) { crate(-11.5f + rng.r(-0.8f, 0.8f), L3, z, rng.r(0.25f, 0.45f)); crate(11.5f + rng.r(-0.8f, 0.8f), L3, z < 0 ? 7.6f : z + 0.6f, rng.r(0.25f, 0.45f)); }

        car({5.3f, 0, 14.6f}, -2.5f);  // parked on the drive, facing arrivals

        // ---- garden
        hedge(-7.4f, -4.6f, 9.2f, 9.8f);
        hedge(4.6f, 7.4f, 9.2f, 9.8f);
        for (float x : {-15.0f, 10.0f}) hedge(x, x + 5, 10.2f, 10.8f);
        const V3 trees[] = {{-24, 0, 6}, {-27, 0, -8}, {-22, 0, -17}, {-8, 0, -20}, {5, 0, -18}, {17, 0, -19}, {26, 0, -9}, {24, 0, 4}, {29, 0, 15}, {-30, 0, 18}};
        for (const V3& t : trees) tree(t.x + rng.r(-1.5f, 1.5f), t.z + rng.r(-1.5f, 1.5f), rng.r(1.0f, 1.5f));
    }
};

}  // namespace

void planMansion(World& w, Site& m, Rng& rng) { MansionGen{{w, m, rng}}.build(); }
