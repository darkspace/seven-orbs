#include "render.h"
#include <cstdio>
#include "shaders.h"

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

// The font atlas is compiled straight into the executable. #embed needs clang 19 or GCC 15.
#ifdef __clang__
#pragma clang diagnostic ignored "-Wc23-extensions"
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
        src.insert(src.begin(), COMMON);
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
    p.base = glGetUniformLocation(p.id, "base");
    return p;
}

GLuint Renderer::tex(int w, int h, GLenum fmt, GLenum filter, int samples) {
    GLuint t;
    glCreateTextures(samples ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D, 1, &t);
    if (samples) { glTextureStorage2DMultisample(t, samples, fmt, w, h, 1); return t; }
    glTextureStorage2D(t, 1, fmt, w, h);
    glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, (GLint)filter);
    glTextureParameteri(t, GL_TEXTURE_MAG_FILTER, (GLint)filter);
    glTextureParameteri(t, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(t, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
GLuint Renderer::fbo(GLuint color, GLuint depth) {
    GLuint f;
    glCreateFramebuffers(1, &f);
    if (color) glNamedFramebufferTexture(f, GL_COLOR_ATTACHMENT0, color, 0);
    else glNamedFramebufferDrawBuffer(f, GL_NONE);
    if (depth) glNamedFramebufferTexture(f, GL_DEPTH_ATTACHMENT, depth, 0);
    if (glCheckNamedFramebufferStatus(f, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "incomplete framebuffer\n"); ok = false; }
    return f;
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
    fprintf(stderr, "GPU: %s\n", (const char*)glGetString(GL_RENDERER));
    glCreateVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glCreateBuffers(1, &ubo);
    glCreateBuffers(1, &sbBox);
    glCreateBuffers(1, &sbPart);
    glCreateBuffers(1, &sbHud);

    pBox = build("box", {BOX_VS}, {LIGHTING, BOX_FS});
    pBoxD = build("box depth", {BOX_VS}, {"void main() {}"});
    pFrame = build("window frame", {BOX_VS}, {"#define FRAME\n", LIGHTING, BOX_FS});
    pFrameD = build("window frame depth", {BOX_VS}, {FRAME_DEPTH_FS});
    pPane = build("window pane", {BOX_VS}, {"#define PANE\n", LIGHTING, BOX_FS});
    pMesh = build("mesh", {MESH_VS}, {LIGHTING, MESH_FS});
    pMeshD = build("mesh depth", {MESH_VS}, {"void main() {}"});
    pGround = build("ground", {GROUND_VS}, {LIGHTING, GROUND_FS});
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
    glCreateBuffers(MESH_COUNT, meshBuf);
    for (int i = 0; i < MESH_COUNT; i++) {
        meshCount[i] = (int)m[i].size() / 8;
        glNamedBufferData(meshBuf[i], (GLsizeiptr)(m[i].size() * 4), m[i].data(), GL_STATIC_DRAW);
    }

    auto depthMap = [&](int n, GLenum fmt) {
        GLuint t = tex(n, n, fmt, GL_LINEAR);
        glTextureParameteri(t, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        return t;
    };
    tShadow = depthMap(SHADOW, GL_DEPTH_COMPONENT32F);
    fShadow = fbo(0, tShadow);
    tSky = depthMap(SKYMAP, GL_DEPTH_COMPONENT16);
    fSky = fbo(0, tSky);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glCreateTextures(GL_TEXTURE_2D, 1, &tFont);
    glTextureStorage2D(tFont, 5, GL_R8, 1024, 1024);
    glTextureSubImage2D(tFont, 0, 0, 0, 1024, 1024, GL_RED, GL_UNSIGNED_BYTE, fontBlob + 2 * sizeof(FontFace));
    glGenerateTextureMipmap(tFont);
    glTextureParameteri(tFont, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(tFont, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glCreateQueries(GL_TIME_ELAPSED, 4, query);
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    sunDir = norm(V3(-0.62f, 0.50f, 0.66f));
    return ok;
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
        GLuint t[] = {tDepth, tAO, tAO2, tMS, tMSD, tHDR}, f[] = {fDepth, fAO, fAO2, fMS, fHDR};
        glDeleteTextures(6, t);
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
    tMS = tex(rW, rH, GL_R11F_G11F_B10F, 0, 4);
    tMSD = tex(rW, rH, GL_DEPTH_COMPONENT32F, 0, 4);
    fMS = fbo(tMS, tMSD);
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
        gpuMs = gpuMs <= 0 || settle > 40 ? ms : mixf(gpuMs, ms, 0.06f);
    }
    if (settle > 0) { settle--; return; }
    if (!autoScale || gpuMs <= 0) return;
    float want = clampf(scale * std::sqrt(11.0f / gpuMs), 0.45f, 1.0f);
    if (want < scale * 0.93f || (want > scale * 1.15f) || (want == 1.0f && scale > 0.93f && scale < 1.0f && gpuMs < 9.0f)) {
        scale = want;
        targets();
    }
}

void Renderer::boxes(const Prog& p, const M4& M, int first, int count) {
    if (count <= 0) return;
    glUseProgram(p.id);
    glUniformMatrix4fv(p.M, 1, 0, M.m);
    glUniform1i(p.base, first);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 36, count);
}

void Renderer::geometry(const Scene& s, const M4& M, bool ground, bool shade) {
    const Prog& mesh = shade ? pMesh : pMeshD;
    if (ground) {
        const Prog& g = shade ? pGround : pGroundD;
        glUseProgram(g.id);
        glUniformMatrix4fv(g.M, 1, 0, M.m);
        glDrawArrays(GL_TRIANGLES, 0, 6);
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
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, meshBuf[m.mesh]);
        glDrawArrays(GL_TRIANGLES, 0, meshCount[m.mesh]);
    }
}

void Renderer::fullscreen(const Prog& p, GLuint target, int w, int h) {
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, w, h);
    glUseProgram(p.id);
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
    // ---- per-frame data
    pollTimer();
    bool timing = qHead - qTail < 4;
    if (timing) glBeginQuery(GL_TIME_ELAPSED, query[qHead & 3]);
    FrameUBO u{};
    M4 P = perspective(s.cam.fov, (float)W / H, 0.08f, 700);
    u.V = lookAt(s.cam.pos, s.cam.pos + s.cam.dir, {0, 1, 0});
    u.VP = lastVP = mul(P, u.V);
    u.iVP = inverse(u.VP);
    V3 c(-1, 3, 0);
    u.SM = mul(ortho(42, 42, 1, 190), lookAt(c + sunDir * 80, c, {0, 1, 0}));
    u.TM = mul(ortho(34, 34, 1, 60), lookAt({0, 40, 0}, {0, 0, 0}, {0, 0, -1}));
    auto set = [](float* d, V3 v, float w) { d[0] = v.x; d[1] = v.y; d[2] = v.z; d[3] = w; };
    int nl = std::min<int>(16, (int)s.lights.size());
    set(u.cam, s.cam.pos, 0);
    set(u.sunDir, sunDir, 0);
    set(u.sunCol, V3(3.7f, 2.45f, 1.45f), 0);
    set(u.misc, V3(s.time, (float)rW, (float)rH), (float)nl);
    set(u.proj, V3(P.m[0], P.m[5], P.m[10]), P.m[14]);
    for (int i = 0; i < nl; i++) { set(u.lp[i], s.lights[i].pos, s.lights[i].radius); set(u.lc[i], s.lights[i].color, s.lights[i].soft); }
    glNamedBufferData(ubo, sizeof u, &u, GL_STREAM_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
    glNamedBufferData(sbBox, (GLsizeiptr)(std::max<size_t>(1, s.boxes.size()) * sizeof(BoxInst)), s.boxes.empty() ? nullptr : s.boxes.data(), GL_STREAM_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, sbBox);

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
    glBindTextureUnit(0, tDepth);
    fullscreen(pAO, fAO, rW / 2, rH / 2);
    glBindTextureUnit(0, tAO);
    glBindTextureUnit(1, tDepth);
    fullscreen(pBlur, fAO2, rW / 2, rH / 2);

    // ---- main pass, 4x MSAA
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, fMS);
    glViewport(0, 0, rW, rH);
    glClear(GL_DEPTH_BUFFER_BIT);
    glBindTextureUnit(0, tShadow);
    glBindTextureUnit(1, tSky);
    glBindTextureUnit(2, tAO2);
    geometry(s, u.VP, true, true);
    glDepthFunc(GL_LEQUAL);
    glUseProgram(pSky.id);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    // Clear panes go over everything solid, including the sky.
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(0);
    boxes(pPane, u.VP, (int)s.boxes.size() - s.windows, s.windows);
    glDepthMask(1);
    glDisable(GL_BLEND);
    glBlitNamedFramebuffer(fMS, fHDR, 0, 0, rW, rH, 0, 0, rW, rH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glDisable(GL_DEPTH_TEST);

    // ---- particles
    if (!s.parts.empty()) {
        glNamedBufferData(sbPart, (GLsizeiptr)(s.parts.size() * sizeof(PartInst)), s.parts.data(), GL_STREAM_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, sbPart);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glBindFramebuffer(GL_FRAMEBUFFER, fHDR);
        glBindTextureUnit(0, tDepth);
        glUseProgram(pPart.id);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)s.parts.size());
        glDisable(GL_BLEND);
    }

    // ---- bloom
    for (int i = 0; i < NB; i++) {
        glBindTextureUnit(0, i ? tB[i - 1] : tHDR);
        glUseProgram(pDown.id);
        glUniform4f(pDown.k, 1.0f / (i ? bw[i - 1] : rW), 1.0f / (i ? bh[i - 1] : rH), i ? 0.0f : 1.0f, 0);
        fullscreen(pDown, fB[i], bw[i], bh[i]);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = NB - 1; i > 0; i--) {
        glBindTextureUnit(0, tB[i]);
        glUseProgram(pUp.id);
        glUniform4f(pUp.k, 1.0f / bw[i], 1.0f / bh[i], 0, 0);
        fullscreen(pUp, fB[i - 1], bw[i - 1], bh[i - 1]);
    }
    glDisable(GL_BLEND);

    // ---- tone map and HUD
    GLuint out = toScreen ? 0 : fOut;
    glBindTextureUnit(0, tHDR);
    glBindTextureUnit(1, tB[0]);
    glUseProgram(pPost.id);
    glUniform4f(pPost.k, s.flash, s.dim, 0, 0);
    fullscreen(pPost, out, W, H);
    if (!s.hud.empty()) {
        set(u.misc, V3(s.time, (float)W, (float)H), 0);  // the HUD is always drawn at full resolution
        glNamedBufferData(ubo, sizeof u, &u, GL_STREAM_DRAW);
        glNamedBufferData(sbHud, (GLsizeiptr)(s.hud.size() * sizeof(HudQuad)), s.hud.data(), GL_STREAM_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, sbHud);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_CULL_FACE);
        glBindTextureUnit(0, tFont);
        glUseProgram(pHud.id);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)s.hud.size());
        glEnable(GL_CULL_FACE);
        glDisable(GL_BLEND);
    }
    if (timing) { glEndQuery(GL_TIME_ELAPSED); qHead++; }
}

void Renderer::readback(std::vector<unsigned char>& rgb) {
    rgb.resize((size_t)W * H * 3);
    glBindFramebuffer(GL_FRAMEBUFFER, fOut);
    glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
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
