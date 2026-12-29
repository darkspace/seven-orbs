#include "render.h"
#include <cstddef>
#include <cstdio>
#include <cstring>
#include "shaders.h"

#ifdef __EMSCRIPTEN__
#include <emscripten/html5.h>
bool loadGL(void* (*)(const char*)) { return true; }
#else
#define X(n, N) PFNGL##N##PROC gl##n = nullptr;
GL_LIST(X)
#undef X
bool loadGL(void* (*get)(const char*)) {
    bool ok = true;
#define X(n, N) if (!(*(void**)&gl##n = get("gl" #n))) { fprintf(stderr, "missing gl" #n "\n"); ok = false; }
    GL_LIST(X)
#undef X
    return ok;
}
#endif

// The font atlas is compiled straight into the executable. #embed needs clang 19 or GCC 15.
#ifdef __clang__
#pragma clang diagnostic ignored "-Wc23-extensions"
#if __has_warning("-Wc++26-extensions")
#pragma clang diagnostic ignored "-Wc++26-extensions"
#endif
#endif
alignas(16) static const unsigned char fontBlob[] = {
#embed "../assets/font.bin"
};
struct Glyph { float x, y, w, h, l, t, adv; };
struct FontFace { float size, ascent; Glyph g[95]; };
static const FontFace* face(int i) { return (const FontFace*)fontBlob + i; }

struct FrameUBO {
    M4 VP, SM, TM, iVP, V;
    float cam[4], sunDir[4], sunCol[4], misc[4], proj[4], lp[16][4], lc[16][4];
};

static const int SHADOW = 4096, SKYMAP = 1024;

Renderer::Prog Renderer::build(const char* name, std::vector<const char*> vs, std::vector<const char*> fs) {
    Prog p;
    p.id = glCreateProgram();
    char log[4096];
    for (int i = 0; i < 2; i++) {
        auto& src = i ? fs : vs;
        if (src.empty()) continue;
        src.insert(src.begin(), {es ? HEAD_ES : HEAD_GL, COMMON});
        GLuint sh = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(sh, (GLsizei)src.size(), src.data(), nullptr);
        glCompileShader(sh);
        GLint st = 0;
        glGetShaderiv(sh, GL_COMPILE_STATUS, &st);
        if (!st) { glGetShaderInfoLog(sh, sizeof log, nullptr, log); fprintf(stderr, "%s %s shader:\n%s\n", name, i ? "fragment" : "vertex", log); ok = false; }
        glAttachShader(p.id, sh);
    }
    glLinkProgram(p.id);
    GLint st = 0;
    glGetProgramiv(p.id, GL_LINK_STATUS, &st);
    if (!st) { glGetProgramInfoLog(p.id, sizeof log, nullptr, log); fprintf(stderr, "%s link:\n%s\n", name, log); ok = false; }
    p.M = glGetUniformLocation(p.id, "M");
    p.model = glGetUniformLocation(p.id, "model");
    p.color = glGetUniformLocation(p.id, "color");
    p.extra = glGetUniformLocation(p.id, "extra");
    p.k = glGetUniformLocation(p.id, "k");
    // Texture units and the frame block have fixed places.
    GLuint block = glGetUniformBlockIndex(p.id, "Frame");
    if (block != GL_INVALID_INDEX) glUniformBlockBinding(p.id, block, 0);
    glUseProgram(p.id);
    const std::pair<const char*, int> units[] = {{"shadowTex", 0}, {"skyTex", 1}, {"aoTex", 2}, {"tex", 0}, {"depthTex", 1}, {"bloom", 1}, {"font", 0}};
    for (auto [n, unit] : units) { GLint l = glGetUniformLocation(p.id, n); if (l >= 0) glUniform1i(l, unit); }
    return p;
}

