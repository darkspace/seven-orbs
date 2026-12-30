#include "physics.h"
#include <chrono>
#include <queue>

const MatInfo kMat[M_COUNT] = {
    /* BRICK   */ {1700, 4200, 9, 2.0f, true, 0.65f, 0.85f},
    /* STONE   */ {2100, 7500, 12, 2.0f, true, 0.70f, 0.95f},
    /* PLASTER */ {900, 2200, 6, 2.0f, true, 0.60f, 0.35f},
    /* WOOD    */ {650, 2600, 6, 3.0f, true, 0.55f, 0.70f},
    /* FLOOR   */ {750, 3000, 6, 3.5f, true, 0.55f, 0.75f},
    /* ROOF    */ {900, 1500, 5, 2.5f, true, 0.55f, 0.30f},
    /* GLASS   */ {900, 60, 0, 1.0f, false, 0.4f, 0.00f},
    /* FURN    */ {450, 700, 3, 2.0f, false, 0.5f, 0.50f},
    /* COLUMN  */ {1900, 6000, 10, 2.0f, true, 0.65f, 0.95f},
    /* CHEST   */ {500, 900, 3, 2.0f, false, 0.5f, 0.50f},
    /* LEAF    */ {60, 150, 1, 4.0f, true, 0.8f, 0.40f},
    /* IRON    */ {7800, 1e9f, 99, 0.0f, false, 0.4f, 1.00f},
    /* STAIR   */ {650, 30000, 14, 2.5f, false, 0.6f, 0.80f},  // balls chip it, shells still break it
    /* BELL    */ {4000, 30000, 20, 1.0f, false, 0.4f, 1.00f},  // see Bell for how it breaks
    /* SAIL    */ {90, 150, 1, 6.0f, false, 0.8f, 0.60f},
    /* CAR     */ {700, 1500, 5, 2.0f, false, 0.4f, 0.55f},
    /* RUBBER  */ {600, 1500, 5, 1.0f, false, 0.9f, 0.90f},
    /* STEEL   */ {2600, 5000, 8, 5.0f, true, 0.4f, 0.90f},  // painted ironwork, partly hollow
    /* WATER   */ {100, 1e9f, 0, 3.0f, false, 0.4f, 0.00f},
};

// How hard the cannon hits: the weight of a ball, what it knocks loose, how fast rubble flies and the size
// of a shell's blast. 1 = the original cannon. Aim and flight are not affected.
static const float IMPACT = 0.3f;

static const float GRAV = 9.81f;
static const float SHRINK = 0.01f;  // collision boxes are slightly smaller than drawn, so freed neighbours don't jam

static double nowMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

World::World() { clear(); }

void World::clear() {
    land = Terrain();
    reserve = 4.5f;
    P.clear(); edges.clear(); events.clear(); bells.clear(); freeBodies.clear(); freePieces.clear(); active.clear();
    B.assign(1, Body());  // body 0 = the standing structure
    grid.assign(GX * GY * GZ, {});
    dynHead.assign(GX * GY * GZ, -1);
    dynTouched.clear(); dynNodes.clear();
    stamp.clear(); stampId = 0;
    cacheOld.clear(); cacheNew.clear(); table.clear();
    hitJ.clear(); hitList.clear();
    dirty = false; structWait = 0; origPieces = 0;
    basins.clear();
    brittle = 0;
}

// ---------------------------------------------------------------- pieces and grid

void World::refresh(Piece& p) {
    if (p.sphere) {
        p.mn = p.pos - V3(p.half.x);
        p.mx = p.pos + V3(p.half.x);
        return;
    }
    p.R = toM3(p.rot);
    V3 e;
    for (int i = 0; i < 3; i++)
        e[i] = std::fabs(p.R.c[0][i]) * p.half.x + std::fabs(p.R.c[1][i]) * p.half.y + std::fabs(p.R.c[2][i]) * p.half.z;
    p.mn = p.pos - e;
    p.mx = p.pos + e;
}

int World::addPiece(const V3& c, const V3& half, Mat m, uint32_t color, const Q& q) {
    int id;
    if (!freePieces.empty()) { id = freePieces.back(); freePieces.pop_back(); P[id] = Piece(); }
    else { id = (int)P.size(); P.emplace_back(); stamp.push_back(0); hitJ.push_back(0); }
    Piece& p = P[id];
    p.pos = p.rest = c;
    p.half = half;
    p.rot = q;
    p.mat = m;
    p.color = color;
    p.mass = 8 * half.x * half.y * half.z * kMat[m].density;
    p.seed = rng.f();
    refresh(p);
    return id;
}

void World::gridInsert(int id) {
    Piece& p = P[id];
    if (p.inGrid) return;
    p.inGrid = true;
    for (int y = cy(p.mn.y); y <= cy(p.mx.y); y++)
        for (int z = cz(p.mn.z); z <= cz(p.mx.z); z++)
            for (int x = cx(p.mn.x); x <= cx(p.mx.x); x++) grid[cell(x, y, z)].push_back(id);
}
void World::gridRemove(int id) {
    Piece& p = P[id];
    if (!p.inGrid) return;
    p.inGrid = false;
    for (int y = cy(p.mn.y); y <= cy(p.mx.y); y++)
        for (int z = cz(p.mn.z); z <= cz(p.mx.z); z++)
            for (int x = cx(p.mn.x); x <= cx(p.mx.x); x++) {
                auto& g = grid[cell(x, y, z)];
                for (size_t i = 0; i < g.size(); i++)
                    if (g[i] == id) { g[i] = g.back(); g.pop_back(); break; }
            }
}
template <class F> void World::queryGrid(const V3& mn, const V3& mx, F f) {
    int st = ++stampId;
    for (int y = cy(mn.y); y <= cy(mx.y); y++)
        for (int z = cz(mn.z); z <= cz(mx.z); z++)
            for (int x = cx(mn.x); x <= cx(mx.x); x++)
                for (int id : grid[cell(x, y, z)]) {
                    if (stamp[id] == st) continue;
                    stamp[id] = st;
                    const Piece& p = P[id];
                    if (p.mn.x > mx.x || p.mx.x < mn.x || p.mn.y > mx.y || p.mx.y < mn.y || p.mn.z > mx.z || p.mx.z < mn.z) continue;
                    f(id);
                }
}

// ---------------------------------------------------------------- bodies

int World::allocBody() {
    if (!freeBodies.empty()) { int i = freeBodies.back(); freeBodies.pop_back(); return i; }
    B.emplace_back();
    return (int)B.size() - 1;
}

void World::updateBodyPieces(Body& b) {
    M3 R = toM3(b.rot);
    b.invIw = mul(mul(R, b.invI), transpose(R));
    for (int id : b.pieces) {
        Piece& p = P[id];
        p.pos = b.pos + R * p.lp;
        p.rot = b.rot * p.lq;
        refresh(p);
    }
}

int World::makeBody(const std::vector<int>& ids, const V3& v, const V3& w) {
    int bi = allocBody();
    Body& b = B[bi];
    b = Body();
    b.alive = true;
    b.pieces = ids;
    float m = 0;
    V3 com;
    for (int id : ids) { m += P[id].mass; com += P[id].pos * P[id].mass; }
    com = com / m;
    b.pos = b.wakePos = com;
    b.mass = m;
    b.invM = 1 / m;
    M3 I = {{V3(), V3(), V3()}};
    for (int id : ids) {
        Piece& p = P[id];
        p.body = bi;
        p.lp = p.pos - com;
        p.lq = p.rot;
        b.radius = std::max(b.radius, len(p.lp) + len(p.half));
        float d2 = len2(p.lp);
        V3 loc;
        if (p.sphere) loc = V3(0.4f * p.mass * p.half.x * p.half.x);
        else {
            V3 h2 = p.half * p.half;
            loc = V3(h2.y + h2.z, h2.x + h2.z, h2.x + h2.y) * (p.mass / 3);
        }
        for (int c = 0; c < 3; c++)
            for (int r = 0; r < 3; r++) {
                float s = 0;
                if (p.sphere) s = r == c ? loc.x : 0;
                else for (int k = 0; k < 3; k++) s += p.R.c[k][r] * loc[k] * p.R.c[k][c];
                s += p.mass * ((r == c ? d2 : 0) - p.lp[r] * p.lp[c]);
                I.c[c][r] += s;
            }
    }
    // A small floor on inertia keeps thin slivers from spinning wildly.
    for (int k = 0; k < 3; k++) I.c[k][k] += m * 0.004f;
    b.invI = b.invIw = inverse(I);
    b.v = v;
    b.w = w;
    active.push_back(bi);
    return bi;
}

