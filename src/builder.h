// Building blocks for the structures: walls, floors, roofs, stairs, furniture, chests and bells.
#pragma once
#include "site.h"

enum { HOLE, WINDOW, DOOR };
struct Open { float a0, a1, y0, y1; int kind; };

constexpr float L1 = 1.2f, L2 = 4.9f, L3 = 8.6f;

inline uint32_t rgb(float r, float g, float b) {
    auto q = [](float v) { return (uint32_t)(clampf(v, 0, 1) * 255 + 0.5f); };
    return q(r) | q(g) << 8 | q(b) << 16 | 0xff000000u;
}

// Tools shared by all the structures. Each one derives from this and adds its own build().
struct Gen {
    World& w;
    Site& m;
    Rng& rng;

    V3 brick{0.50f, 0.25f, 0.19f}, trim{0.80f, 0.76f, 0.68f}, stone{0.46f, 0.45f, 0.43f};
    V3 plaster{0.78f, 0.72f, 0.62f}, slate{0.22f, 0.25f, 0.31f}, oak{0.44f, 0.27f, 0.14f}, mahogany{0.30f, 0.13f, 0.08f};

    uint32_t jit(const V3& c, float a = 0.06f) {
        float k = 1 + rng.r(-a, a);
        return rgb(c.x * k, c.y * k, c.z * k);
    }
    int box(const V3& mn, const V3& mx, Mat mat, const V3& col, int inFace = -1, const V3& inCol = V3(1)) {
        int id = w.addPiece((mn + mx) * 0.5f, (mx - mn) * 0.5f, mat, jit(col));
        w.P[id].innerFace = (int8_t)inFace;
        w.P[id].inner = rgb(inCol.x, inCol.y, inCol.z);
        return id;
    }

    // Split [a,b] at multiples of `len` (shifted by off), folding slivers into their neighbours.
    static std::vector<float> cuts(float a, float b, float len, float off) {
        std::vector<float> r{a};
        float first = std::floor((a - off) / len) * len + off;
        for (float v = first; v < b; v += len)
            if (v > a + 0.24f * len && v < b - 0.24f * len) r.push_back(v);
        r.push_back(b);
        return r;
    }

    // outSign: which side is outdoors (+1/-1), 0 for interior walls.
    void wall(bool alongX, float fixed, float a, float b, float y0, int rows, float t, Mat mat, const V3& col,
              int outSign, const V3& inCol, const std::vector<Open>& ops, float rowH = 0.5f) {
        int inFace = outSign == 0 ? -1 : alongX ? (outSign > 0 ? 5 : 4) : (outSign > 0 ? 1 : 0);
        for (int r = 0; r < rows; r++) {
            float ya = y0 + r * rowH, yb = ya + rowH, ym = (ya + yb) * 0.5f;
            std::vector<std::pair<float, float>> seg{{a, b}};
            for (const Open& o : ops) {
                if (ym < o.y0 || ym > o.y1) continue;
                std::vector<std::pair<float, float>> n;
                for (auto [s, e] : seg) {
                    if (o.a1 <= s || o.a0 >= e) { n.push_back({s, e}); continue; }
                    if (o.a0 - s > 0.02f) n.push_back({s, o.a0});
                    if (e - o.a1 > 0.02f) n.push_back({o.a1, e});
                }
                seg = n;
            }
            for (auto [s, e] : seg) {
                auto c = cuts(s, e, 1.0f, r & 1 ? 0.5f : 0.0f);
                for (size_t i = 0; i + 1 < c.size(); i++) {
                    bool isTrim = false;
                    if (outSign)
                        for (const Open& o : ops)
                            if (o.kind != HOLE && c[i] < o.a1 - 0.05f && c[i + 1] > o.a0 + 0.05f &&
                                (std::fabs(ya - o.y1) < 0.1f || std::fabs(yb - o.y0) < 0.1f)) isTrim = true;
                    V3 mn = alongX ? V3(c[i], ya, fixed - t / 2) : V3(fixed - t / 2, ya, c[i]);
                    V3 mx = alongX ? V3(c[i + 1], yb, fixed + t / 2) : V3(fixed + t / 2, yb, c[i + 1]);
                    box(mn, mx, isTrim ? M_COLUMN : mat, isTrim ? trim : col, inFace, inCol);
                }
            }
        }
        for (const Open& o : ops) {
            float am = (o.a0 + o.a1) / 2, ym = (o.y0 + o.y1) / 2;
            auto pane = [&](float p0, float p1, float q0, float q1, float th, Mat pm, const V3& pc) {
                V3 mn = alongX ? V3(p0, q0, fixed - th) : V3(fixed - th, q0, p0);
                V3 mx = alongX ? V3(p1, q1, fixed + th) : V3(fixed + th, q1, p1);
                return box(mn, mx, pm, pc);
            };
            if (o.kind == WINDOW) {
                for (int i = 0; i < 4; i++) {
                    pane(i & 1 ? am : o.a0, i & 1 ? o.a1 : am, i & 2 ? ym : o.y0, i & 2 ? o.y1 : ym, 0.03f, M_GLASS, V3(0.7f));
                }
            } else if (o.kind == DOOR) {
                w.P[pane(o.a0, am, o.y0, o.y1, 0.05f, M_FURN, mahogany)].door = true;
                w.P[pane(am, o.a1, o.y0, o.y1, 0.05f, M_FURN, mahogany)].door = true;
            }
        }
    }