static void bind(int unit, GLuint t) {
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, t);
}
// The new texture is left bound to unit 0.
GLuint Renderer::tex(int w, int h, GLenum fmt, GLenum filter) {
    GLuint t;
    glGenTextures(1, &t);
    bind(0, t);
    GLenum f = GL_RGBA, type = GL_UNSIGNED_BYTE;
    if (fmt == GL_R8) f = GL_RED;
    if (fmt == GL_R11F_G11F_B10F) { f = GL_RGB; type = GL_FLOAT; }
    if (fmt == GL_DEPTH_COMPONENT32F) { f = GL_DEPTH_COMPONENT; type = GL_FLOAT; }
    if (fmt == GL_DEPTH_COMPONENT16) { f = GL_DEPTH_COMPONENT; type = GL_UNSIGNED_SHORT; }
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, w, h, 0, f, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (GLint)filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (GLint)filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
GLuint Renderer::rbo(int w, int h, GLenum fmt) {
    GLuint b;
    glGenRenderbuffers(1, &b);
    glBindRenderbuffer(GL_RENDERBUFFER, b);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, fmt, w, h);
    return b;
}
GLuint Renderer::fbo(GLuint color, GLuint depth, bool renderbuffers) {
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    auto attach = [&](GLenum at, GLuint id) {
        if (!id) return;
        if (renderbuffers) glFramebufferRenderbuffer(GL_FRAMEBUFFER, at, GL_RENDERBUFFER, id);
        else glFramebufferTexture2D(GL_FRAMEBUFFER, at, GL_TEXTURE_2D, id, 0);
    };
    attach(GL_COLOR_ATTACHMENT0, color);
    attach(GL_DEPTH_ATTACHMENT, depth);
    if (!color) { GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE); }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "incomplete framebuffer\n"); ok = false; }
    return f;
}
// Points attributes 0..n-1 (vec4 each) at the bound array buffer.
static void vec4Attribs(int n, int stride, size_t offset, int divisor) {
    for (int i = 0; i < n; i++) {
        glEnableVertexAttribArray((GLuint)i);
        glVertexAttribPointer((GLuint)i, 4, GL_FLOAT, 0, stride, (const void*)(offset + (size_t)i * 16));
        glVertexAttribDivisor((GLuint)i, (GLuint)divisor);
    }
}

// Revolve a (z, radius) profile around the z axis.
static std::vector<float> lathe(const std::vector<std::pair<float, float>>& pr, int seg, bool smooth) {
    std::vector<float> v;
    auto put = [&](float z, float r, float a, float nz, float nr) {
        float c = std::cos(a), s = std::sin(a);
        for (float f : {c * r, s * r, z, 1.0f, c * nr, s * nr, nz, 0.0f}) v.push_back(f);
    };
    size_t n = pr.size();
    std::vector<std::pair<float, float>> en;  // edge normals
    for (size_t i = 0; i + 1 < n; i++) {
        float dz = pr[i + 1].first - pr[i].first, dr = pr[i + 1].second - pr[i].second, l = std::sqrt(dz * dz + dr * dr) + 1e-9f;
        en.push_back({-dr / l, dz / l});
    }
    auto vn = [&](size_t i, size_t e) {
        if (!smooth) return en[e];
        size_t a = i ? i - 1 : 0, b = std::min(i, en.size() - 1);
        return std::make_pair(en[a].first + en[b].first, en[a].second + en[b].second);
    };
    for (size_t e = 0; e + 1 < n; e++)
        for (int k = 0; k < seg; k++) {
            float a0 = 6.2831853f * k / seg, a1 = 6.2831853f * (k + 1) / seg;
            auto n0 = vn(e, e), n1 = vn(e + 1, e);
            auto P = [&](int end, float a) { put(pr[e + end].first, pr[e + end].second, a, end ? n1.first : n0.first, end ? n1.second : n0.second); };
            P(0, a0); P(0, a1); P(1, a1);
            P(0, a0); P(1, a1); P(1, a0);
        }
    return v;
}