void World::killPiece(int id) {
    Piece& p = P[id];
    if (p.body < 0) return;
    gridRemove(id);
    p.body = -1;
    if (id >= origPieces && origPieces > 0) freePieces.push_back(id);
}
void World::killBody(int bi) {
    Body& b = B[bi];
    if (!b.alive) return;
    b.alive = false;
    for (int id : b.pieces) if (P[id].body == bi) killPiece(id);
    b.pieces.clear();
    freeBodies.push_back(bi);
}
void World::wake(int bi) {
    Body& b = B[bi];
    if (!b.alive || !b.asleep) return;
    b.asleep = false;
    b.sleepT = 0;
    b.moved = false;
    b.wakePos = b.pos;
    for (int id : b.pieces) gridRemove(id);
    active.push_back(bi);
}
void World::sleep(int bi) {
    Body& b = B[bi];
    b.asleep = true;
    b.v = b.w = V3();
    for (int id : b.pieces) gridInsert(id);
}
void World::wakeRegion(const V3& mn, const V3& mx) {
    std::vector<int> l;
    queryGrid(mn, mx, [&](int id) { if (P[id].body > 0) l.push_back(P[id].body); });
    for (int bi : l) wake(bi);
}

void World::release(int id) {
    Piece& p = P[id];
    gridRemove(id);
    dirty = true;
    wakeRegion(p.mn - V3(0.06f), p.mx + V3(0.06f));
}
void World::detach(int id, const V3& v, const V3& w) {
    if (P[id].body != 0 || shielded(id)) return;
    release(id);
    if (P[id].mat == M_GLASS) { shatter(id, v, 1); return; }
    makeBody({id}, v, w);
}

// Break one piece into smaller boxes. Works on attached pieces and on single-piece bodies.
void World::shatter(int id, const V3& v, float spread) {
    if (P[id].body < 0 || isBell(id) || shielded(id)) return;
    if (P[id].body == 0) release(id);
    else {
        int bi = P[id].body;
        if (B[bi].pieces.size() != 1) return;
        B[bi].pieces.clear();
        B[bi].alive = false;
        B[bi].asleep = false;
        gridRemove(id);
        freeBodies.push_back(bi);
        active.erase(std::remove(active.begin(), active.end(), bi), active.end());
    }
    Piece src = P[id];
    P[id].body = -1;
    if (id >= origPieces) freePieces.push_back(id);
    if (src.mat == M_WATER) { events.push_back({EV_SPLASH, src.pos, 1500, src.mat, v}); return; }
    if (src.mat == M_GLASS) { events.push_back({EV_GLASS, src.pos, len(src.half), src.mat, v}); return; }
    events.push_back({EV_BREAK, src.pos, src.mass, src.mat, v});
    if (src.mat == M_LEAF) return;

    int n[3];
    for (int k = 0; k < 3; k++) n[k] = src.half[k] > 0.8f ? 3 : src.half[k] > 0.18f ? 2 : 1;
    if (n[0] * n[1] * n[2] == 1) return;
    // Uneven cuts look less like a neat grid.
    float cut[3][4];
    for (int k = 0; k < 3; k++) {
        cut[k][0] = -src.half[k];
        for (int i = 1; i < n[k]; i++) cut[k][i] = -src.half[k] + 2 * src.half[k] * (i + rng.r(-0.18f, 0.18f)) / n[k];
        cut[k][n[k]] = src.half[k];
    }
    for (int x = 0; x < n[0]; x++) for (int y = 0; y < n[1]; y++) for (int z = 0; z < n[2]; z++) {
        V3 a(cut[0][x], cut[1][y], cut[2][z]), b(cut[0][x + 1], cut[1][y + 1], cut[2][z + 1]);
        V3 lc = (a + b) * 0.5f;
        int f = addPiece(src.pos + src.R * lc, (b - a) * 0.5f, src.mat, src.color, src.rot);
        Piece& p = P[f];
        p.rest = src.rest + lc;
        p.inner = src.inner;
        p.innerFace = src.innerFace;
        p.seed = src.seed;
        p.frag = true;
        p.life = active.size() > 900 ? rng.r(3, 7) : rng.r(8, 16);
        V3 out = src.R * lc;
        makeBody({f}, v * rng.r(0.6f, 1.1f) + norm(out) * (spread * rng.r(0.4f, 1.4f)) + rng.dir() * (0.6f * spread), rng.dir() * (2.5f * spread));
    }
}

bool World::crack(int id, int blows) {
    Piece& p = P[id];
    if (p.hold <= blows) { p.hold = 0; return true; }
    p.hold = (int8_t)(p.hold - blows);
    p.cracks = (int8_t)(p.cracks + blows);
    events.push_back({EV_THUD, p.pos, 5000, p.mat, V3()});
    return false;
}

void World::clusterize(std::vector<int>& ids, int minSize, int maxSize, const V3& v, const V3& w, const V3& about) {
    // Group touching pieces into chunks with a randomised flood fill that follows strong bonds:
    // stone and brick come away in slabs, plaster and roof tiles crumble.
    int st = ++stampId;
    for (int id : ids) stamp[id] = st;  // stamp == st : still ungrouped
    std::vector<int> group;
    for (int seed : ids) {
        if (stamp[seed] != st) continue;
        float bond = kMat[P[seed].mat].bond;
        int lo = std::max(1, (int)(minSize * 1.2f * bond)), hi = std::max(lo, (int)std::lround(maxSize * 1.2f * bond));
        int want = lo + (hi > lo ? rng.i(hi - lo + 1) : 0);
        group.assign(1, seed);
        stamp[seed] = 0;
        if (isBell(seed)) {  // a bell always stays whole
            for (int q : bells[P[seed].bell].pieces) if (stamp[q] == st) { stamp[q] = 0; group.push_back(q); }
            want = 0;
        }
        for (size_t h = 0; h < group.size() && (int)group.size() < want; h++) {
            const Piece& p = P[group[h]];
            if (!kMat[p.mat].structural && maxSize > 6) continue;
            for (int e = 0; e < p.adjCount && (int)group.size() < want; e++) {
                int q = edges[p.adjStart + e].to;
                if (stamp[q] != st || P[q].mat == M_GLASS || isBell(q)) continue;
                if (rng.f() > std::min(kMat[p.mat].bond, kMat[P[q].mat].bond)) continue;
                stamp[q] = 0;
                group.push_back(q);
            }
        }
        V3 c;
        for (int id : group) c += P[id].pos;
        c = c / (float)group.size();
        makeBody(group, v + cross(w, c - about), w);
    }
}

void World::splitBody(int bi, int maxSize) {
    Body old = B[bi];
    if (!old.alive || old.pieces.size() < 2) return;
    B[bi].pieces.clear();
    B[bi].alive = false;
    B[bi].asleep = false;
    active.erase(std::remove(active.begin(), active.end(), bi), active.end());
    freeBodies.push_back(bi);
    for (int id : old.pieces) gridRemove(id);
    clusterize(old.pieces, std::max(1, maxSize / 2), maxSize, old.v, old.w, old.pos);
}

// ---------------------------------------------------------------- narrow phase