    // Evenly spaced windows between a and b.
    std::vector<Open> windows(float a, float b, int n, float width, float y0, float h = 2.0f) {
        std::vector<Open> r;
        for (int i = 0; i < n; i++) {
            float c = a + (b - a) * (i + 0.5f) / n;
            r.push_back({c - width / 2, c + width / 2, y0 + 1.0f, y0 + 1.0f + h, WINDOW});
        }
        return r;
    }

    void slab(const Rect& r, float y, const V3& col, const Rect* hole = nullptr) {
        auto zs = cuts(r.z0, r.z1, 1.0f, 0);
        for (size_t j = 0; j + 1 < zs.size(); j++) {
            auto xs = cuts(r.x0, r.x1, 2.0f, j & 1 ? 1.0f : 0.0f);
            for (size_t i = 0; i + 1 < xs.size(); i++) {
                if (hole && xs[i] < hole->x1 - 0.1f && xs[i + 1] > hole->x0 + 0.1f && zs[j] < hole->z1 - 0.1f && zs[j + 1] > hole->z0 + 0.1f) {
                    if (xs[i] < hole->x0 - 0.1f) box({xs[i], y, zs[j]}, {hole->x0, y + 0.2f, zs[j + 1]}, M_FLOOR, col, 3, plaster);
                    if (xs[i + 1] > hole->x1 + 0.1f) box({hole->x1, y, zs[j]}, {xs[i + 1], y + 0.2f, zs[j + 1]}, M_FLOOR, col, 3, plaster);
                    continue;
                }
                box({xs[i], y, zs[j]}, {xs[i + 1], y + 0.2f, zs[j + 1]}, M_FLOOR, col, 3, plaster);
            }
        }
    }

    // Four outer walls around a rectangle. sides: bit0 -z, bit1 +z, bit2 -x, bit3 +x
    void shell(const Rect& r, float y0, int rows, float t, Mat mat, const V3& col, const V3& inCol, int sides,
               const std::vector<Open>& back, const std::vector<Open>& front, const std::vector<Open>& left, const std::vector<Open>& right) {
        if (sides & 1) wall(true, r.z0 + t / 2, r.x0, r.x1, y0, rows, t, mat, col, -1, inCol, back);
        if (sides & 2) wall(true, r.z1 - t / 2, r.x0, r.x1, y0, rows, t, mat, col, +1, inCol, front);
        float za = r.z0 + (sides & 1 ? t : 0), zb = r.z1 - (sides & 2 ? t : 0);
        if (sides & 4) wall(false, r.x0 + t / 2, za, zb, y0, rows, t, mat, col, -1, inCol, left);
        if (sides & 8) wall(false, r.x1 - t / 2, za, zb, y0, rows, t, mat, col, +1, inCol, right);
    }