bool Renderer::init(void* (*get)(const char*)) {
    if (!loadGL(get)) return false;
    const char* version = (const char*)glGetString(GL_VERSION);
    es = strstr(version, "OpenGL ES") != nullptr;
    fprintf(stderr, "GPU: %s, %s\n", (const char*)glGetString(GL_RENDERER), version);
#ifdef __EMSCRIPTEN__
    auto ctx = emscripten_webgl_get_current_context();
    if (!emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_float")) { fprintf(stderr, "This browser cannot render to floating-point images.\n"); return false; }
    gpuTimer = emscripten_webgl_enable_extension(ctx, "EXT_disjoint_timer_query_webgl2");
    GLint most = 0;
    glGetInternalformativ(GL_RENDERBUFFER, GL_R11F_G11F_B10F, GL_SAMPLES, 1, &most);
#else
    gpuTimer = !es;
    if (es) {
        GLint n = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &n);
        for (int i = 0; i < n; i++) if (!strcmp((const char*)glGetStringi(GL_EXTENSIONS, (GLuint)i), "GL_EXT_disjoint_timer_query")) gpuTimer = true;
    }
    GLint most = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &most);
#endif
    samples = std::min(4, (int)most);

    glGenVertexArrays(1, &vaoNone);
    glGenVertexArrays(1, &vaoBox);
    glGenVertexArrays(1, &vaoLand);
    glGenBuffers(1, &vbLand);
    glGenBuffers(1, &ibLand);
    glGenBuffers(1, &ubo);
    glGenBuffers(1, &vbBox);
    auto instanced = [](GLuint& vao, GLuint& vb, int vecs) {
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vb);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vb);
        vec4Attribs(vecs, vecs * 16, 0, 1);
    };
    instanced(vaoPart, vbPart, 3);
    instanced(vaoHud, vbHud, 4);

    pBox = build("box", {BOX_VS}, {LIGHTING, BOX_FS});
    pBoxD = build("box depth", {BOX_VS}, {"void main() {}"});
    pFrame = build("window frame", {BOX_VS}, {"#define FRAME\n", LIGHTING, BOX_FS});
    pFrameD = build("window frame depth", {BOX_VS}, {FRAME_DEPTH_FS});
    pPane = build("window pane", {BOX_VS}, {"#define PANE\n", LIGHTING, BOX_FS});
    pMesh = build("mesh", {MESH_VS}, {LIGHTING, MESH_FS});
    pMeshD = build("mesh depth", {MESH_VS}, {"void main() {}"});
    pGround = build("ground", {GROUND_VS}, {LIGHTING, GROUND_FS});
    pWater = build("water", {GROUND_VS}, {LIGHTING, WATER_FS});
    pGroundD = build("ground depth", {GROUND_VS}, {"void main() {}"});
    pSky = build("sky", {TRI_VS}, {SKY_FS});
    pAO = build("ao", {TRI_VS}, {AO_FS});
    pBlur = build("blur", {TRI_VS}, {BLUR_FS});
    pPart = build("particles", {PART_VS}, {PART_FS});
    pDown = build("bloom down", {TRI_VS}, {DOWN_FS});
    pUp = build("bloom up", {TRI_VS}, {UP_FS});
    pPost = build("post", {TRI_VS}, {POST_FS});
    pHud = build("hud", {HUD_VS}, {HUD_FS});

    std::vector<std::pair<float, float>> ball;
    for (int i = 0; i <= 18; i++) { float a = 3.14159265f * i / 18; ball.push_back({-std::cos(a), std::max(0.0f, std::sin(a))}); }
    std::vector<float> m[MESH_COUNT] = {
        lathe(ball, 32, true),
        lathe({{-1.02f, 0}, {-0.98f, 0.10f}, {-0.86f, 0.11f}, {-0.80f, 0.20f}, {-0.70f, 0.34f}, {-0.62f, 0.40f}, {-0.50f, 0.40f}, {-0.48f, 0.37f}, {0.30f, 0.35f}, {0.32f, 0.39f},
               {0.40f, 0.39f}, {0.42f, 0.33f}, {1.50f, 0.27f}, {1.54f, 0.32f}, {1.66f, 0.36f}, {1.78f, 0.36f}, {1.80f, 0.25f}, {1.30f, 0.24f}, {1.30f, 0}}, 32, false),
    };
    glGenBuffers(MESH_COUNT, vbMesh);
    glGenVertexArrays(MESH_COUNT, vaoMesh);
    for (int i = 0; i < MESH_COUNT; i++) {
        meshCount[i] = (int)m[i].size() / 8;
        glBindVertexArray(vaoMesh[i]);
        glBindBuffer(GL_ARRAY_BUFFER, vbMesh[i]);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(m[i].size() * 4), m[i].data(), GL_STATIC_DRAW);
        vec4Attribs(2, 32, 0, 0);
    }

    auto depthMap = [&](int n, GLenum fmt) {
        GLuint t = tex(n, n, fmt, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        return t;
    };
    tShadow = depthMap(SHADOW, GL_DEPTH_COMPONENT32F);
    fShadow = fbo(0, tShadow);
    tSky = depthMap(SKYMAP, GL_DEPTH_COMPONENT16);
    fSky = fbo(0, tSky);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGenTextures(1, &tFont);
    bind(0, tFont);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 1024, 1024, 0, GL_RED, GL_UNSIGNED_BYTE, fontBlob + 2 * sizeof(FontFace));
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    if (gpuTimer) glGenQueries(4, query);
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    sunDir = norm(V3(-0.62f, 0.50f, 0.66f));
    return ok;
}