int World::boxBox(const V3& ca, const M3& A, const V3& ha, const V3& cb, const M3& Bm, const V3& hb, float margin, Manifold& m) {
    m.count = 0;
    V3 d = cb - ca;
    float Cm[3][3], AC[3][3], t[3], tb[3];
    for (int i = 0; i < 3; i++) {
        t[i] = dot(d, A.c[i]);
        tb[i] = dot(d, Bm.c[i]);
        for (int j = 0; j < 3; j++) { Cm[i][j] = dot(A.c[i], Bm.c[j]); AC[i][j] = std::fabs(Cm[i][j]) + 1e-5f; }
    }
    float sA = -1e9f, sB = -1e9f, sE = -1e9f;
    int iA = 0, iB = 0, eI = -1, eJ = -1;
    for (int i = 0; i < 3; i++) {
        float s = std::fabs(t[i]) - (ha[i] + AC[i][0] * hb.x + AC[i][1] * hb.y + AC[i][2] * hb.z);
        if (s > margin) return 0;
        if (s > sA) { sA = s; iA = i; }
    }
    for (int j = 0; j < 3; j++) {
        float s = std::fabs(tb[j]) - (hb[j] + AC[0][j] * ha.x + AC[1][j] * ha.y + AC[2][j] * ha.z);
        if (s > margin) return 0;
        if (s > sB) { sB = s; iB = j; }
    }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
        float l2 = 1 - Cm[i][j] * Cm[i][j];
        if (l2 < 0.01f) continue;
        int i1 = (i + 1) % 3, i2 = (i + 2) % 3, j1 = (j + 1) % 3, j2 = (j + 2) % 3;
        float dist = std::fabs(t[i2] * Cm[i1][j] - t[i1] * Cm[i2][j]);
        float ra = ha[i1] * AC[i2][j] + ha[i2] * AC[i1][j];
        float rb = hb[j1] * AC[i][j2] + hb[j2] * AC[i][j1];
        float s = (dist - ra - rb) / std::sqrt(l2);
        if (s > margin) return 0;
        if (s > sE) { sE = s; eI = i; eJ = j; }
    }

    if (eI >= 0 && sE > std::max(sA, sB) + 0.01f) {
        V3 n = norm(cross(A.c[eI], Bm.c[eJ]));
        if (dot(n, d) < 0) n = -n;
        V3 pa = ca, pb = cb;
        for (int k = 0; k < 3; k++) {
            if (k != eI) pa += A.c[k] * (dot(n, A.c[k]) > 0 ? ha[k] : -ha[k]);
            if (k != eJ) pb -= Bm.c[k] * (dot(n, Bm.c[k]) > 0 ? hb[k] : -hb[k]);
        }
        V3 u = A.c[eI], v = Bm.c[eJ], r = pb - pa;
        float uv = dot(u, v), den = 1 - uv * uv, q1 = dot(u, r), q2 = -dot(v, r);
        float al = clampf((q1 + uv * q2) / den, -ha[eI], ha[eI]);
        float be = clampf((uv * q1 + q2) / den, -hb[eJ], hb[eJ]);
        m.n = n;
        m.count = 1;
        m.pt[0] = {(pa + u * al + pb + v * be) * 0.5f, sE};
        return 1;
    }

    bool refB = sB > sA + 0.005f;
    const V3 &cr = refB ? cb : ca, &ci = refB ? ca : cb, &hr = refB ? hb : ha, &hi = refB ? ha : hb;
    const M3 &Rr = refB ? Bm : A, &Ri = refB ? A : Bm;
    int ax = refB ? iB : iA;
    float sg = dot(ci - cr, Rr.c[ax]) > 0 ? 1.0f : -1.0f;
    V3 nr = Rr.c[ax] * sg;
    int k = 0;
    float best = -1;
    for (int i = 0; i < 3; i++) { float a = std::fabs(dot(nr, Ri.c[i])); if (a > best) { best = a; k = i; } }
    float si = dot(nr, Ri.c[k]) > 0 ? -1.0f : 1.0f;
    int k1 = (k + 1) % 3, k2 = (k + 2) % 3;
    V3 fc = ci + Ri.c[k] * (si * hi[k]), e1 = Ri.c[k1] * hi[k1], e2 = Ri.c[k2] * hi[k2];
    V3 buf[2][16];
    int n = 4, cur = 0;
    buf[0][0] = fc + e1 + e2; buf[0][1] = fc - e1 + e2; buf[0][2] = fc - e1 - e2; buf[0][3] = fc + e1 - e2;
    for (int s = 1; s <= 2; s++) {
        int a = (ax + s) % 3;
        for (float dir : {1.0f, -1.0f}) {
            V3 pn = Rr.c[a] * dir;
            float pd = dot(pn, cr) + hr[a];
            V3* in = buf[cur]; V3* out = buf[cur ^ 1];
            int o = 0;
            for (int i = 0; i < n; i++) {
                const V3 &p = in[i], &q = in[(i + 1) % n];
                float dp = dot(pn, p) - pd, dq = dot(pn, q) - pd;
                if (dp <= 0) out[o++] = p;
                if ((dp < 0 && dq > 0) || (dp > 0 && dq < 0)) out[o++] = p + (q - p) * (dp / (dp - dq));
                if (o > 14) break;
            }
            n = o;
            cur ^= 1;
            if (!n) return 0;
        }
    }
    CP tmp[16];
    int c = 0;
    float pd = dot(nr, cr) + hr[ax];
    for (int i = 0; i < n; i++) {
        float s = dot(nr, buf[cur][i]) - pd;
        if (s <= margin) tmp[c++] = {buf[cur][i] - nr * (s * 0.5f), s};
    }
    m.n = refB ? -nr : nr;
    if (c <= 4) { for (int i = 0; i < c; i++) m.pt[i] = tmp[i]; m.count = c; return c; }
    // Keep the 4 points that best cover the contact area.
    int i0 = 0, i1 = 0, i2 = 0, i3 = 0;
    for (int i = 1; i < c; i++) if (tmp[i].sep < tmp[i0].sep) i0 = i;
    float bd = -1;
    for (int i = 0; i < c; i++) { float v = len2(tmp[i].p - tmp[i0].p); if (v > bd) { bd = v; i1 = i; } }
    float mxA = 0, mnA = 0;
    i2 = i3 = i0;
    for (int i = 0; i < c; i++) {
        float v = dot(nr, cross(tmp[i1].p - tmp[i0].p, tmp[i].p - tmp[i0].p));
        if (v > mxA) { mxA = v; i2 = i; }
        if (v < mnA) { mnA = v; i3 = i; }
    }
    m.pt[m.count++] = tmp[i0];
    if (i1 != i0) m.pt[m.count++] = tmp[i1];
    if (i2 != i0 && i2 != i1) m.pt[m.count++] = tmp[i2];
    if (i3 != i0 && i3 != i1) m.pt[m.count++] = tmp[i3];
    return m.count;
}

static bool sphereBox(const V3& c, float r, const Piece& b, V3& n, float& sep, V3& pt) {
    V3 l = b.R.tmul(c - b.pos), q;
    bool inside = true;
    for (int i = 0; i < 3; i++) { q[i] = clampf(l[i], -b.half[i], b.half[i]); if (q[i] != l[i]) inside = false; }
    if (!inside) {
        V3 d = l - q;
        float dl = len(d);
        if (dl > r) return false;
        n = b.R * (d / dl);
        sep = dl - r;
    } else {
        int k = 0;
        float bd = 1e9f;
        for (int i = 0; i < 3; i++) { float e = b.half[i] - std::fabs(l[i]); if (e < bd) { bd = e; k = i; } }
        n = b.R.c[k] * (l[k] > 0 ? 1.0f : -1.0f);
        sep = -bd - r;
    }
    pt = b.pos + b.R * q;
    return true;  // n points from the box to the sphere
}

int World::collide(const Piece& a, const Piece& b, float margin, Manifold& m) const {
    m.count = 0;
    if (!a.sphere && !b.sphere) return boxBox(a.pos, a.R, a.half - V3(SHRINK), b.pos, b.R, b.half - V3(SHRINK), margin, m);
    if (a.sphere && b.sphere) {
        V3 d = b.pos - a.pos;
        float l = len(d), s = l - a.half.x - b.half.x;
        if (s > margin) return 0;
        m.n = l > 1e-6f ? d / l : V3(0, 1, 0);
        m.pt[0] = {a.pos + m.n * a.half.x, s};
        return m.count = 1;
    }
    const Piece &s = a.sphere ? a : b, &x = a.sphere ? b : a;
    V3 n, pt;
    float sep;
    if (!sphereBox(s.pos, s.half.x + margin, x, n, sep, pt)) return 0;
    m.n = a.sphere ? -n : n;
    m.pt[0] = {pt, sep + margin};
    return m.count = 1;
}

// ---------------------------------------------------------------- structure