    // Gable roof with its ridge along x (alongX) or z. ov0/ov1: eave overhang on the -/+ side.
    void gable(const Rect& r, bool alongX, float ye, float pitch, float ov0, float ov1, float endOv, const V3& gableCol) {
        float a0 = alongX ? r.x0 : r.z0, a1 = alongX ? r.x1 : r.z1;
        float c0 = alongX ? r.z0 : r.x0, c1 = alongX ? r.z1 : r.x1;
        float mid = (c0 + c1) / 2, hw = (c1 - c0) / 2, cs = std::cos(pitch), sn = std::sin(pitch);
        const float th = 0.08f;
        for (int side = 0; side < 2; side++) {
            float sg = side ? 1.0f : -1.0f, ov = side ? ov1 : ov0;
            float S = hw / cs + ov;
            int rows = std::max(1, (int)std::lround(S / 1.0f));
            float L = S / rows;
            Q q = alongX ? axisAngle({1, 0, 0}, sg * pitch) : axisAngle({0, 0, 1}, -sg * pitch);
            for (int k = 0; k < rows; k++) {
                float s = (k + 0.5f) * L - ov;
                float off = hw - s * cs, y = ye + s * sn;
                V3 nrm = alongX ? V3(0, cs, sg * sn) : V3(sg * sn, cs, 0);
                auto c = cuts(a0 - endOv, a1 + endOv, 1.4f, k & 1 ? 0.7f : 0.0f);
                for (size_t i = 0; i + 1 < c.size(); i++) {
                    float am = (c[i] + c[i + 1]) / 2, al = (c[i + 1] - c[i]) / 2;
                    V3 p = (alongX ? V3(am, y, mid + sg * off) : V3(mid + sg * off, y, am)) + nrm * th;
                    V3 h = alongX ? V3(al, th, L / 2) : V3(L / 2, th, al);
                    int id = w.addPiece(p, h, M_ROOF, jit(slate, 0.12f), q);
                    w.P[id].inner = side;  // slope direction, used by the shingle shader
                }
            }
        }
        // ridge caps
        float yr = ye + hw * sn / cs;
        auto c = cuts(a0 - endOv, a1 + endOv, 1.4f, 0.35f);
        for (size_t i = 0; i + 1 < c.size(); i++) {
            V3 mn = alongX ? V3(c[i], yr + 0.03f, mid - 0.14f) : V3(mid - 0.14f, yr + 0.03f, c[i]);
            V3 mx = alongX ? V3(c[i + 1], yr + 0.2f, mid + 0.14f) : V3(mid + 0.14f, yr + 0.2f, c[i + 1]);
            box(mn, mx, M_COLUMN, slate * 0.8f);
        }
        // triangular end walls
        const float rh = 0.25f;
        for (int end = 0; end < 2; end++)
            for (int k = 0; (k + 0.5f) * rh < yr - ye - 0.1f; k++) {
                float ya = ye + k * rh, half = hw - (k + 0.5f) * rh * cs / sn;
                float f0 = end ? a1 - 0.3f : a0;
                auto g = cuts(mid - half, mid + half, 1.0f, k & 1 ? 0.5f : 0.0f);
                for (size_t i = 0; i + 1 < g.size(); i++) {
                    V3 mn = alongX ? V3(f0, ya, g[i]) : V3(g[i], ya, f0);
                    V3 mx = alongX ? V3(f0 + 0.3f, ya + rh, g[i + 1]) : V3(g[i + 1], ya + rh, f0 + 0.3f);
                    box(mn, mx, M_BRICK, gableCol);
                }
            }
    }

    // A sealed chest; one of these holds each orb.
    void chest(const V3& base, const std::string& name, float h = 0.36f, float H = 0.7f) {
        Spot s;
        s.name = name;
        const float t = 0.07f;
        s.pos = base + V3(0, H / 2, 0);
        V3 c(0.36f, 0.20f, 0.10f);
        auto add = [&](V3 mn, V3 mx) { s.chest.push_back(box(base + mn, base + mx, M_CHEST, c)); };
        add({-h, 0, -h}, {h, t, h});
        add({-h, H - t, -h}, {h, H, h});
        add({-h, t, -h}, {h, H - t, -h + t});
        add({-h, t, h - t}, {h, H - t, h});
        add({-h, t, -h + t}, {-h + t, H - t, h - t});
        add({h - t, t, -h + t}, {h, H - t, h - t});
        m.spots.push_back(s);
    }