// A grid over the land, fine near the middle and coarse towards the horizon. Its flat copy is the sea.
void Renderer::setLand(const Terrain& t) {
    landKind = t.kind;
    const int n = t.coast() ? 210 : 1;
    const float far = t.coast() ? 1200.0f : 420.0f;
    std::vector<float> v;
    std::vector<uint32_t> ix;
    auto at = [&](int i) { float u = 2.0f * i / n - 1, a = std::fabs(u); return (n == 1 ? a * far : a * 62 + (far - 62) * std::pow(a, 9.0f)) * (u < 0 ? -1 : 1); };
    for (int j = 0; j <= n; j++)
        for (int i = 0; i <= n; i++) {
            float x = at(i), z = at(j), e = 0.3f;
            V3 nr = norm(V3(t.height(x - e, z) - t.height(x + e, z), 2 * e, t.height(x, z - e) - t.height(x, z + e)));
            for (float f : {x, t.height(x, z), z, t.shore(x, z), nr.x, nr.y, nr.z, 0.0f}) v.push_back(f);
        }
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            uint32_t a = (uint32_t)(j * (n + 1) + i), b = a + 1, c = a + (uint32_t)n + 1, d = c + 1;
            for (uint32_t k : {a, c, d, a, d, b}) ix.push_back(k);
        }
    landCount = (int)ix.size();
    glBindVertexArray(vaoLand);
    glBindBuffer(GL_ARRAY_BUFFER, vbLand);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * 4), v.data(), GL_STATIC_DRAW);
    vec4Attribs(2, 32, 0, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibLand);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(ix.size() * 4), ix.data(), GL_STATIC_DRAW);
    glBindVertexArray(vaoNone);
}

void Renderer::resize(int w, int h) {
    w = std::max(w, 64);
    h = std::max(h, 64);
    if (w == W && h == H) return;
    W = w; H = h;
    // Start high-DPI screens at a sensible size; the GPU timer refines it from there.
    if (autoScale) scale = std::min(1.0f, std::sqrt(2.1e6f / ((float)W * (float)H)));
    targets();
}