void World::removeOverlaps(Mat victim, float depth) {
    for (int i = 0; i < (int)P.size(); i++) if (P[i].body == 0) gridInsert(i);
    std::vector<int> kill;
    for (int i = 0; i < (int)P.size(); i++) {
        if (P[i].mat != victim || P[i].body != 0) continue;
        bool bad = false;
        queryGrid(P[i].mn, P[i].mx, [&](int j) {
            if (bad || j == i || P[j].mat == victim) return;
            Manifold m;
            if (!boxBox(P[i].pos, P[i].R, P[i].half, P[j].pos, P[j].R, P[j].half, 0, m)) return;
            for (int k = 0; k < m.count; k++) if (m.pt[k].sep < -depth) bad = true;
        });
        if (bad) kill.push_back(i);
    }
    for (int i : kill) { gridRemove(i); P[i].body = -1; }
}

void World::finishBuild() {
    origPieces = (int)P.size();
    for (Piece& p : P) if (p.mat == M_FLOOR) p.hold = FLOOR_HOLD;
    for (int i = 0; i < origPieces; i++) if (P[i].body == 0) gridInsert(i);
    edges.clear();
    const float M = 0.03f;
    for (int i = 0; i < origPieces; i++) {
        Piece& p = P[i];
        p.adjStart = (int)edges.size();
        if (p.body != 0) continue;
        queryGrid(p.mn - V3(M), p.mx + V3(M), [&](int j) {
            if (j == i) return;
            const Piece& q = P[j];
            Manifold m;
            if (!boxBox(p.pos, p.R, p.half, q.pos, q.R, q.half, M, m)) return;
            bool aligned = std::fabs(p.rot.w) > 0.9999f && std::fabs(q.rot.w) > 0.9999f;
            if (aligned) {  // ignore pieces that only touch along an edge or corner
                int thin = 0;
                for (int k = 0; k < 3; k++) if (std::min(p.mx[k], q.mx[k]) - std::max(p.mn[k], q.mn[k]) < 0.035f) thin++;
                if (thin > 1) return;
            }
            V3 d = q.pos - p.pos;
            Edge e;
            e.to = j;
            e.dir = m.n.y < -0.7f ? -1 : m.n.y > 0.7f ? 1 : 0;
            e.w = e.dir < 0 ? 0.02f : e.dir > 0 ? 1.2f * len(d) : std::max(0.1f, len(d));
            // glass and furniture never hold up the building
            if (!kMat[q.mat].structural && kMat[p.mat].structural) e.w = -1;
            edges.push_back(e);
        });
        p.adjCount = (int)edges.size() - p.adjStart;
    }
    solveStructure(true);
    for (int i = 0; i < origPieces; i++) if (P[i].mat == M_WATER) gridRemove(i);
    dirty = false;
}

void World::solveStructure(bool calibrate) {
    double t0 = nowMs();
    int n = origPieces;
    static std::vector<float> cost, load;
    static std::vector<int> order;
    cost.assign(n, 1e9f);
    load.assign(n, 0);
    order.clear();
    using QN = std::pair<float, int>;
    std::priority_queue<QN, std::vector<QN>, std::greater<QN>> pq;
    int attachedCount = 0;
    for (const Basin& b : basins) {  // drain the broken ones
        bool holds = true;
        for (int i : b.rim) holds &= P[i].body == 0;
        for (size_t k = 0; k < b.water.size() && !holds; k++) if (P[b.water[k]].body == 0) shatter(b.water[k], V3(), 0);
    }
    for (int i = 0; i < n; i++) {
        if (P[i].body != 0) continue;
        attachedCount++;
        if (P[i].mn.y < 0.05f + (P[i].mn.y < Terrain::TOP ? land.height(P[i].pos.x, P[i].pos.z) : 0)) { cost[i] = 0; pq.push({0, i}); }
    }
    // Cheapest path to the ground: straight down is nearly free, sideways costs its length.
    while (!pq.empty()) {
        auto [c, i] = pq.top();
        pq.pop();
        if (c > cost[i]) continue;
        order.push_back(i);
        const Piece& p = P[i];
        for (int e = 0; e < p.adjCount; e++) {
            const Edge& f = edges[p.adjStart + e];
            Piece& q = P[f.to];
            if (q.body != 0) continue;
            if (!kMat[p.mat].structural && kMat[q.mat].structural) continue;
            float w = f.dir > 0 ? 0.02f : f.dir < 0 ? 1.2f * len(q.pos - p.pos) : f.w > 0 ? f.w : std::max(0.1f, len(q.pos - p.pos));
            float nc = c + w;
            if (!calibrate && nc > q.limit) continue;
            if (nc < cost[f.to] - 1e-5f) { cost[f.to] = nc; pq.push({nc, f.to}); }
        }
    }
    // Pass weight down that same graph, from the least supported pieces to the ground.
    for (int k = (int)order.size() - 1; k >= 0; k--) {
        int i = order[k];
        const Piece& p = P[i];
        load[i] += p.mass;
        if (cost[i] <= 0) continue;
        float sum = 0;
        for (int pass = 0; pass < 2; pass++)
            for (int e = 0; e < p.adjCount; e++) {
                const Edge& f = edges[p.adjStart + e];
                if (f.w < 0 || P[f.to].body != 0 || cost[f.to] >= cost[i]) continue;
                float slack = cost[f.to] + f.w - cost[i];
                if (slack > 0.5f) continue;
                float w = 1 / (0.1f + std::max(0.0f, slack));
                if (pass == 0) sum += w;
                else load[f.to] += load[i] * w / sum;
            }
    }
    if (calibrate) {
        unsupportedAtBuild = 0;
        for (int i = 0; i < n; i++) {
            Piece& p = P[i];
            if (p.body != 0) continue;
            if (cost[i] > 1e8f) { unsupportedAtBuild++; continue; }
            p.limit = std::max(kMat[p.mat].span, cost[i] * 1.3f + 0.6f);
            p.cap = std::max(p.mass * 18, load[i] * reserve);
            if (p.hold > 0) { p.limit = std::max(8.0f, p.limit * 2); p.cap *= 4; }  // floors stay up while anything near still holds them
        }
        stats.attached = attachedCount;
        return;
    }
    std::vector<int> fall, crush;
    for (int i = 0; i < n; i++) {
        if (P[i].body != 0) continue;
        if (cost[i] > 1e8f) fall.push_back(i);
        else if (load[i] > P[i].cap && !shielded(i)) crush.push_back(i);
    }
    // Overloaded pieces fail a few at a time so a collapse spreads rather than happening at once.
    std::sort(crush.begin(), crush.end(), [&](int a, int b) { return load[a] / P[a].cap > load[b] / P[b].cap; });
    if (crush.size() > 10) crush.resize(10);
    for (int i : crush) shatter(i, V3(), 1.2f);
    if (!fall.empty()) {
        V3 c;
        for (int i : fall) { release(i); c += P[i].pos; }
        std::vector<int> solid;
        for (int i : fall) {
            if (P[i].mat == M_GLASS) { P[i].body = -1; events.push_back({EV_GLASS, P[i].pos, len(P[i].half), M_GLASS, V3()}); }
            else if (P[i].mat == M_WATER) { P[i].body = -1; events.push_back({EV_SPLASH, P[i].pos, 1500, M_WATER, V3()}); }
            else solid.push_back(i);
        }
        clusterize(solid, 3, 14, V3(), V3(), V3());
        if (fall.size() > 12) events.push_back({EV_COLLAPSE, c / (float)fall.size(), (float)fall.size(), M_BRICK, V3()});
    }
    stats.attached = attachedCount - (int)fall.size() - (int)crush.size();
    dirty = !fall.empty() || !crush.empty();
    stats.msStruct = nowMs() - t0;
}

// ---------------------------------------------------------------- bells

void World::addBell(const std::vector<int>& metal, const std::vector<int>& inside) {
    int8_t k = (int8_t)bells.size();
    bells.push_back({metal});
    for (int id : metal) P[id].bell = k;
    for (int id : inside) P[id].bell = k;
}

// The grid only holds pieces that are standing or at rest, so a bell on the move has to be looked at separately.
template <class F> void World::movingBells(F f) {
    for (const Bell& b : bells)
        if (b.hits > 0 && !P[b.pieces[0]].inGrid) for (int id : b.pieces) f(id);
}

