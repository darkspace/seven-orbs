// Destruction physics.
//
// The building is thousands of box "pieces". A piece is either
//   * attached  - part of the standing structure (immovable),
//   * in a body - one or more pieces moving as a rigid body, or
//   * dead.
// Attached pieces form a graph. When something breaks, a structural pass finds
// pieces that have lost their path to the ground (or are now overloaded) and
// turns them into falling rigid-body chunks, which split further on impact.
#pragma once
#include <vector>
#include "pool.h"
#include "terrain.h"
#include "vmath.h"

enum Mat : uint8_t {
    M_BRICK, M_STONE, M_PLASTER, M_WOOD, M_FLOOR, M_ROOF, M_GLASS, M_FURN, M_COLUMN, M_CHEST, M_LEAF, M_IRON, M_STAIR, M_BELL, M_SAIL, M_CAR, M_RUBBER, M_STEEL, M_WATER, M_COUNT
};
struct MatInfo {
    float density;     // kg/m^3
    float tough;       // impulse (N*s) from debris needed to knock an attached piece loose
    float minSpeed;    // cannonball speed needed to punch through
    float span;        // how far (m) it can cantilever sideways from its support
    bool structural;   // may hold up structural neighbours
    float mu;          // friction
    float bond;        // 0..1: how well a falling chunk of it holds together
};
extern const MatInfo kMat[M_COUNT];

struct Edge { int to; float w; int8_t dir; };  // dir: -1 neighbour is below, 0 beside, +1 above

struct Piece {
    V3 pos, half, rest, mn, mx;
    Q rot;
    M3 R;
    V3 lp;             // local placement inside its body
    Q lq;
    float mass = 0;
    int body = 0;      // 0 = attached to the structure, >0 = body index, -1 = dead
    Mat mat = M_BRICK;
    bool sphere = false, door = false, frag = false, inGrid = false;
    uint32_t color = 0xffffffff, inner = 0xffffffff;
    int8_t innerFace = -1;
    int8_t hold = 0, cracks = 0;  // floors: blows left before it breaks, and blows taken
    int8_t bell = -1;  // the bell it is part of, or for other materials the bell it is hidden inside
    float seed = 0, life = -1, fade = 1;
    int adjStart = 0, adjCount = 0;
    float limit = 0, cap = 0;  // structural limits, calibrated on the intact building
};

struct Body {
    V3 pos, v, w;
    Q rot;
    float invM = 0, mass = 0, radius = 0;
    M3 invI, invIw;
    std::vector<int> pieces;
    bool alive = false, asleep = false, moved = false, wet = false;
    float sleepT = 0, age = 0;
    V3 wakePos;
    int ball = 0;      // 0 debris, 1 iron ball, 2 bomb
};

enum EvType { EV_BREAK, EV_THUD, EV_GLASS, EV_EXPLODE, EV_COLLAPSE, EV_BELL, EV_SPLASH };
struct Event { EvType type; V3 pos; float mag; Mat mat; V3 dir; };

// The player on foot. pos is at the feet.
struct Walker {
    static constexpr float R = 0.3f, HEIGHT = 1.8f, STEP = 0.55f;
    V3 pos, prev, vel;
    bool grounded = false;
};

// A bell rings and throws off cannonballs until it has taken enough hits, then breaks. It moves as one piece.
struct Bell {
    static constexpr int HITS = 4;  // iron balls needed to break one; a shell counts as two
    std::vector<int> pieces;
    int hits = HITS;
    float quiet = 0;   // seconds before it can be struck again
};

// Water stands in it until a piece of the rim is lost. Things pass through water, so it is kept out of the grid.
struct Basin { std::vector<int> rim, water; };

static constexpr int FLOOR_HOLD = 3;  // blows a floorboard takes: an iron ball counts as one, a close shell as two

struct World {
    World();
    void clear();

    // building
    int addPiece(const V3& c, const V3& half, Mat m, uint32_t color, const Q& q = Q());
    void removeOverlaps(Mat victim, float depth);
    bool full(int k) const { return !basins[k].water.empty() && P[basins[k].water[0]].body == 0; }
    void addBell(const std::vector<int>& metal, const std::vector<int>& inside);
    void finishBuild();  // adjacency + structural calibration

    // actions
    int fireBall(const V3& p, const V3& v, float r, int kind);
    void explode(const V3& p, float R, float power);
    void step(float dt);
    void walk(Walker& w, const V3& wish, bool jump, float dt);  // wish: wanted horizontal velocity

    // queries
    bool raycast(const V3& o, const V3& d, float maxT, float& t, int* hit = nullptr, bool throughGlass = false) const;
    bool attached(int id) const { return P[id].body == 0; }