// (Re)create everything that depends on the render size.
void Renderer::targets() {
    if (rW) {
        GLuint t[] = {tDepth, tAO, tAO2, tHDR}, rb[] = {rMS, rMSD}, f[] = {fDepth, fAO, fAO2, fMS, fHDR};
        glDeleteTextures(4, t);
        glDeleteRenderbuffers(2, rb);
        glDeleteFramebuffers(5, f);
        glDeleteTextures(NB, tB);
        glDeleteFramebuffers(NB, fB);
    }
    if (tOut) { glDeleteTextures(1, &tOut); glDeleteFramebuffers(1, &fOut); }
    tOut = tex(W, H, GL_RGBA8, GL_LINEAR);
    fOut = fbo(tOut, 0);
    rW = std::max(64, (int)((float)W * scale));
    rH = std::max(64, (int)((float)H * scale));
    tDepth = tex(rW, rH, GL_DEPTH_COMPONENT32F, GL_NEAREST);
    fDepth = fbo(0, tDepth);
    tAO = tex(rW / 2, rH / 2, GL_R8, GL_LINEAR);
    fAO = fbo(tAO, 0);
    tAO2 = tex(rW / 2, rH / 2, GL_R8, GL_LINEAR);
    fAO2 = fbo(tAO2, 0);
    rMS = rbo(rW, rH, GL_R11F_G11F_B10F);
    rMSD = rbo(rW, rH, GL_DEPTH_COMPONENT32F);
    fMS = fbo(rMS, rMSD, true);
    // A multisample resolve needs matching formats.
    tHDR = tex(rW, rH, GL_R11F_G11F_B10F, GL_LINEAR);
    fHDR = fbo(tHDR, 0);
    for (int i = 0; i < NB; i++) {
        bw[i] = std::max(1, rW >> (i + 1));
        bh[i] = std::max(1, rH >> (i + 1));
        tB[i] = tex(bw[i], bh[i], GL_R11F_G11F_B10F, GL_LINEAR);
        fB[i] = fbo(tB[i], 0);
    }
    settle = 45;
}

// Read finished GPU timers and nudge the render scale to hold about 11 ms.
void Renderer::pollTimer() {
    while (qTail < qHead) {
        GLuint ready = 0, ns = 0;
        glGetQueryObjectuiv(query[qTail & 3], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) break;
        glGetQueryObjectuiv(query[qTail & 3], GL_QUERY_RESULT, &ns);
        qTail++;
        float ms = (float)ns * 1e-6f;
        if (ms <= 0 || ms > 500) continue;  // the timer was interrupted
        gpuMs = gpuMs <= 0 || settle > 40 ? ms : mixf(gpuMs, ms, 0.06f);
    }
    if (!gpuTimer) {
        // Guess from the frame time: only trust it when frames are late and the processor is not the reason.
        float busy = std::max(frameMs - cpuMs, 0.0f);
        slow = mixf(slow, frameMs > 20 && busy > 14 ? busy : 11.0f, 0.06f);
        gpuMs = slow;
    }
    if (settle > 0) { settle--; return; }
    if (!autoScale || gpuMs <= 0) return;
    float want = clampf(scale * std::sqrt(11.0f / gpuMs), 0.45f, 1.0f);
    if (want < scale * 0.93f || (want > scale * 1.15f) || (want == 1.0f && scale > 0.93f && scale < 1.0f && gpuMs < 9.0f)) {
        scale = want;
        slow = 11;
        targets();
    }
}

void Renderer::boxes(const Prog& p, const M4& M, int first, int count) {
    if (count <= 0) return;
    glUseProgram(p.id);
    glUniformMatrix4fv(p.M, 1, 0, M.m);
    // Neither OpenGL 3.3 nor WebGL 2 can start at a given instance, so the attributes start there instead.
    size_t at = (size_t)first * sizeof(BoxInst);
    glBindVertexArray(vaoBox);
    glBindBuffer(GL_ARRAY_BUFFER, vbBox);
    vec4Attribs(4, sizeof(BoxInst), at, 1);
    glEnableVertexAttribArray(4);
    glVertexAttribIPointer(4, 4, GL_UNSIGNED_INT, sizeof(BoxInst), (const void*)(at + offsetof(BoxInst, color)));
    glVertexAttribDivisor(4, 1);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 36, count);
}