void World::strikeBell(int k, int damage, const V3& at) {
    Bell& bell = bells[k];
    if (bell.quiet > 0 || bell.hits <= 0) return;
    bell.quiet = 0.2f;
    bell.hits = std::max(0, bell.hits - damage);
    events.push_back({EV_BELL, at, (float)bell.hits, M_BELL, V3()});
    for (int id : bell.pieces) {  // darker with every blow
        uint32_t c = P[id].color;
        for (int i = 0; i < damage; i++) c = 0xff000000u | ((c >> 1 & 0x7f7f7f) + (c >> 2 & 0x3f3f3f));
        P[id].color = c;
    }
    if (bell.hits > 0) return;
    for (Piece& p : P) if (p.bell == k) p.bell = -1;
    dirty = true;
    int body = P[bell.pieces[0]].body;
    if (body > 0) { wake(body); splitBody(body, 1); }
    for (int id : bell.pieces) shatter(id, rng.dir() * 1.5f, 2);
}

// ---------------------------------------------------------------- cannon effects

int World::fireBall(const V3& p, const V3& v, float r, int kind) {
    int id = addPiece(p, V3(r), M_IRON, 0xff3a3634);
    P[id].sphere = true;
    P[id].frag = true;
    P[id].life = 12;
    P[id].mass = (kind == 2 ? 420.0f : 900.0f) * IMPACT;
    refresh(P[id]);
    int bi = makeBody({id}, v, V3());
    B[bi].ball = kind;
    return bi;
}

void World::sweepBall(int bi, float dt) {
    float r = P[B[bi].pieces[0]].half.x;
    float sp = len(B[bi].v);
    if (sp < 5) return;
    int n = std::max(1, (int)std::ceil(sp * dt / (0.5f * r)));
    V3 p = B[bi].pos;
    std::vector<int> hits;
    for (int k = 0; k < n; k++) {
        p += B[bi].v * (dt / n);
        for (const Basin& b : basins)
            for (int id : b.water) {
                const Piece& q = P[id];
                if (B[bi].wet || q.body != 0 || p.x < q.mn.x || p.x > q.mx.x || p.z < q.mn.z || p.z > q.mx.z || p.y < q.mn.y || p.y > q.mx.y) continue;
                B[bi].wet = true;
                events.push_back({EV_SPLASH, V3(p.x, q.mx.y, p.z), 3000, M_WATER, V3()});
            }
        hits.clear();
        queryGrid(p - V3(r), p + V3(r), [&](int id) {
            V3 nn, pt;
            float s;
            if (!P[id].sphere && sphereBox(p, r + 0.02f, P[id], nn, s, pt)) hits.push_back(id);
        });
        movingBells([&](int id) {
            V3 nn, pt;
            float s;
            if (sphereBox(p, r + 0.02f, P[id], nn, s, pt)) hits.push_back(id);
        });
        if (B[bi].ball == 1)
            for (int id : hits) if (isBell(id)) {
                V3 n, pt, v = B[bi].v;
                float s;
                sphereBox(p, r + 0.02f, P[id], n, s, pt);
                int o = P[id].body;
                if (o > 0) { wake(o); B[o].v += v * (B[bi].mass / (B[bi].mass + B[o].mass)); }
                B[bi].v = (v - n * (1.4f * std::min(0.0f, dot(v, n)))) * 0.7f;  // bounce off
                strikeBell(P[id].bell, 1, pt);
                return;
            }
        float ground = p.y < Terrain::TOP + r ? land.height(p.x, p.z) : 0;
        if (B[bi].ball == 2 && p.y < land.sea() && ground < land.sea()) {  // the sea puts out a shell
            events.push_back({EV_SPLASH, V3(p.x, land.sea(), p.z), 9000, M_IRON, V3()});
            killBody(bi);
            return;
        }
        if (B[bi].ball == 2 && (!hits.empty() || p.y < ground + r)) {
            bool solid = p.y < ground + r;
            for (int id : hits) if (P[id].mat != M_GLASS && P[id].mat != M_LEAF && P[id].mat != M_SAIL) solid = true;
            if (solid) {
                killBody(bi);
                explode(p, 3.4f * std::cbrt(IMPACT), 15 * IMPACT);
                return;
            }
        }
        for (int id : hits) {
            Piece& q = P[id];
            V3 v = B[bi].v;
            sp = len(v);
            if (q.body < 0) continue;
            if (q.body > 0) {  // resting rubble: wake it and shove it
                int o = q.body;
                wake(o);
                float k2 = std::min(1.0f, B[bi].mass / (B[bi].mass + B[o].mass));
                B[o].v += v * (0.6f * k2);
                B[bi].v = v * (1 - 0.5f * (1 - k2));
                continue;
            }
            if (q.hold > 0) {  // a floor: the ball cracks it and bounces off until it gives way
                V3 n, pt;
                float s;
                sphereBox(p, r + 0.02f, q, n, s, pt);
                float into = -dot(v, n);
                if (into <= 0) continue;
                if (into < 10 || !crack(id, 1)) { B[bi].v = v + n * (into * 1.3f); continue; }
            }
            if (sp < kMat[q.mat].minSpeed) return;  // too slow to punch through, let the solver bounce it
            float mass = q.mass, power = clampf(sp / 50, 0, 1.2f);
            Mat mat = q.mat;
            int as = q.adjStart, ac = q.adjCount;
            shatter(id, v * (0.32f * IMPACT), 1.5f + 2 * power * IMPACT);
            if (mat == M_GLASS && brittle > 0)
                for (int e = 0; e < ac; e++) {
                    int o = edges[as + e].to;
                    if (P[o].mat == M_GLASS && P[o].body == 0 && rng.f() < brittle) shatter(o, v * 0.2f, 1);
                }
            if (mat != M_GLASS)
                for (int e = 0; e < ac; e++) {
                    int o = edges[as + e].to;
                    if (P[o].body == 0 && P[o].hold == 0 && rng.f() < 0.45f * IMPACT * power / (0.6f + kMat[P[o].mat].tough / 8000))
                        detach(o, v * (IMPACT * rng.r(0.08f, 0.22f)) + rng.dir() * 1.2f, rng.dir() * 2.5f);
                }
            if (mat == M_STAIR) {  // stairs soak up the hit; the spent ball is lightened so it does not then drop through the floor
                Body& b = B[bi];
                float k = 120 / b.mass;
                b.v = v * 0.1f;
                b.mass *= k;
                b.invM /= k;
                for (V3& c : b.invI.c) c *= 1 / k;
                updateBodyPieces(b);
                return;
            }
            B[bi].v = v * (B[bi].mass / (B[bi].mass + 0.75f * mass));
        }
    }
}

void World::explode(const V3& p, float R, float power) {
    events.push_back({EV_EXPLODE, p, power, M_STONE, V3()});
    std::vector<std::pair<int, float>> near;
    queryGrid(p - V3(R), p + V3(R), [&](int id) {
        const Piece& q = P[id];
        V3 l = q.R.tmul(p - q.pos), c;
        for (int i = 0; i < 3; i++) c[i] = clampf(l[i], -q.half[i], q.half[i]);
        float d = len(l - c);
        if (d < R) near.push_back({id, d});
    });
    movingBells([&](int id) { float d = std::max(0.0f, len(P[id].pos - p) - 0.2f); if (d < R) near.push_back({id, d}); });
    if (brittle > 0) {  // blow the panes out all around
        std::vector<int> panes;
        queryGrid(p - V3(R * 2), p + V3(R * 2), [&](int id) { if (P[id].mat == M_GLASS && P[id].body == 0 && len(P[id].pos - p) < R * rng.r(1.0f, 2.0f)) panes.push_back(id); });
        for (int id : panes) shatter(id, norm(P[id].pos - p) * power, 1);
    }
    // A bell takes the blast as a whole, and protects what is inside it.
    for (auto [id, d] : near) if (d < R * 0.5f && isBell(id)) strikeBell(P[id].bell, 2, P[id].pos);
    for (auto [id, d] : near) {
        if (P[id].body < 0 || shielded(id)) continue;
        if (P[id].body > 0) { wake(P[id].body); continue; }
        if (P[id].hold > 0 && (d > R * 0.7f || !crack(id, d < R * 0.35f ? 2 : 1))) continue;
        float k = 1 - d / R;
        V3 dir = norm(P[id].pos - p + V3(0, 0.4f, 0));
        V3 v = dir * (power * k * rng.r(0.6f, 1.1f));
        if (d < R * 0.35f) shatter(id, v, 2.5f);
        else if (d < R * rng.r(0.6f, 1.0f)) detach(id, v, rng.dir() * (6 * k));
    }
    for (int bi : active) {
        Body& b = B[bi];
        if (!b.alive || b.asleep || b.ball) continue;
        V3 d = b.pos - p;
        float l = len(d);
        if (l > R * 1.7f || b.age < 0.001f) continue;
        b.v += norm(d + V3(0, 0.5f, 0)) * (power * 0.7f * (1 - l / (R * 1.7f)));
        b.w += rng.dir() * 3;
    }
}