    Terrain land;
    float brittle = 0;     // chance that a pane takes its neighbours with it; blasts then reach further through glass
    float reserve = 4.5f;  // how many times its normal load a piece can carry
    std::vector<Piece> P;
    std::vector<Body> B;
    std::vector<Event> events;
    std::vector<Bell> bells;
    std::vector<Basin> basins;
    int origPieces = 0, unsupportedAtBuild = 0;
    struct Stats { int active = 0, bodies = 0, contacts = 0, attached = 0; double msStep = 0, msStruct = 0, msPairs = 0, msNarrow = 0, msSolve = 0; } stats;

private:
    struct CP { V3 p; float sep; };
    struct Manifold { V3 n; int count = 0; CP pt[4]; };
    struct Pair { int a, b; bool wakes; };
    struct Contact {
        int a, b, pa, pb;          // solver body indices, piece ids
        V3 n, t1, t2, ra, rb, p;
        float mn, mt1, mt2, bias, jn, jt1, jt2, mu;
    };
    struct SBody { V3 v, w; float invM; M3 invI; };
    struct Cached { V3 p; float jn, jt1, jt2; };
    struct Slot { uint64_t key; int start, count; };

    // static grid (attached + sleeping pieces) and per-step dynamic grid
    static constexpr float CELL = 1.5f;
    static constexpr int GX = 88, GY = 24, GZ = 88;
    static int cx(float v) { int i = (int)std::floor(v / CELL) + GX / 2; return i < 0 ? 0 : i >= GX ? GX - 1 : i; }
    static int cy(float v) { int i = (int)std::floor(v / CELL); return i < 0 ? 0 : i >= GY ? GY - 1 : i; }
    static int cz(float v) { int i = (int)std::floor(v / CELL) + GZ / 2; return i < 0 ? 0 : i >= GZ ? GZ - 1 : i; }
    static int cell(int x, int y, int z) { return (y * GZ + z) * GX + x; }
    std::vector<std::vector<int>> grid;
    std::vector<int> dynHead, dynTouched;
    struct DynNode { int id, next; };
    std::vector<DynNode> dynNodes;

    std::vector<Edge> edges;
    std::vector<int> stamp;
    int stampId = 0;
    std::vector<int> freeBodies, freePieces, active, pairWake;
    std::vector<int> sIndex;       // body -> solver index
    std::vector<SBody> S;
    std::vector<Contact> C;
    std::vector<Pair> pairs;
    std::vector<Manifold> manifolds;
#ifdef __EMSCRIPTEN__
    Pool pool{0};  // browser threads need special web server headers, so everything runs on one
#else
    Pool pool{3};
#endif
    std::vector<Cached> cacheOld, cacheNew;
    std::vector<Slot> table;
    std::vector<float> hitJ;       // per-piece accumulated impulse this step
    std::vector<int> hitList;
    bool dirty = false;
    int structWait = 0;
    Rng rng{7};

    void gridInsert(int id);
    void gridRemove(int id);
    template <class F> void queryGrid(const V3& mn, const V3& mx, F f);
    float groundRay(const V3& o, const V3& d, float maxT) const;
    void refresh(Piece& p);
    void updateBodyPieces(Body& b);
    int allocBody();
    int makeBody(const std::vector<int>& ids, const V3& v, const V3& w);
    void killBody(int bi);
    void killPiece(int id);
    void wake(int bi);
    void sleep(int bi);
    void wakeRegion(const V3& mn, const V3& mx);
    void release(int id);                       // take an attached piece out of the structure
    void detach(int id, const V3& v, const V3& w);
    void shatter(int id, const V3& v, float spread);
    void splitBody(int bi, int maxSize);
    bool crack(int id, int blows);              // returns true once a floor has had enough
    bool isBell(int id) const { return P[id].mat == M_BELL && P[id].bell >= 0; }  // part of an unbroken bell
    bool shielded(int id) const { return P[id].bell >= 0 && P[id].body == 0; }     // an unbroken bell, or safe inside one
    void strikeBell(int k, int damage, const V3& at);
    template <class F> void movingBells(F f);
    void clusterize(std::vector<int>& ids, int minSize, int maxSize, const V3& v, const V3& w, const V3& about);
    void solveStructure(bool calibrate);
    void sweepBall(int bi, float dt);
    int collide(const Piece& a, const Piece& b, float margin, Manifold& m) const;
    static int boxBox(const V3& ca, const M3& A, const V3& ha, const V3& cb, const M3& Bm, const V3& hb, float margin, Manifold& m);
    void addManifold(int pa, int pb, const Manifold& m, float dt);
    const Slot* findSlot(uint64_t key) const;
    int solverIndex(int body);
};