void Renderer::geometry(const Scene& s, const M4& M, bool ground, bool shade) {
    const Prog& mesh = shade ? pMesh : pMeshD;
    if (ground) {
        glBindVertexArray(vaoLand);
        for (int sea = s.land.coast() ? 1 : 0; sea >= 0; sea--) {
            const Prog& g = !shade ? pGroundD : sea ? pWater : pGround;
            glUseProgram(g.id);
            glUniformMatrix4fv(g.M, 1, 0, M.m);
            glUniform4f(g.k, (float)sea, 0, 0, 0);
            glDrawElements(GL_TRIANGLES, landCount, GL_UNSIGNED_INT, nullptr);
        }
    }
    int solid = (int)s.boxes.size() - s.windows;
    boxes(shade ? pBox : pBoxD, M, 0, solid);
    boxes(shade ? pFrame : pFrameD, M, solid, s.windows);
    glUseProgram(mesh.id);
    glUniformMatrix4fv(mesh.M, 1, 0, M.m);
    for (const MeshInst& m : s.meshes) {
        glUniformMatrix4fv(mesh.model, 1, 0, m.model.m);
        if (shade) {
            glUniform4f(mesh.color, m.color.x, m.color.y, m.color.z, m.gloss);
            glUniform4f(mesh.extra, m.emit.x, m.emit.y, m.emit.z, m.metal);
        }
        glBindVertexArray(vaoMesh[m.mesh]);
        glDrawArrays(GL_TRIANGLES, 0, meshCount[m.mesh]);
    }
}

void Renderer::fullscreen(const Prog& p, GLuint target, int w, int h) {
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, w, h);
    glUseProgram(p.id);
    glBindVertexArray(vaoNone);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

bool Renderer::project(const V3& p, float& x, float& y) const {
    const float* m = lastVP.m;
    float w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
    if (w < 0.1f) return false;
    x = ((m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) / w * 0.5f + 0.5f) * W;
    y = (0.5f - (m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) / w * 0.5f) * H;
    return true;
}