    void chimney(float cx, float cz, float top, float shelfY, const std::string& name) {
        int row = 0;
        for (float y = 0; y < top - 0.01f; y += 0.5f, row++) {
            const float o = 0.72f, i = 0.42f;
            bool a = row & 1;
            box({cx - (a ? o : i), y, cz - o}, {cx + (a ? o : i), y + 0.5f, cz - i}, M_BRICK, brick * 0.85f);
            box({cx - (a ? o : i), y, cz + i}, {cx + (a ? o : i), y + 0.5f, cz + o}, M_BRICK, brick * 0.85f);
            box({cx - o, y, cz - (a ? i : o)}, {cx - i, y + 0.5f, cz + (a ? i : o)}, M_BRICK, brick * 0.85f);
            box({cx + i, y, cz - (a ? i : o)}, {cx + o, y + 0.5f, cz + (a ? i : o)}, M_BRICK, brick * 0.85f);
        }
        box({cx - 0.42f, shelfY - 0.1f, cz - 0.42f}, {cx + 0.42f, shelfY, cz + 0.42f}, M_STONE, stone);
        chest({cx, shelfY, cz}, name);
    }

    // ---- furniture (all sits on a floor at height y)
    void table(float x, float y, float z, float hx, float hz) {
        for (int i = 0; i < 4; i++) {
            float lx = x + (i & 1 ? hx - 0.08f : -hx + 0.08f), lz = z + (i & 2 ? hz - 0.08f : -hz + 0.08f);
            box({lx - 0.05f, y, lz - 0.05f}, {lx + 0.05f, y + 0.72f, lz + 0.05f}, M_FURN, oak);
        }
        box({x - hx, y + 0.72f, z - hz}, {x + hx, y + 0.8f, z + hz}, M_FURN, oak);
    }
    void chair(float x, float y, float z, float back) {
        V3 c(0.42f, 0.10f, 0.12f);
        box({x - 0.22f, y, z - 0.22f}, {x + 0.22f, y + 0.45f, z + 0.22f}, M_FURN, c);
        box({x - 0.22f, y + 0.45f, z + back * 0.17f - 0.05f}, {x + 0.22f, y + 1.05f, z + back * 0.17f + 0.05f}, M_FURN, c * 0.8f);
    }
    void bed(float x, float y, float z, const V3& cover) {
        box({x - 0.9f, y, z - 1.0f}, {x + 0.9f, y + 0.3f, z + 1.0f}, M_FURN, mahogany);
        box({x - 0.85f, y + 0.3f, z - 0.98f}, {x + 0.85f, y + 0.55f, z + 0.98f}, M_FURN, cover);
        box({x - 0.6f, y + 0.55f, z - 0.9f}, {x + 0.6f, y + 0.68f, z - 0.5f}, M_FURN, {0.85f, 0.83f, 0.78f});
        box({x - 0.95f, y, z - 1.1f}, {x + 0.95f, y + 1.2f, z - 1.0f}, M_FURN, mahogany);
    }
    void sofa(float x, float y, float z, const V3& c) {
        box({x - 0.9f, y, z - 0.4f}, {x + 0.9f, y + 0.4f, z + 0.4f}, M_FURN, c);
        box({x - 0.9f, y + 0.4f, z - 0.4f}, {x + 0.9f, y + 0.95f, z - 0.2f}, M_FURN, c * 0.9f);
        box({x - 0.9f, y + 0.4f, z - 0.2f}, {x - 0.7f, y + 0.62f, z + 0.4f}, M_FURN, c * 0.9f);
        box({x + 0.7f, y + 0.4f, z - 0.2f}, {x + 0.9f, y + 0.62f, z + 0.4f}, M_FURN, c * 0.9f);
    }
    // Shelves run along z, back against a wall at x.
    void bookcase(float x, float y, float z, float len, float facing) {
        float xb = x + facing * 0.4f;
        float lo = std::min(x, xb), hi = std::max(x, xb);
        box({lo, y, z - len / 2}, {hi, y + 2.2f, z - len / 2 + 0.06f}, M_FURN, mahogany);
        box({lo, y, z + len / 2 - 0.06f}, {hi, y + 2.2f, z + len / 2}, M_FURN, mahogany);
        for (int s = 0; s < 4; s++) {
            float ys = y + s * 0.55f;
            box({lo, ys, z - len / 2 + 0.06f}, {hi, ys + 0.06f, z + len / 2 - 0.06f}, M_FURN, mahogany);
            float p = z - len / 2 + 0.08f;
            while (p < z + len / 2 - 0.3f) {
                float bw = rng.r(0.14f, 0.24f);
                V3 bc = V3(rng.r(0.1f, 0.5f), rng.r(0.08f, 0.3f), rng.r(0.06f, 0.3f));
                box({lo + 0.06f, ys + 0.06f, p}, {hi - 0.06f, ys + 0.06f + rng.r(0.3f, 0.44f), p + bw}, M_FURN, bc);
                p += bw + (rng.f() < 0.2f ? 0.2f : 0.005f);
            }
        }
        box({lo, y + 2.2f, z - len / 2}, {hi, y + 2.28f, z + len / 2}, M_FURN, mahogany);
    }
    void crate(float x, float y, float z, float s) {
        box({x - s, y, z - s}, {x + s, y + 2 * s, z + s}, M_FURN, {0.48f, 0.36f, 0.2f});
    }
    void painting(bool alongX, float fixed, float a, float y, float face) {
        V3 frame(0.62f, 0.46f, 0.16f), art(rng.r(0.15f, 0.6f), rng.r(0.15f, 0.5f), rng.r(0.15f, 0.5f));
        float d0 = std::min(fixed, fixed + face * 0.05f), d1 = std::max(fixed, fixed + face * 0.05f);
        float e0 = std::min(fixed + face * 0.05f, fixed + face * 0.07f), e1 = std::max(fixed + face * 0.05f, fixed + face * 0.07f);
        if (alongX) {
            box({a - 0.6f, y - 0.45f, d0}, {a + 0.6f, y + 0.45f, d1}, M_FURN, frame);
            box({a - 0.5f, y - 0.35f, e0}, {a + 0.5f, y + 0.35f, e1}, M_FURN, art);
        } else {
            box({d0, y - 0.45f, a - 0.6f}, {d1, y + 0.45f, a + 0.6f}, M_FURN, frame);
            box({e0, y - 0.35f, a - 0.5f}, {e1, y + 0.35f, a + 0.5f}, M_FURN, art);
        }
    }
    void chandelier(float x, float yTop, float z) {
        V3 gold(0.7f, 0.52f, 0.2f);
        box({x - 0.04f, yTop - 0.8f, z - 0.04f}, {x + 0.04f, yTop, z + 0.04f}, M_FURN, gold);
        box({x - 0.6f, yTop - 0.9f, z - 0.06f}, {x + 0.6f, yTop - 0.8f, z + 0.06f}, M_FURN, gold);
        box({x - 0.06f, yTop - 0.9f, z + 0.06f}, {x + 0.06f, yTop - 0.8f, z + 0.6f}, M_FURN, gold);
        box({x - 0.06f, yTop - 0.9f, z - 0.6f}, {x + 0.06f, yTop - 0.8f, z - 0.06f}, M_FURN, gold);
    }