// ---------------------------------------------------------------- step

const World::Slot* World::findSlot(uint64_t key) const {
    if (table.empty()) return nullptr;
    size_t mask = table.size() - 1, h = (key * 0x9E3779B97F4A7C15ull) >> 40;
    for (;; h++) {
        const Slot& s = table[h & mask];
        if (s.count == 0) return nullptr;
        if (s.key == key) return &s;
    }
}

int World::solverIndex(int body) {
    if (body <= 0 || B[body].asleep) return 0;
    return sIndex[body];
}

void World::addManifold(int pa, int pb, const Manifold& m, float dt) {
    int ba = P[pa].body, bb = pb < 0 ? 0 : P[pb].body;
    int sa = solverIndex(ba), sb = solverIndex(bb);
    const Slot* old = findSlot(((uint64_t)(uint32_t)pa << 32) | (uint32_t)pb);
    float mu = pb < 0 ? kMat[P[pa].mat].mu : std::sqrt(kMat[P[pa].mat].mu * kMat[P[pb].mat].mu);
    bool ball = B[ba].ball || (bb > 0 && B[bb].ball);
    V3 ca = B[ba].pos, cb = bb > 0 ? B[bb].pos : V3();
    V3 t1 = norm(std::fabs(m.n.x) > 0.6f ? cross(m.n, V3(0, 1, 0)) : cross(m.n, V3(1, 0, 0))), t2 = cross(m.n, t1);
    for (int i = 0; i < m.count; i++) {
        Contact c;
        c.a = sa; c.b = sb; c.pa = pa; c.pb = pb;
        c.n = m.n; c.t1 = t1; c.t2 = t2; c.p = m.pt[i].p;
        c.ra = c.p - ca;
        c.rb = c.p - cb;
        const SBody &A = S[sa], &Bb = S[sb];
        auto em = [&](const V3& d) {
            V3 x = cross(c.ra, d), y = cross(c.rb, d);
            float k = A.invM + Bb.invM + dot(x, A.invI * x) + dot(y, Bb.invI * y);
            return k > 0 ? 1 / k : 0;
        };
        c.mn = em(c.n); c.mt1 = em(t1); c.mt2 = em(t2);
        c.mu = mu;
        float sep = m.pt[i].sep;
        c.bias = sep > 0 ? sep / dt : std::max(0.2f * std::min(0.0f, sep + 0.006f) / dt, -2.5f);
        V3 dv = Bb.v + cross(Bb.w, c.rb) - A.v - cross(A.w, c.ra);
        float vn = dot(dv, c.n);
        if (vn < -1.5f && sep <= 0.02f) c.bias = std::min(c.bias, vn * (ball ? 0.25f : 0.08f));
        c.jn = c.jt1 = c.jt2 = 0;
        if (old)
            for (int k = 0; k < old->count; k++) {
                const Cached& o = cacheOld[old->start + k];
                if (len2(o.p - c.p) < 0.0025f) { c.jn = o.jn * 0.9f; c.jt1 = o.jt1 * 0.9f; c.jt2 = o.jt2 * 0.9f; break; }
            }
        C.push_back(c);
    }
}