void Renderer::draw(const Scene& s, bool toScreen) {
    if (s.land.kind != landKind) setLand(s.land);
    // ---- per-frame data
    pollTimer();
    bool timing = gpuTimer && qHead - qTail < 4;
    if (timing) glBeginQuery(GL_TIME_ELAPSED, query[qHead & 3]);
    FrameUBO u{};
    float aspect = (float)W / H, fovy = s.cam.fov;
    if (aspect < 1.2f) fovy = std::min(1.55f, 2.0f * std::atan(std::tan(fovy * 0.5f) * 1.2f / std::max(0.45f, aspect)));
    M4 P = perspective(fovy, aspect, 0.08f, 1800);
    u.V = lookAt(s.cam.pos, s.cam.pos + s.cam.dir, {0, 1, 0});
    u.VP = lastVP = mul(P, u.V);
    u.iVP = inverse(u.VP);
    V3 c(-1, 3, 0);
    u.SM = mul(ortho(42, 42, 1, 190), lookAt(c + sunDir * 80, c, {0, 1, 0}));
    u.TM = mul(ortho(34, 34, 1, 60), lookAt({0, 40, 0}, {0, 0, 0}, {0, 0, -1}));
    auto set = [](float* d, V3 v, float w) { d[0] = v.x; d[1] = v.y; d[2] = v.z; d[3] = w; };
    int nl = std::min<int>(16, (int)s.lights.size());
    set(u.cam, s.cam.pos, 0);
    set(u.sunDir, sunDir, (float)s.land.kind);
    set(u.sunCol, V3(3.7f, 2.45f, 1.45f), s.land.sea());
    set(u.misc, V3(s.time, (float)rW, (float)rH), (float)nl);
    set(u.proj, V3(P.m[0], P.m[5], P.m[10]), P.m[14]);
    for (int i = 0; i < nl; i++) { set(u.lp[i], s.lights[i].pos, s.lights[i].radius); set(u.lc[i], s.lights[i].color, s.lights[i].soft); }
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
    glBufferData(GL_UNIFORM_BUFFER, sizeof u, &u, GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, vbBox);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(std::max<size_t>(1, s.boxes.size()) * sizeof(BoxInst)), s.boxes.empty() ? nullptr : s.boxes.data(), GL_STREAM_DRAW);

    // ---- depth-only passes: sun, straight down, camera
    glEnable(GL_DEPTH_TEST);
    glDepthMask(1);
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    glBindFramebuffer(GL_FRAMEBUFFER, fShadow);
    glViewport(0, 0, SHADOW, SHADOW);
    glClear(GL_DEPTH_BUFFER_BIT);
    geometry(s, u.SM, false, false);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, fSky);
    glViewport(0, 0, SKYMAP, SKYMAP);
    glClear(GL_DEPTH_BUFFER_BIT);
    geometry(s, u.TM, false, false);
    glBindFramebuffer(GL_FRAMEBUFFER, fDepth);
    glViewport(0, 0, rW, rH);
    glClear(GL_DEPTH_BUFFER_BIT);
    geometry(s, u.VP, true, false);

    // ---- ambient occlusion
    glDisable(GL_DEPTH_TEST);
    bind(1, tDepth);
    fullscreen(pAO, fAO, rW / 2, rH / 2);
    bind(0, tAO);
    fullscreen(pBlur, fAO2, rW / 2, rH / 2);

    // ---- main pass, 4x MSAA
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, fMS);
    glViewport(0, 0, rW, rH);
    glClear(GL_DEPTH_BUFFER_BIT);
    bind(0, tShadow);
    bind(1, tSky);
    bind(2, tAO2);
    geometry(s, u.VP, true, true);
    glDepthFunc(GL_LEQUAL);
    glUseProgram(pSky.id);
    glBindVertexArray(vaoNone);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    // Clear panes go over everything solid, including the sky.
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(0);
    boxes(pPane, u.VP, (int)s.boxes.size() - s.windows, s.windows);
    glDepthMask(1);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fMS);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fHDR);
    glBlitFramebuffer(0, 0, rW, rH, 0, 0, rW, rH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glDisable(GL_DEPTH_TEST);

    // ---- particles
    if (!s.parts.empty()) {
        glBindVertexArray(vaoPart);
        glBindBuffer(GL_ARRAY_BUFFER, vbPart);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s.parts.size() * sizeof(PartInst)), s.parts.data(), GL_STREAM_DRAW);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glBindFramebuffer(GL_FRAMEBUFFER, fHDR);
        bind(1, tDepth);
        glUseProgram(pPart.id);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)s.parts.size());
        glDisable(GL_BLEND);
    }

    // ---- bloom
    for (int i = 0; i < NB; i++) {
        bind(0, i ? tB[i - 1] : tHDR);
        glUseProgram(pDown.id);
        glUniform4f(pDown.k, 1.0f / (i ? bw[i - 1] : rW), 1.0f / (i ? bh[i - 1] : rH), i ? 0.0f : 1.0f, 0);
        fullscreen(pDown, fB[i], bw[i], bh[i]);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = NB - 1; i > 0; i--) {
        bind(0, tB[i]);
        glUseProgram(pUp.id);
        glUniform4f(pUp.k, 1.0f / bw[i], 1.0f / bh[i], 0, 0);
        fullscreen(pUp, fB[i - 1], bw[i - 1], bh[i - 1]);
    }
    glDisable(GL_BLEND);

    // ---- tone map and HUD
    GLuint out = toScreen ? 0 : fOut;
    bind(0, tHDR);
    bind(1, tB[0]);
    glUseProgram(pPost.id);
    glUniform4f(pPost.k, s.flash, s.dim, 0, 0);
    fullscreen(pPost, out, W, H);
    if (!s.hud.empty()) {
        set(u.misc, V3(s.time, (float)W, (float)H), 0);  // the HUD is always drawn at full resolution
        glBufferData(GL_UNIFORM_BUFFER, sizeof u, &u, GL_STREAM_DRAW);
        glBindVertexArray(vaoHud);
        glBindBuffer(GL_ARRAY_BUFFER, vbHud);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s.hud.size() * sizeof(HudQuad)), s.hud.data(), GL_STREAM_DRAW);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_CULL_FACE);
        bind(0, tFont);
        glUseProgram(pHud.id);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)s.hud.size());
        glEnable(GL_CULL_FACE);
        glDisable(GL_BLEND);
    }
    if (timing) { glEndQuery(GL_TIME_ELAPSED); qHead++; }
}