    // Seven steps; the top one is at zTop and they descend towards +z. Rises almost a full storey from y.
    void stairs(float x0, float x1, float zTop, float y) {
        for (int s = 0; s < 7; s++)
            for (int h = 0; h <= s; h++)  // stacked blocks, so a hit takes out a chunk rather than a whole step
                for (int i = 0; i < 2; i++) {
                    float xm = (x0 + x1) / 2;
                    box({i ? xm : x0, y + 0.5f * h, zTop + 0.42f * (6 - s)}, {i ? x1 : xm, y + 0.5f * (h + 1), zTop + 0.42f * (7 - s)}, M_STAIR, oak);
                }
    }
    // The tower is a 3x3 grid of cells inside its walls. The stair winds round the outer eight: it starts
    // and ends each storey at the east cell (by the door), climbing one tread per cell.
    void towerStair(const Rect& r, float y) {
        const float cw = (r.x1 - r.x0 - 0.6f) / 3, cd = (r.z1 - r.z0 - 0.6f) / 3;
        const int ring[7][2] = {{2, 2}, {1, 2}, {0, 2}, {0, 1}, {0, 0}, {1, 0}, {2, 0}};
        const float rise = 3.7f / 8;
        for (int k = 0; k < 7; k++) {
            float x = r.x0 + 0.3f + cw * ring[k][0], z = r.z0 + 0.3f + cd * ring[k][1], t = y + rise * (k + 1);
            for (int i = 0; i < 4; i++) {
                float xa = x + (i & 1) * cw / 2, za = z + (i >> 1) * cd / 2;
                box({xa, std::max(y, t - 0.52f), za}, {xa + cw / 2, t, za + cd / 2}, M_STAIR, oak);
            }
        }
        // The floor above, left open over the upper treads for headroom.
        const float xs[] = {r.x0, r.x0 + 0.3f, r.x0 + 0.3f + cw, r.x0 + 0.3f + 2 * cw, r.x1 - 0.3f, r.x1};
        const float zs[] = {r.z0, r.z0 + 0.3f, r.z0 + 0.3f + cd, r.z0 + 0.3f + 2 * cd, r.z1 - 0.3f, r.z1};
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 5; j++) {
                bool open = false;
                for (int k = 2; k < 7; k++) open |= ring[k][0] == i - 1 && ring[k][1] == j - 1;
                if (!open) box({xs[i], y + 3.5f, zs[j]}, {xs[i + 1], y + 3.7f, zs[j + 1]}, M_FLOOR, {0.46f, 0.28f, 0.15f}, 3, plaster);
            }
    }

    void tree(float x, float z, float s) {
        V3 bark(0.24f, 0.17f, 0.11f), leaf(0.16f, 0.27f, 0.10f);
        float t = 0.22f * s, y = 0;
        for (int i = 0; i < 3; i++, y += 0.9f * s) box({x - t, y, z - t}, {x + t, y + 0.9f * s, z + t}, M_WOOD, bark);
        float wd[4] = {1.6f, 1.9f, 1.4f, 0.8f};
        for (int l = 0; l < 4; l++) {
            float h = 0.9f * s, r = wd[l] * s;
            for (int i = 0; i < 4; i++) {
                float ox = i & 1 ? 0 : -r, oz = i & 2 ? 0 : -r;
                float jx = rng.r(0.8f, 1.05f), jz = rng.r(0.8f, 1.05f);
                box({x + ox * jx, y, z + oz * jz}, {x + (i & 1 ? r * jx : 0), y + h, z + (i & 2 ? r * jz : 0)}, M_LEAF, leaf * rng.r(0.8f, 1.25f));
            }
            y += h;
        }
    }
    void palm(V3 p, float s, float most) {
        V3 lean(rng.r(-most, most), 0, rng.r(-most, most));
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
    void hedge(float x0, float x1, float z0, float z1) {
        bool ax = x1 - x0 > z1 - z0;
        auto c = cuts(ax ? x0 : z0, ax ? x1 : z1, 1.0f, 0);
        for (size_t i = 0; i + 1 < c.size(); i++) {
            V3 mn = ax ? V3(c[i], 0, z0) : V3(x0, 0, c[i]), mx = ax ? V3(c[i + 1], rng.r(0.75f, 0.9f), z1) : V3(x1, rng.r(0.75f, 0.9f), c[i + 1]);
            box(mn, mx, M_LEAF, V3(0.13f, 0.24f, 0.09f));
        }
    }

    // ---- turned and round shapes. Angles are measured from +z (the front) towards +x.
    int rbox(const V3& c, const V3& half, float yaw, Mat mat, const V3& col, int inFace = -1, const V3& inCol = V3(1)) {
        int id = w.addPiece(c, half, mat, jit(col), axisAngle({0, 1, 0}, yaw));
        w.P[id].innerFace = (int8_t)inFace;
        w.P[id].inner = rgb(inCol.x, inCol.y, inCol.z);
        return id;
    }
    // A boulder: a block lying at an odd angle.
    void rock(const V3& c, float s) {
        Q q = axisAngle({0, 1, 0}, rng.r(0, 3.14f)) * axisAngle({1, 0, 0}, rng.r(-0.5f, 0.5f)) * axisAngle({0, 0, 1}, rng.r(-0.5f, 0.5f));
        w.addPiece(c, {s, s * rng.r(0.5f, 0.75f), s * rng.r(0.65f, 1.0f)}, M_STONE, jit(stone * rng.r(0.6f, 0.95f)), q);
    }
    // A block of a ring: spans angles a0..a1 and radii ri..ri+t.
    int arc(const V3& c, float a0, float a1, float ri, float t, float h, Mat mat, const V3& col, bool lined = false, const V3& inCol = V3(1)) {
        float a = (a0 + a1) / 2, r = ri + t / 2;
        return rbox(c + V3(std::sin(a) * r, h / 2, std::cos(a) * r), {r * std::tan((a1 - a0) / 2), h / 2, t / 2}, a, mat, col, lined ? 5 : -1, inCol);
    }
    // One course of a round wall in n blocks. `gaps` are openings, in angles.
    std::vector<int> ring(const V3& c, float ri, float t, float h, int n, bool offset, Mat mat, const V3& col,
                          const std::vector<std::pair<float, float>>& gaps = {}, bool lined = false, const V3& inCol = V3(1)) {
        std::vector<int> ids;
        const float step = 6.2831853f / n;
        for (int i = 0; i < n; i++) {
            float a0 = (i - (offset ? 0.0f : 0.5f)) * step, a1 = a0 + step;
            for (auto [g0, g1] : gaps)
                for (float turn : {-6.2831853f, 0.0f, 6.2831853f}) {
                    if (g1 + turn <= a0 || g0 + turn >= a1) continue;
                    if (g0 + turn <= a0 + 0.01f) a0 = std::min(a1, g1 + turn);
                    else a1 = std::max(a0, g0 + turn);
                }
            if (a1 - a0 > 0.03f) ids.push_back(arc(c, a0, a1, ri, t, h, mat, col, lined, inCol));
        }
        return ids;
    }
    // A flight of steps along x, rising in direction dir from floor height y. Returns the x where it ends.
    float flight(float x, float dir, float z0, float z1, float y, int n, float rise, float run) {
        for (int k = 0; k < n; k++) {
            float xa = x + dir * run * k, xb = xa + dir * run, t = y + rise * (k + 1), zm = (z0 + z1) / 2;
            for (int i = 0; i < 2; i++)
                box({std::min(xa, xb), std::max(y, t - 0.6f), i ? zm : z0}, {std::max(xa, xb), t, i ? z1 : zm}, M_STAIR, oak);
        }
        return x + dir * run * n;
    }
    // Hangs from `top`, 1.2 m tall, with room for a small chest inside.
    void bell(const V3& top, const std::string& name) {
        V3 bronze(0.66f, 0.46f, 0.20f);
        std::vector<int> ids;
        ids.push_back(box(top + V3(-0.1f, -0.2f, -0.1f), top + V3(0.1f, 0, 0.1f), M_BELL, bronze));
        ids.push_back(box(top + V3(-0.2f, -0.36f, -0.2f), top + V3(0.2f, -0.2f, 0.2f), M_BELL, bronze));
        auto course = [&](float y, float h, float ri, float t) { for (int id : ring(top + V3(0, y, 0), ri, t, h, 8, false, M_BELL, bronze)) ids.push_back(id); };
        course(-0.36f, 0.16f, 0.2f, 0.29f);
        course(-0.66f, 0.30f, 0.39f, 0.10f);
        course(-0.96f, 0.30f, 0.44f, 0.10f);
        course(-1.18f, 0.22f, 0.51f, 0.13f);
        chest(top + V3(0, -0.86f, 0), name, 0.26f, 0.5f);
        w.addBell(ids, m.spots.back().chest);
    }
};
