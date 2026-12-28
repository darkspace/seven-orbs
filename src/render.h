// OpenGL 3.3 / WebGL 2 renderer: instanced boxes, shadow map, ambient occlusion, particles, bloom, HUD.
#pragma once
#include <string>
#include <vector>
#include "gl_load.h"
#include "terrain.h"
#include "vmath.h"

struct BoxInst {
    V3 pos; float seed;
    Q rot;
    V3 half; float mat;
    V3 rest; float inFace;
    uint32_t color, inner, flags; float fade;
};
static_assert(sizeof(BoxInst) == 80);

enum MeshId { MESH_SPHERE, MESH_BARREL, MESH_COUNT };
struct MeshInst { MeshId mesh; M4 model; V3 color; float gloss; V3 emit; float metal; };
struct PartInst { V3 pos; float size; float r, g, b, a; float rot, noise, soft, xray; };  // colour is premultiplied
struct Light { V3 pos; float radius; V3 color; float soft = 0.6f; };  // soft: limits brightness up close
struct HudQuad { float x, y, w, h, u0, v0, u1, v1, r, g, b, a, mode, p1, p2, p3; };

struct Camera { V3 pos, dir; float fov = 1.05f; };

struct Scene {
    Camera cam;
    Terrain land;
    float time = 0, flash = 0, dim = 0;
    std::vector<BoxInst> boxes;  // windows go last
    int windows = 0;             // how many of the boxes are windows
    std::vector<MeshInst> meshes;
    std::vector<PartInst> parts;
    std::vector<Light> lights;
    std::vector<HudQuad> hud;
};

struct Renderer {
    bool init(void* (*get)(const char*));
    void resize(int w, int h);
    void draw(const Scene& s, bool toScreen);
    void readback(std::vector<unsigned char>& rgb);
    bool project(const V3& p, float& x, float& y) const;

    // HUD helpers (pixels, origin top-left)
    void text(Scene& s, float x, float y, float size, const std::string& t, V3 c, float a = 1, float align = 0, int font = 0) const;
    float textWidth(float size, const std::string& t, int font = 0) const;
    static void rect(Scene& s, float x, float y, float w, float h, V3 c, float a);
    static void band(Scene& s, float x, float y, float w, float h, V3 c, float a);
    static void ring(Scene& s, float cx, float cy, float r, float inner, float frac, V3 c, float a);
    static void glow(Scene& s, float cx, float cy, float r, V3 c, float a);

    int W = 0, H = 0;        // window / HUD size
    int rW = 0, rH = 0;      // size the 3D scene is rendered at
    float scale = 1;         // rW / W, adjusted from measured GPU time when autoScale is on
    bool autoScale = true;
    float gpuMs = 0;
    bool gpuTimer = false;   // false if the driver or browser has no GPU timers
    float frameMs = 0, cpuMs = 0;  // set by the caller; used for scaling when there is no GPU timer
    V3 sunDir;

private:
    struct Prog { GLuint id = 0; GLint M = -1, model = -1, color = -1, extra = -1, k = -1; };
    Prog build(const char* name, std::vector<const char*> vs, std::vector<const char*> fs);
    void setLand(const Terrain& t);
    GLuint tex(int w, int h, GLenum fmt, GLenum filter);
    GLuint rbo(int w, int h, GLenum fmt);
    GLuint fbo(GLuint color, GLuint depth, bool renderbuffers = false);
    void targets();
    void pollTimer();
    void boxes(const Prog& p, const M4& M, int first, int count);
    void geometry(const Scene& s, const M4& M, bool ground, bool shade);
    void fullscreen(const Prog& p, GLuint target, int w, int h);

    Prog pBox, pBoxD, pFrame, pFrameD, pPane, pMesh, pMeshD, pGround, pGroundD, pWater, pSky, pAO, pBlur, pPart, pDown, pUp, pPost, pHud;
    GLuint vaoNone = 0, vaoBox = 0, vaoPart = 0, vaoHud = 0, vaoMesh[MESH_COUNT] = {};
    GLuint vaoLand = 0, vbLand = 0, ibLand = 0;
    int landKind = -1, landCount = 0;
    GLuint ubo = 0, vbBox = 0, vbPart = 0, vbHud = 0, vbMesh[MESH_COUNT] = {};
    int meshCount[MESH_COUNT] = {};
    GLuint tShadow = 0, fShadow = 0, tSky = 0, fSky = 0, tFont = 0;
    GLuint tDepth = 0, fDepth = 0, tAO = 0, fAO = 0, tAO2 = 0, fAO2 = 0, rMS = 0, rMSD = 0, fMS = 0, tHDR = 0, fHDR = 0, tOut = 0, fOut = 0;
    static const int NB = 6;
    GLuint tB[NB] = {}, fB[NB] = {};
    int bw[NB] = {}, bh[NB] = {};
    GLuint query[4] = {};
    int qHead = 0, qTail = 0, settle = 0, samples = 4;
    float slow = 11;
    bool es = false;  // OpenGL ES or WebGL
    M4 lastVP;
    bool ok = true;
};