void Renderer::readback(std::vector<unsigned char>& rgb) {
    std::vector<unsigned char> px((size_t)W * H * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fOut);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    rgb.resize((size_t)W * H * 3);
    for (size_t i = 0; i < (size_t)W * H; i++) memcpy(&rgb[i * 3], &px[i * 4], 3);
}

// ---------------------------------------------------------------- HUD

float Renderer::textWidth(float size, const std::string& t, int font) const {
    const FontFace* f = face(font);
    float w = 0;
    for (char c : t) if (c >= 32 && c < 127) w += f->g[c - 32].adv;
    return w * size / f->size;
}
void Renderer::text(Scene& s, float x, float y, float size, const std::string& t, V3 c, float a, float align, int font) const {
    const FontFace* f = face(font);
    float k = size / f->size;
    x -= textWidth(size, t, font) * align;
    float sh = std::max(1.0f, size * 0.06f);
    for (int pass = 0; pass < 2; pass++) {  // soft drop shadow, then the text
        float px = x + (pass ? 0 : sh), py = y + (pass ? 0 : sh);
        V3 col = pass ? c : V3(0.03f, 0.02f, 0.03f);
        for (char ch : t) {
            if (ch < 32 || ch >= 127) continue;
            const Glyph& g = f->g[ch - 32];
            if (g.w > 0)
                s.hud.push_back({px + g.l * k, py + g.t * k, g.w * k, g.h * k, g.x / 1024, g.y / 1024, (g.x + g.w) / 1024, (g.y + g.h) / 1024,
                                 col.x, col.y, col.z, a * (pass ? 1 : 0.55f), 1, 0, 0, 0});
            px += g.adv * k;
        }
    }
}
void Renderer::rect(Scene& s, float x, float y, float w, float h, V3 c, float a) { s.hud.push_back({x, y, w, h, 0, 0, 1, 1, c.x, c.y, c.z, a, 0, 0, 0, 0}); }
void Renderer::band(Scene& s, float x, float y, float w, float h, V3 c, float a) { s.hud.push_back({x, y, w, h, 0, 0, 1, 1, c.x, c.y, c.z, a, 4, 0, 0, 0}); }
void Renderer::ring(Scene& s, float cx, float cy, float r, float inner, float frac, V3 c, float a) {
    s.hud.push_back({cx - r, cy - r, 2 * r, 2 * r, 0, 0, 1, 1, c.x, c.y, c.z, a, 2, inner, frac, 0});
}
void Renderer::glow(Scene& s, float cx, float cy, float r, V3 c, float a) { s.hud.push_back({cx - r, cy - r, 2 * r, 2 * r, 0, 0, 1, 1, c.x, c.y, c.z, a, 3, 0, 0, 0}); }