void World::step(float dt) {
    double t0 = nowMs();
    events.clear();
    for (Bell& b : bells) b.quiet = std::max(0.0f, b.quiet - dt);

    if (structWait > 0) structWait--;
    if (dirty && structWait == 0) { solveStructure(false); structWait = 5; }

    for (size_t i = 0; i < active.size(); i++) {
        int bi = active[i];
        if (B[bi].alive && B[bi].ball) sweepBall(bi, dt);
    }

    // compact the active list and build solver bodies
    size_t keep = 0;
    sIndex.assign(B.size(), 0);
    S.clear();
    S.push_back({V3(), V3(), 0, {{V3(), V3(), V3()}}});
    for (int bi : active) {
        Body& b = B[bi];
        if (!b.alive || b.asleep || sIndex[bi]) continue;
        active[keep++] = bi;
        b.v.y -= GRAV * dt;
        b.v *= 0.999f;
        b.w *= 0.988f;
        sIndex[bi] = (int)S.size();
        S.push_back({b.v, b.w, b.invM, b.invIw});
    }
    active.resize(keep);

    // dynamic grid
    for (int c : dynTouched) dynHead[c] = -1;
    dynTouched.clear();
    dynNodes.clear();
    for (int bi : active)
        for (int id : B[bi].pieces) {
            const Piece& p = P[id];
            for (int y = cy(p.mn.y); y <= cy(p.mx.y); y++)
                for (int z = cz(p.mn.z); z <= cz(p.mx.z); z++)
                    for (int x = cx(p.mn.x); x <= cx(p.mx.x); x++) {
                        int c = cell(x, y, z);
                        if (dynHead[c] < 0) dynTouched.push_back(c);
                        dynNodes.push_back({id, dynHead[c]});
                        dynHead[c] = (int)dynNodes.size() - 1;
                    }
        }

    // contacts
    C.clear();
    pairWake.clear();
    pairs.clear();
    const float MARGIN = 0.02f;
    double t1 = nowMs();
    const bool busy = active.size() > 900;  // under heavy load, small fragments stop colliding with each other
    Manifold m;
    for (int bi : active)
        for (int id : B[bi].pieces) {
            const Piece& p = P[id];
            V3 mn = p.mn - V3(MARGIN), mx = p.mx + V3(MARGIN);
            // ground plane
            if (mn.y < (land.coast() ? Terrain::TOP : 0.0f)) {
                auto high = [&](const V3& c) { return land.coast() ? land.height(c.x, c.z) : 0.0f; };
                m.count = 0;
                m.n = V3(0, -1, 0);
                if (p.sphere) { float h = high(p.pos); if (p.mn.y < h + MARGIN) m.pt[m.count++] = {V3(p.pos.x, h, p.pos.z), p.mn.y - h}; }
                else {
                    V3 h = p.half - V3(SHRINK);
                    for (int k = 0; k < 8; k++) {
                        V3 c = p.pos + p.R * V3(k & 1 ? h.x : -h.x, k & 2 ? h.y : -h.y, k & 4 ? h.z : -h.z);
                        float g = high(c), sep = c.y - g;
                        if (sep < MARGIN) {
                            if (g < -0.3f && sep < -0.7f) continue;  // hanging over an edge: do not lift it back on top
                            if (m.count < 4) m.pt[m.count++] = {c, sep};
                            else {  // replace the shallowest
                                int w = 0;
                                for (int j = 1; j < 4; j++) if (m.pt[j].sep > m.pt[w].sep) w = j;
                                if (sep < m.pt[w].sep) m.pt[w] = {c, sep};
                            }
                        }
                    }
                }
                if (m.count) addManifold(id, -1, m, dt);
            }
            int st = ++stampId;
            stamp[id] = st;
            float sp2 = len2(B[bi].v) + len2(B[bi].w);
            for (int y = cy(mn.y); y <= cy(mx.y); y++)
                for (int z = cz(mn.z); z <= cz(mx.z); z++)
                    for (int x = cx(mn.x); x <= cx(mx.x); x++) {
                        int c = cell(x, y, z);
                        for (int o : grid[c]) {
                            if (stamp[o] == st) continue;
                            stamp[o] = st;
                            const Piece& q = P[o];
                            if (q.mn.x > mx.x || q.mx.x < mn.x || q.mn.y > mx.y || q.mx.y < mn.y || q.mn.z > mx.z || q.mx.z < mn.z) continue;
                            if (busy && p.frag && q.frag && !p.sphere) continue;
                            pairs.push_back({id, o, q.body > 0 && sp2 > 0.8f});
                        }
                        for (int k = dynHead[c]; k >= 0; k = dynNodes[k].next) {
                            int o = dynNodes[k].id;
                            if (o <= id || stamp[o] == st) continue;
                            stamp[o] = st;
                            const Piece& q = P[o];
                            if (q.body == p.body) continue;
                            if (q.mn.x > mx.x || q.mx.x < mn.x || q.mn.y > mx.y || q.mx.y < mn.y || q.mn.z > mx.z || q.mx.z < mn.z) continue;
                            if (busy && p.frag && q.frag && !p.sphere && !q.sphere) continue;
                            pairs.push_back({id, o, false});
                        }
                    }
        }
    double t2 = nowMs();
    // Box tests run in parallel; results are consumed in order so the simulation stays deterministic.
    manifolds.resize(pairs.size());
    pool.run((int)pairs.size(), 256, [&](int b, int e) {
        for (int i = b; i < e; i++) collide(P[pairs[i].a], P[pairs[i].b], MARGIN, manifolds[i]);
    });
    for (size_t i = 0; i < pairs.size(); i++) {
        if (!manifolds[i].count) continue;
        addManifold(pairs[i].a, pairs[i].b, manifolds[i], dt);
        if (pairs[i].wakes) pairWake.push_back(P[pairs[i].b].body);
    }
    double t3 = nowMs();

    // solve
    for (Contact& c : C) {
        V3 j = c.n * c.jn + c.t1 * c.jt1 + c.t2 * c.jt2;
        SBody &A = S[c.a], &Bb = S[c.b];
        A.v -= j * A.invM; A.w -= A.invI * cross(c.ra, j);
        Bb.v += j * Bb.invM; Bb.w += Bb.invI * cross(c.rb, j);
    }
    int iters = C.size() > 14000 ? 5 : C.size() > 7000 ? 7 : 10;
    for (int it = 0; it < iters; it++)
        for (Contact& c : C) {
            SBody &A = S[c.a], &Bb = S[c.b];
            V3 dv = Bb.v + cross(Bb.w, c.rb) - A.v - cross(A.w, c.ra);
            float mx = c.mu * c.jn;
            float o1 = c.jt1, o2 = c.jt2;
            c.jt1 = clampf(o1 - dot(dv, c.t1) * c.mt1, -mx, mx);
            c.jt2 = clampf(o2 - dot(dv, c.t2) * c.mt2, -mx, mx);
            V3 j = c.t1 * (c.jt1 - o1) + c.t2 * (c.jt2 - o2);
            A.v -= j * A.invM; A.w -= A.invI * cross(c.ra, j);
            Bb.v += j * Bb.invM; Bb.w += Bb.invI * cross(c.rb, j);
            dv = Bb.v + cross(Bb.w, c.rb) - A.v - cross(A.w, c.ra);
            float on = c.jn;
            c.jn = std::max(0.0f, on - (dot(dv, c.n) + c.bias) * c.mn);
            j = c.n * (c.jn - on);
            A.v -= j * A.invM; A.w -= A.invI * cross(c.ra, j);
            Bb.v += j * Bb.invM; Bb.w += Bb.invI * cross(c.rb, j);
        }

    stats.msPairs = t2 - t1; stats.msNarrow = t3 - t2; stats.msSolve = nowMs() - t3;

    // cache impulses for warm starting and gather hit strengths
    cacheNew.clear();
    size_t want = 64;
    while (want < C.size() * 2 + 8) want *= 2;
    table.assign(want, {0, 0, 0});
    hitList.clear();
    for (size_t i = 0; i < C.size();) {
        size_t e = i;
        int start = (int)cacheNew.size();
        float J = 0;
        while (e < C.size() && C[e].pa == C[i].pa && C[e].pb == C[i].pb) {
            cacheNew.push_back({C[e].p, C[e].jn, C[e].jt1, C[e].jt2});
            J += C[e].jn;
            e++;
        }
        uint64_t key = ((uint64_t)(uint32_t)C[i].pa << 32) | (uint32_t)C[i].pb;
        size_t mask = want - 1, h = (key * 0x9E3779B97F4A7C15ull) >> 40;
        while (table[h & mask].count) h++;
        table[h & mask] = {key, start, (int)(e - i)};
        for (int id : {C[i].pa, C[i].pb}) {
            if (id < 0) continue;
            if (hitJ[id] == 0) hitList.push_back(id);
            hitJ[id] += J + 1e-6f;
        }
        i = e;
    }
    cacheOld.swap(cacheNew);

    // integrate
    for (int bi : active) {
        Body& b = B[bi];
        const SBody& s = S[sIndex[bi]];
        b.v = s.v;
        b.w = s.w;
        float l = len(b.v);
        if (l > 75) b.v *= 75 / l;
        l = len(b.w);
        if (l > 22) b.w *= 22 / l;
        b.pos += b.v * dt;
        Q dq = {b.w.x * dt * 0.5f, b.w.y * dt * 0.5f, b.w.z * dt * 0.5f, 0};
        Q r = dq * b.rot;
        b.rot = normq({b.rot.x + r.x, b.rot.y + r.y, b.rot.z + r.z, b.rot.w + r.w});
        updateBodyPieces(b);
        b.age += dt;
        if (!b.moved && len2(b.pos - b.wakePos) > 0.01f) {
            b.moved = true;
            V3 e(b.radius + 0.1f);
            pairWake.push_back(-bi);
        }
    }
    for (int k : pairWake) {
        if (k > 0) wake(k);
        else { V3 e(B[-k].radius + 0.1f); wakeRegion(B[-k].wakePos - e, B[-k].wakePos + e); }
    }

    // impact damage
    for (int id : hitList) {
        float J = hitJ[id];
        hitJ[id] = 0;
        Piece& p = P[id];
        if (p.body == 0) {
            float size = clampf(p.mass / 150, 0.4f, 1.5f);
            if (p.hold > 0) {  // only heavy debris hurts a floor, one blow at a time
                if (J < 5 * kMat[p.mat].tough * size || !crack(id, 1)) continue;
            }
            if (J > kMat[p.mat].tough * size) {
                if (J > 3 * kMat[p.mat].tough * size) shatter(id, V3(0, -1, 0), 1);
                else detach(id, V3(rng.r(-0.5f, 0.5f), -0.5f, rng.r(-0.5f, 0.5f)), rng.dir());
            }
        } else if (p.body > 0) {
            int bi = p.body;
            Body& b = B[bi];
            if (b.ball) continue;
            float dv = J * b.invM;
            if (isBell(id)) {  // a fallen bell clangs, and a long drop costs it a hit
                if (dv > 1.5f && bells[p.bell].quiet <= 0) strikeBell(p.bell, dv > 9 ? 1 : 0, p.pos);
                continue;
            }
            float bond = 0;
            for (int q : b.pieces) bond += kMat[P[q].mat].bond;
            bond /= (float)b.pieces.size();
            if (dv > (b.pieces.size() > 1 ? 1.5f + 4 * bond : 2.8f)) {
                events.push_back({EV_THUD, p.pos, J, p.mat, b.v});
                int n = (int)b.pieces.size();
                if (n > 1) splitBody(bi, std::max(1, n / 2));
                else if (dv > 7.5f && !p.frag && active.size() < 900 && rng.f() < 0.35f) { V3 bv = b.v; shatter(id, bv, 0.8f); }  // copy: shatter may reallocate B
            }
        }
    }

    // sleeping, lifetimes, bounds
    int nBodies = 0;
    for (size_t i = 0; i < active.size(); i++) {
        int bi = active[i];
        Body& b = B[bi];
        if (!b.alive || b.asleep) continue;
        nBodies++;
        float lim = 0.02f + 0.02f * std::min(12.0f, b.age * 0.3f);
        if (len2(b.v) + 0.15f * len2(b.w) < lim) b.sleepT += dt; else b.sleepT = 0;
        const float far = b.ball && land.coast() ? 250 : 64;  // shots out to sea stay in view until they splash
        if (b.pos.y < -20 || std::fabs(b.pos.x) > far || std::fabs(b.pos.z) > far) { killBody(bi); continue; }
        if (land.coast() && b.pos.y < land.sea()) {
            if (!b.wet && b.v.y < -1) events.push_back({EV_SPLASH, V3(b.pos.x, land.sea(), b.pos.z), b.mass * -b.v.y, P[b.pieces[0]].mat, V3()});
            b.wet = true;
            b.v *= 0.94f;
            if (b.pos.y < land.sea() - b.radius - 0.8f) { killBody(bi); continue; }  // sunk out of sight
        }
        if (b.sleepT > 0.5f && !b.ball) sleep(bi);
    }
    for (int id = 0; id < (int)P.size(); id++) {
        Piece& p = P[id];
        if (p.body <= 0 || p.life < 0) continue;
        p.life -= dt;
        p.fade = clampf(p.life / 0.8f, 0, 1);
        if (p.life <= 0) {  // fragments and balls are always alone in their body
            V3 mn = p.mn - V3(0.05f), mx = p.mx + V3(0.05f);
            killBody(p.body);
            wakeRegion(mn, mx);  // whatever was resting on it must fall
        }
    }

    stats.active = nBodies;
    stats.bodies = (int)B.size() - 1 - (int)freeBodies.size();
    stats.contacts = (int)C.size();
    stats.msStep = nowMs() - t0;
}

