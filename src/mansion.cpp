#include "mansion.h"

// Layout (metres, +z is the front):
//   centre block x[-8,8]  z[-5,5]      wings x[-15,-8] and x[8,15], z[-7,9]
//   tower        x[-19,-15] z[-7,-3]   portico x[-4,4] z[5,8.5]
// Levels: foundation 0-1, slab 1-1.2, walls 1.2-4.7, slab 4.7-4.9, walls 4.9-8.4, slab 8.4-8.6, roof above.

namespace {

enum { HOLE, WINDOW, DOOR };
struct Open { float a0, a1, y0, y1; int kind; };

const float L1 = 1.2f, L2 = 4.9f, L3 = 8.6f;

uint32_t rgb(float r, float g, float b) {
    auto q = [](float v) { return (uint32_t)(clampf(v, 0, 1) * 255 + 0.5f); };
    return q(r) | q(g) << 8 | q(b) << 16 | 0xff000000u;
}

struct Gen {
    World& w;
    Mansion& m;
    Rng rng;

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
    void chest(const V3& base, const std::string& name) {
        Spot s;
        s.name = name;
        const float h = 0.36f, t = 0.07f, H = 0.7f;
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
    void hedge(float x0, float x1, float z0, float z1) {
        bool ax = x1 - x0 > z1 - z0;
        auto c = cuts(ax ? x0 : z0, ax ? x1 : z1, 1.0f, 0);
        for (size_t i = 0; i + 1 < c.size(); i++) {
            V3 mn = ax ? V3(c[i], 0, z0) : V3(x0, 0, c[i]), mx = ax ? V3(c[i + 1], rng.r(0.75f, 0.9f), z1) : V3(x1, rng.r(0.75f, 0.9f), c[i + 1]);
            box(mn, mx, M_LEAF, V3(0.13f, 0.24f, 0.09f));
        }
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

        // ---- garden
        hedge(-7.4f, -4.6f, 9.2f, 9.8f);
        hedge(4.6f, 7.4f, 9.2f, 9.8f);
        for (float x : {-15.0f, 10.0f}) hedge(x, x + 5, 10.2f, 10.8f);
        const V3 trees[] = {{-24, 0, 6}, {-27, 0, -8}, {-22, 0, -17}, {-8, 0, -20}, {5, 0, -18}, {17, 0, -19}, {26, 0, -9}, {24, 0, 4}, {29, 0, 15}, {-30, 0, 18}};
        for (const V3& t : trees) tree(t.x + rng.r(-1.5f, 1.5f), t.z + rng.r(-1.5f, 1.5f), rng.r(1.0f, 1.5f));
    }
};

}  // namespace

void buildMansion(World& w, Mansion& m, uint32_t seed, int orbs) {
    w.clear();
    m = Mansion();
    Gen g{w, m, Rng(seed)};
    g.build();
    w.removeOverlaps(M_ROOF, 0.14f);
    w.finishBuild();

    // Shuffle the hiding places and fill the first few.
    std::vector<int> o;
    for (int i = 0; i < (int)m.spots.size(); i++) o.push_back(i);
    for (int i = (int)o.size() - 1; i > 0; i--) std::swap(o[i], o[g.rng.i(i + 1)]);
    for (int i = 0; i < orbs && i < (int)o.size(); i++) m.spots[o[i]].orb = true;
}