// Distance along the ray to a box, or `best` if it is not hit sooner.
static float rayPiece(const Piece& q, const V3& o, const V3& d, float best) {
    V3 l = q.R.tmul(o - q.pos), r = q.R.tmul(d);
    float t0 = 0, t1 = best;
    for (int k = 0; k < 3 && t0 <= t1; k++) {
        if (std::fabs(r[k]) < 1e-7f) { if (std::fabs(l[k]) > q.half[k]) t1 = -1; continue; }
        float a = (-q.half[k] - l[k]) / r[k], b = (q.half[k] - l[k]) / r[k];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
    }
    return t0 <= t1 && t0 < best ? t0 : best;
}

// ---------------------------------------------------------------- walking

void World::walk(Walker& w, const V3& wish, bool jump, float dt) {
    w.prev = w.pos;
    float k = 1 - std::exp(-dt * (w.grounded ? 14.0f : 2.5f));
    w.vel.x += (wish.x - w.vel.x) * k;
    w.vel.z += (wish.z - w.vel.z) * k;
    if (jump && w.grounded) { w.vel.y = 5.4f; w.grounded = false; }
    w.pos.x += w.vel.x * dt;
    w.pos.z += w.vel.z * dt;

    // Body: three spheres above step height, pushed sideways out of whatever they touch.
    std::vector<int> near;
    const float r = Walker::R;
    for (int it = 0; it < 4; it++) {
        near.clear();
        queryGrid(w.pos + V3(-r, Walker::STEP, -r), w.pos + V3(r, Walker::HEIGHT, r), [&](int id) { near.push_back(id); });
        bool moved = false;
        for (int id : near)
            for (float h : {Walker::STEP + r, 1.2f, Walker::HEIGHT - r}) {
                if (P[id].body < 0 || P[id].sphere || !P[id].inGrid) break;
                V3 n, pt;
                float sep;
                if (!sphereBox(w.pos + V3(0, h, 0), r, P[id], n, sep, pt) || sep >= 0) continue;
                V3 f(n.x, 0, n.z);
                float fl = len(f);
                if (fl < 0.4f) continue;  // floor or ceiling, handled below
                f = f / fl;
                if (P[id].body == 0 && P[id].door) {  // shoulder the door open
                    detach(id, f * -3.0f + V3(0, 0.4f, 0), V3(-f.z, 0, f.x) * 1.5f);
                    events.push_back({EV_BREAK, pt, 40, M_FURN, V3()});
                    break;
                }
                if (P[id].body > 0 && B[P[id].body].mass < 90) {  // kick light rubble aside
                    int bi = P[id].body;
                    wake(bi);
                    B[bi].v += f * -1.6f;
                    break;
                }
                w.pos += f * std::min(-sep, 0.12f);
                float into = dot(w.vel, f);
                if (into < 0) w.vel -= f * into;
                moved = true;
            }
        if (!moved) break;
    }

    // Loose pieces still moving underfoot also count as ground, so shifting rubble carries the player.
    near.clear();
    for (int bi : active) {
        const Body& b = B[bi];
        if (!b.alive || b.asleep || b.ball || len2(b.v) > 4 || len2(b.pos - w.pos) > (b.radius + 1.5f) * (b.radius + 1.5f)) continue;
        for (int id : b.pieces) near.push_back(id);
    }
    const float top = Walker::STEP + 0.02f, reach = top + 0.7f;
    float ground = -1e9f;
    for (int i = 0; i < 9; i++) {
        float a = i * 0.7853982f, q = i < 8 ? 0.22f : 0.0f, t;
        V3 o = w.pos + V3(std::cos(a) * q, top, std::sin(a) * q);
        if (!raycast(o, {0, -1, 0}, reach, t)) t = reach;
        for (int id : near) t = rayPiece(P[id], o, {0, -1, 0}, t);
        if (t >= reach || (t < 1e-4f && i < 8)) continue;  // t == 0 under the middle: buried, so climb out
        ground = std::max(ground, o.y - t);
    }
    ground = std::max(ground, land.height(w.pos.x, w.pos.z));
    float t;
    V3 up = w.pos + V3(0, 1.4f, 0);
    float head = raycast(up, {0, 1, 0}, 1.2f, t) ? t - (Walker::HEIGHT - 1.4f) : 1;  // free space above the head
    if (w.vel.y > 0 && head < w.vel.y * dt) w.vel.y = 0;
    float gap = w.pos.y - ground;
    if (w.vel.y <= 0 && gap <= (w.grounded ? 0.35f : 0.02f)) {  // walk up and down steps smoothly
        float dy = clampf(-gap, -5 * dt, 5 * dt);
        if (dy > 0) dy = std::min(dy, std::max(0.0f, head));
        w.pos.y += dy;
        w.vel.y = 0;
        w.grounded = true;
    } else {
        w.grounded = false;
        w.vel.y = std::max(w.vel.y - 14 * dt, -30.0f);
        w.pos.y = std::max(w.pos.y + w.vel.y * dt, std::max(ground, land.height(w.pos.x, w.pos.z)));
    }
}

float World::groundRay(const V3& o, const V3& d, float maxT) const {
    if (!land.coast()) return d.y < -1e-5f ? std::min(maxT, -o.y / d.y) : maxT;
    float t = 0, last = 0;
    if (o.y > Terrain::TOP) {
        if (d.y > -1e-5f) return maxT;
        t = last = (Terrain::TOP - o.y) / d.y;
    }
    for (;; t += 0.4f) {
        t = std::min(t, maxT);
        V3 p = o + d * t;
        if (p.y < land.height(p.x, p.z)) {
            for (int i = 0; i < 9; i++) {
                float m = (last + t) / 2;
                p = o + d * m;
                (p.y < land.height(p.x, p.z) ? t : last) = m;
            }
            return t;
        }
        if (t >= maxT || (d.y >= 0 && p.y > Terrain::TOP)) return maxT;
        last = t;
    }
}

bool World::raycast(const V3& o, const V3& d, float maxT, float& t, int* hit, bool throughGlass) const {
    // Walk the grid cells along the ray and test the boxes in them.
    float best = maxT;
    int bid = -1;
    best = groundRay(o, d, maxT);
    const bool ground = best < maxT;
    const float stepLen = CELL * 0.45f;
    int last = -1;
    for (float s = 0; s < best + CELL; s += stepLen) {
        V3 p = o + d * s;
        if (std::fabs(p.x) > 66 || std::fabs(p.z) > 66 || p.y > 36 || p.y < (land.coast() ? -8 : -1)) continue;
        int bx = cx(p.x), by = cy(p.y), bz = cz(p.z), c0 = cell(bx, by, bz);
        if (c0 == last) continue;
        last = c0;
        for (int id : grid[c0]) {
            const Piece& q = P[id];
            if (throughGlass && q.mat == M_GLASS) continue;
            float h = rayPiece(q, o, d, best);
            if (h < best) { best = h; bid = id; }
        }
    }
    t = best;
    if (hit) *hit = bid;
    return bid >= 0 || ground;
}
