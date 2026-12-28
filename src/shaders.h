// GLSL sources, written in the subset shared by desktop GLSL 3.30 and WebGL 2 / GLSL ES 3.00:
// no storage buffers, no layout(binding), no implicit int-to-float conversion.
// A header and COMMON are prepended to every shader. Texture units are fixed by name in Renderer::build().
#pragma once

static const char* HEAD_GL = "#version 330 core\n";
static const char* HEAD_ES = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler2DShadow;\n";
static const char* COMMON = R"(
layout(std140) uniform Frame {
    mat4 VP, SM, TM, iVP, V;
    vec4 cam;      // xyz, w = 1 when drawing depth only
    vec4 sunDir, sunCol;   // w: kind of land (see terrain.h), sea level
    vec4 misc;     // time, width, height, light count
    vec4 proj;     // P[0][0], P[1][1], P[2][2], P[3][2]
    vec4 lp[16];   // xyz, radius
    vec4 lc[16];
};
float hash1(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float dither(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }  // per pixel; hash1 repeats on some rows
float hash3(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash1(i), hash1(i + vec2(1, 0)), f.x), mix(hash1(i + vec2(0, 1)), hash1(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) { float a = 0.5, s = 0.0; for (int i = 0; i < 4; i++) { s += a * noise(p); p = p * 2.03 + 17.1; a *= 0.5; } return s; }
vec3 skyBase(vec3 d) {
    float h = clamp(d.y, 0.0, 1.0);
    float toSun = dot(normalize(d.xz + 1e-5), normalize(sunDir.xz)) * 0.5 + 0.5;
    vec3 zen = vec3(0.10, 0.17, 0.38), hor = mix(vec3(0.42, 0.33, 0.48), vec3(1.25, 0.62, 0.30), toSun * toSun);
    vec3 c = mix(hor, zen, 1.0 - exp(-h * 4.2));
    float s = max(dot(d, sunDir.xyz), 0.0);
    return c + vec3(1.0, 0.5, 0.2) * (0.35 * pow(s, 8.0) + 0.5 * pow(s, 64.0));
}
)";

static const char* LIGHTING = R"(
uniform sampler2DShadow shadowTex;
uniform sampler2DShadow skyTex;
uniform sampler2D aoTex;
float sunShadow(vec3 P, vec3 N) {
    vec3 q = (SM * vec4(P + N * 0.05, 1)).xyz * 0.5 + 0.5;
    if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998))) || q.z > 0.998) return 1.0;
    float a = 6.2831 * dither(gl_FragCoord.xy), s = 0.0;
    mat2 R = mat2(cos(a), sin(a), -sin(a), cos(a));
    for (int i = 0; i < 12; i++) {
        float r = sqrt((float(i) + 0.5) / 12.0), t = float(i) * 2.39996;
        s += texture(shadowTex, vec3(q.xy + R * vec2(cos(t), sin(t)) * r * 0.00075, q.z - 0.0004));
    }
    return s / 12.0;
}
// How much open sky a point sees, from a depth map rendered straight down.
float skyVis(vec3 P, vec3 N) {
    vec3 q = (TM * vec4(P + N * 0.12 + vec3(0, 0.1, 0), 1)).xyz * 0.5 + 0.5;
    if (any(lessThan(q.xy, vec2(0.01))) || any(greaterThan(q.xy, vec2(0.99)))) return 1.0;
    float a = 6.2831 * dither(gl_FragCoord.yx + 3.7), s = 0.0;
    mat2 R = mat2(cos(a), sin(a), -sin(a), cos(a));
    for (int i = 0; i < 10; i++) {
        float r = sqrt((float(i) + 0.5) / 10.0), t = float(i) * 2.39996;
        s += texture(skyTex, vec3(q.xy + R * vec2(cos(t), sin(t)) * r * 0.032 + N.xz * vec2(1, -1) * 0.012, q.z));
    }
    return s / 10.0;
}
vec3 lit(vec3 P, vec3 N, vec3 alb, float gloss, float metal) {
    vec3 V = normalize(cam.xyz - P);
    float ao = texture(aoTex, gl_FragCoord.xy / misc.yz).r;
    float nl = max(dot(N, sunDir.xyz), 0.0);
    float sh = nl > 0.0 ? sunShadow(P, N) : 0.0;
    float vis = mix(0.55, 1.0, skyVis(P, N));   // the floor is the indoor light, bright enough to see rooms through the windows
    vec3 amb = mix(vec3(0.20, 0.15, 0.13), vec3(0.34, 0.37, 0.56), N.y * 0.5 + 0.5);
    amb += vec3(0.30, 0.17, 0.10) * max(dot(N, normalize(vec3(sunDir.x, 0.1, sunDir.z))), 0.0);
    vec3 diff = alb * (1.0 - metal);
    vec3 c = diff * (amb * ao * vis + sunCol.rgb * nl * sh);
    vec3 H = normalize(V + sunDir.xyz);
    float p = exp2(gloss * 9.0 + 1.0);
    vec3 F0 = mix(vec3(0.04), alb, metal);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - max(dot(V, H), 0.0), 5.0);
    c += F * sunCol.rgb * nl * sh * (p + 8.0) / 25.0 * pow(max(dot(N, H), 0.0), p);
    vec3 R = reflect(-V, N);
    float fr = pow(1.0 - max(dot(N, V), 0.0), 5.0);
    c += (F0 + (1.0 - F0) * fr * gloss) * skyBase(normalize(vec3(R.x, max(R.y, 0.02), R.z))) * ao * vis * mix(0.25, 1.0, gloss) * mix(1.0, 0.35, step(R.y, 0.0));
    for (int i = 0; i < int(misc.w); i++) {
        vec3 L = lp[i].xyz - P;
        float d2 = dot(L, L), r = lp[i].w;
        float at = max(1.0 - d2 / (r * r), 0.0);
        c += diff * lc[i].rgb * at * at / (lc[i].w + d2) * (max(dot(N, L * inversesqrt(d2 + 1e-4)), 0.0) * 0.85 + 0.15);
    }
    return c;
}
vec3 fog(vec3 c, vec3 P) {
    vec3 d = P - cam.xyz; float l = length(d);
    float f = 1.0 - exp(-max(l - 25.0, 0.0) * 0.0045);
    return mix(c, skyBase(normalize(vec3(d.x, max(d.y, 0.0) + 0.02 * l, d.z))) * 0.8, f);
}
)";

static const char* BOX_VS = R"(
layout(location = 0) in vec4 a;    // per instance: position, seed
layout(location = 1) in vec4 q;    // rotation
layout(location = 2) in vec4 h;    // half size, material
layout(location = 3) in vec4 r;    // rest position, inner face
layout(location = 4) in uvec4 c;   // colour, inner colour, flags, fade (float bits)
uniform mat4 M;
out vec3 lpos; out vec3 wpos;
flat out vec3 ln;
flat out float iseed; flat out vec4 iq; flat out vec4 ih; flat out vec4 ir; flat out uvec3 ic;
vec3 rot(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
void main() {
    int f = gl_VertexID / 6, k = gl_VertexID % 6;
    vec2 u = vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0);
    int ax = f / 2; float s = (f & 1) == 0 ? 1.0 : -1.0;
    vec3 p; p[ax] = s; p[(ax + 1) % 3] = u.x * s; p[(ax + 2) % 3] = u.y;
    ln = vec3(0); ln[ax] = s;
    lpos = p * h.xyz;
    wpos = a.xyz + rot(q, lpos * uintBitsToFloat(c.w));
    iseed = a.w; iq = q; ih = h; ir = r; ic = c.xyz;
    gl_Position = M * vec4(wpos, 1);
}
)";

static const char* BOX_FS = R"(
in vec3 lpos; in vec3 wpos;
flat in vec3 ln;
flat in float iseed; flat in vec4 iq; flat in vec4 ih; flat in vec4 ir; flat in uvec3 ic;
out vec4 o;
vec3 rot(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
float ln1(float x, float p, float hw) {   // anti-aliased line at every multiple of p
    float d = abs(fract(x / p + 0.5) - 0.5) * p, w = fwidth(x) * 0.8 + 1e-4;
    return mix(1.0 - smoothstep(hw - w, hw + w, d), 2.0 * hw / p, clamp(w / (p * 0.4), 0.0, 1.0));
}
vec3 lin(uint c) { vec3 v = vec3(float(c & 255u), float((c >> 8) & 255u), float((c >> 16) & 255u)) / 255.0; return v * v; }
void main() {
    int mat = int(ih.w + 0.5), inF = int(ir.w);
    vec3 half_ = ih.xyz, col = lin(ic.x), rp = lpos + ir.xyz;
    int ax = abs(ln.x) > 0.5 ? 0 : abs(ln.y) > 0.5 ? 1 : 2;
    int face = ax * 2 + (ln[ax] > 0.0 ? 0 : 1);
    vec2 uv = ax == 0 ? rp.zy : ax == 1 ? rp.xz : rp.xy;
    vec2 luv = ax == 0 ? lpos.zy : ax == 1 ? lpos.xz : lpos.xy;
    float px = length(fwidth(uv)), detail = clamp(1.0 - px * 12.0, 0.0, 1.0);
    float gloss = 0.15, metal = 0.0; vec3 emit = vec3(0);
    // rounded edges
    vec3 n = ln, e = half_ - abs(lpos);
    float bev = mat >= 15 ? 0.012 : mat == 9 ? 0.02 : 0.03, minE = 1e3;
    for (int k = 0; k < 3; k++) if (k != ax) { n[k] = sign(lpos[k]) * clamp(1.0 - e[k] / bev, 0.0, 1.0) * 0.8 * detail; minE = min(minE, e[k]); }
    float grain = noise(uv * 22.0 + iseed * 40.0) - 0.5;

    if (inF == face) {                                   // plastered / papered indoor side
        vec3 w = lin(ic.y);
        float stripe = ax == 1 ? 0.0 : smoothstep(-0.1, 0.1, sin(uv.x * 25.1)) * detail;
        col = w * (0.92 + 0.12 * stripe) * (1.0 + 0.10 * grain);
        n = ln;
    } else if (mat == 0) {                               // brick
        float row = floor(uv.y / 0.125), u = uv.x + 0.125 * mod(row, 2.0);
        if (ax == 1) { row = floor(uv.y / 0.125); }
        float m = max(ln1(uv.y, 0.125, 0.007), ln1(u, 0.25, 0.007));
        float h = hash1(vec2(floor(u / 0.25), row) + float(ax) * 7.0) - 0.5;
        col *= 1.0 + 0.45 * h * detail + 0.35 * grain * detail;
        col = mix(col, vec3(0.36, 0.33, 0.29) * 0.8, m * 0.75);
        col *= 0.88 + 0.24 * fbm(uv * 0.35);
        n += vec3(0.0, m * 0.0, 0.0);
    } else if (mat == 1 || mat == 8) {                   // stone
        col *= 0.82 + 0.36 * fbm(uv * 3.1 + iseed * 9.0) + 0.2 * grain * detail;
        col *= 1.0 - 0.35 * (1.0 - smoothstep(0.0, 0.02, minE)) * detail;
    } else if (mat == 2) {                               // interior wall
        col *= ax == 1 ? 1.0 : 0.94 + 0.1 * smoothstep(-0.1, 0.1, sin(uv.x * 25.1)) * detail;
        col *= 1.0 + 0.1 * grain;
    } else if (mat == 3 || mat == 4 || mat == 7 || mat == 12) {       // timber
        vec2 g = half_.x > half_.z ? uv : uv.yx;
        if (mat == 4) { float b = ln1(g.y, 0.2, 0.004); float h = hash1(vec2(floor(g.y / 0.2), iseed * 50.0)); col *= (0.85 + 0.35 * h) * (1.0 - 0.6 * b); gloss = 0.45; }
        col *= 1.0 + 0.35 * (noise(vec2(g.x * 3.0, g.y * 60.0) + iseed * 31.0) - 0.5) * detail;
        if (mat == 7 || mat == 12) gloss = 0.4;
    } else if (mat == 5) {                               // roof slates
        bool alongX = abs(iq.x) > abs(iq.z);
        vec2 t = alongX ? vec2(lpos.x + ir.x, lpos.z) : vec2(lpos.z + ir.z, lpos.x);
        float edge = alongX ? half_.z : half_.x;
        float v = (t.y + edge) / (2.0 * edge) * 4.0, row = floor(v), u = t.x + 0.14 * mod(row, 2.0);
        if (ax == 1) {
            float h = hash1(vec2(floor(u / 0.28), row) + iseed * 13.0);
            col *= 0.75 + 0.5 * h * detail + 0.25 * (1.0 - detail);
            col *= 1.0 - 0.5 * ln1(u, 0.28, 0.006);
            float d = abs(fract(v + 0.5) - 0.5), w = fwidth(v);
            col *= 1.0 - 0.55 * (1.0 - smoothstep(0.03, 0.05 + w, d)) * clamp(1.0 - w * 2.0, 0.0, 1.0);
            n.xz = vec2(0);
        }
        gloss = 0.35;
    } else if (mat == 6) {                               // window: painted frame round a clear pane
        n = ln;
#ifdef PANE
        if (minE < 0.045) discard;
        vec3 N = rot(iq, ln), V = normalize(cam.xyz - wpos);
        float fr = pow(1.0 - max(dot(N, V), 0.0), 5.0);
        vec3 c = lit(wpos, N, vec3(0.0), 0.95, 0.0) * 0.8;
        float a = 0.07 + 0.5 * fr, old = smoothstep(0.6, 0.7, col.r);        // the conservatory's wavy old glass catches more of the sky
        if (old > 0.0) {
            vec3 R = reflect(-V, normalize(N + 0.05 * vec3(noise(uv * 3.0 + iseed * 9.0) - 0.5, noise(uv * 3.0 + 7.0 + iseed * 9.0) - 0.5, iseed - 0.5)));
            c += old * (0.13 + 0.4 * fr) * skyBase(normalize(vec3(R.x, max(R.y, 0.03), R.z)));
            a += 0.06 * old;
        }
        o = vec4(c, a);   // reflections over a faint tint
        return;
#endif
#ifdef FRAME
        if (minE >= 0.045) discard;
#endif
        col *= vec3(1.27, 1.18, 1.02); gloss = 0.2;
    } else if (mat == 9) {                               // orb chest
        col *= 1.0 + 0.4 * (noise(vec2(uv.x * 4.0, uv.y * 50.0)) - 0.5);
        float band = 1.0 - smoothstep(0.035, 0.045, minE);
        col = mix(col, vec3(0.75, 0.50, 0.16), band); metal = band * 0.8; gloss = mix(0.4, 0.75, band);
        if ((ic.z & 1u) == 1u) emit = vec3(0.10, 0.95, 0.85) * band * (1.2 + 0.8 * sin(misc.x * 3.0));
    } else if (mat == 10) {                              // foliage
        float f = noise(uv * 9.0 + iseed * 20.0) * 0.6 + noise(uv * 23.0) * 0.4;
        col *= 0.45 + 1.1 * f; n += (vec3(hash3(floor(rp * 11.0)), hash3(floor(rp * 11.0) + 5.0), hash3(floor(rp * 11.0) + 9.0)) - 0.5) * 0.9 * detail;
    } else if (mat == 14) {                              // sailcloth, sewn in strips
        col *= (0.90 + 0.16 * fbm(rp.xy * 1.3 + rp.z)) * (1.0 - 0.25 * ln1(luv.x, 0.45, 0.008) * detail) * (1.0 + 0.12 * grain * detail);
        n = ln; gloss = 0.05;
    } else if (mat == 13) {                              // bronze
        col *= 0.85 + 0.3 * fbm(rp.xy * 6.0 + rp.z * 4.0); gloss = 0.62; metal = 0.75;
    } else if (mat == 15) {                              // car body: glossy paint, or chrome if it is pale grey
        float chrome = step(0.5, col.r) * step(0.5, col.b);
        gloss = 0.92; metal = 0.9 * chrome;
        if (col.r > 0.9) emit = col * 0.9;               // lamps
    } else if (mat == 16) { col *= 1.0 + 0.3 * grain; gloss = 0.1;
    } else if (mat == 17) { col *= 0.94 + 0.12 * fbm(uv * 5.0 + iseed * 9.0); gloss = 0.55;   // painted iron
    } else if (mat == 18) {                              // water in a basin
        vec2 p = wpos.xz * 5.0; float t = misc.x;
        vec2 g = vec2(noise(p + t * vec2(1.3, 0.9)), noise(p + 40.0 - t * vec2(0.8, 1.2))) - 0.5;
        float ring = sin(length(wpos.xz) * 16.0 - t * 7.0) * 0.10;
        vec3 N = normalize(vec3(g.x * 0.34 + ring * 0.6, 1.0, g.y * 0.34 + ring * 0.6)), V = normalize(cam.xyz - wpos), R = reflect(-V, N);
        float fr = 0.04 + 0.75 * pow(1.0 - max(dot(N, V), 0.0), 4.0);
        vec3 c = lit(wpos, N, vec3(0.05, 0.16, 0.17), 0.95, 0.0) + fr * 0.7 * skyBase(normalize(vec3(R.x, abs(R.y) + 0.05, R.z)));
        o = vec4(fog(c, wpos), 1);
        return;
    } else { col *= 1.0 + 0.2 * grain; gloss = 0.5; metal = 0.6; }
    int hurt = int((ic.z >> 1) & 3u);                    // a cracked floor
    if (hurt > 0) {
        vec2 q = uv * 3.1 + iseed * 30.0; q += 0.5 * vec2(noise(q * 2.0), noise(q * 2.0 + 9.0));
        float a = abs(noise(q) - 0.5), b = abs(noise(q * 1.9 + 17.0) - 0.5), w = 0.009 * float(hurt) + px * 1.2;
        col *= 1.0 - 0.85 * max(1.0 - smoothstep(w * 0.5, w, a), hurt > 1 ? 1.0 - smoothstep(w * 0.4, w * 0.8, b) : 0.0);
        col *= 1.0 - 0.10 * float(hurt);
    }

    vec3 N = normalize(rot(iq, normalize(n)));
    o = vec4(fog(lit(wpos, N, col, gloss, metal) + emit, wpos), 1);
}
)";

// Depth-only pass for windows: the frame casts shadows, the pane lets light through.
static const char* FRAME_DEPTH_FS = R"(
in vec3 lpos; flat in vec3 ln; flat in vec4 ih;
void main() {
    vec3 e = ih.xyz - abs(lpos) + abs(ln) * 1e3;
    if (min(e.x, min(e.y, e.z)) >= 0.045) discard;
}
)";

static const char* MESH_VS = R"(
layout(location = 0) in vec4 p;
layout(location = 1) in vec4 n;
uniform mat4 M, model;
out vec3 wpos; out vec3 nrm; out vec3 lpos;
void main() {
    lpos = p.xyz;
    wpos = (model * vec4(p.xyz, 1)).xyz;
    nrm = mat3(model) * n.xyz;
    gl_Position = M * vec4(wpos, 1);
}
)";
static const char* MESH_FS = R"(
in vec3 wpos; in vec3 nrm; in vec3 lpos;
uniform vec4 color;   // rgb, gloss
uniform vec4 extra;   // emissive rgb, metal
out vec4 o;
void main() {
    vec3 N = normalize(nrm), V = normalize(cam.xyz - wpos);
    vec3 c = lit(wpos, N, color.rgb * color.rgb * (0.9 + 0.2 * noise(lpos.xy * 9.0 + lpos.z * 5.0)), color.a, extra.w);
    if (dot(extra.rgb, vec3(1)) > 0.0) {
        float f = 1.0 - max(dot(N, V), 0.0), sw = fbm(lpos.xy * 5.0 + lpos.z * 4.0 + misc.x * 0.8);
        c += extra.rgb * (0.7 + 2.2 * f * f + 1.4 * sw);
    }
    o = vec4(fog(c, wpos), 1);
}
)";

static const char* GROUND_VS = R"(
layout(location = 0) in vec4 a;   // x, height, z, metres inland of the waterline
layout(location = 1) in vec4 b;   // normal
uniform mat4 M;
uniform vec4 k;                   // x: 1 = the surface of the sea
out vec3 wpos; out vec3 nrm; out float shore; out float deep;
void main() {
    wpos = vec3(a.x, mix(a.y, sunCol.w, k.x), a.z);
    nrm = b.xyz; shore = a.w; deep = sunCol.w - a.y;
    gl_Position = M * vec4(wpos, 1);
}
)";
static const char* GROUND_FS = R"(
in vec3 wpos; in vec3 nrm; in float shore; in float deep;
out vec4 o;
vec3 lawn(vec2 p, float det) {
    float big = fbm(p * 0.07), mid = fbm(p * 0.6), fine = noise(p * 14.0) * 0.6 + noise(p * vec2(41.0, 37.0)) * 0.4;
    vec3 g = mix(vec3(0.045, 0.085, 0.022), vec3(0.12, 0.13, 0.04), big * 0.7 + mid * 0.4);
    g *= 0.75 + 0.6 * mix(0.5, fine, det);
    float stripe = sin(p.x * 1.57) * 0.5 + 0.5; g *= 0.94 + 0.12 * smoothstep(0.4, 0.6, stripe);
    // gravel drive up to the porch and round the house
    float w = 0.35 * (fbm(p * 1.3) - 0.5);
    float path = 1.0 - smoothstep(1.9, 2.15, abs(p.x) + w);
    path *= smoothstep(9.0, 9.6, p.y);
    float ring = 1.0 - smoothstep(1.6, 1.9, abs(length(p * vec2(0.8, 1.0) - vec2(0, 2.0)) - 24.0) + w);
    path = max(path * step(p.y, 60.0), ring);
    vec2 bay = (p - vec2(4.0, 14.5)) / vec2(5.2, 3.7);   // where the car is parked
    path = max(path, 1.0 - smoothstep(0.92, 1.04, length(bay) + w * 0.25));
    vec3 gr = vec3(0.30, 0.25, 0.19) * (0.7 + 0.6 * mix(0.5, noise(p * 19.0) * 0.5 + noise(p * 47.0) * 0.5, det));
    return mix(g, gr, path);
}
float seg(vec2 p, vec2 a, vec2 b) { vec2 d = b - a; return length(p - a - d * clamp(dot(p - a, d) / dot(d, d), 0.0, 1.0)); }
vec3 cape(vec2 p, float det, out float rock) {       // rough grass on top, bare rock at the edge
    float big = fbm(p * 0.09), mid = fbm(p * 0.7), fine = noise(p * 13.0) * 0.6 + noise(p * vec2(39.0, 35.0)) * 0.4;
    vec3 g = mix(vec3(0.060, 0.080, 0.024), vec3(0.17, 0.15, 0.055), big * 0.8 + mid * 0.45) * (0.7 + 0.7 * mix(0.5, fine, det));
    float w = 0.5 * (fbm(p * 1.3) - 0.5);
    float d = min(min(seg(p, vec2(0, 70), vec2(0, 13)), seg(p, vec2(0, 13), vec2(-6, 5.5))), seg(p, vec2(0, 13), vec2(5.4, 4.5)));
    vec3 dirt = vec3(0.27, 0.21, 0.14) * (0.7 + 0.6 * mix(0.5, noise(p * 19.0) * 0.5 + noise(p * 47.0) * 0.5, det));
    g = mix(g, dirt, 1.0 - smoothstep(0.85, 1.25, d + w));
    float band = fbm(vec2(wpos.y * 2.6 + fbm(p * 0.4) * 2.0, 3.0));
    vec3 r = mix(vec3(0.10, 0.095, 0.09), vec3(0.26, 0.23, 0.19), band) * (0.65 + 0.7 * fbm(p * 2.3 + wpos.y * 1.7));
    r *= mix(0.45, 1.0, smoothstep(0.1, 0.9, wpos.y - sunCol.w));      // wet at the bottom
    rock = smoothstep(3.6, 2.7, shore + 1.6 * (mid - 0.5));
    return mix(g, r, rock);
}
vec3 beach(vec2 p, float det, out float wet) {       // sand, darker where the waves reach, with grass on the dunes
    float grain = noise(p * 31.0) * 0.5 + noise(p * 67.0) * 0.5, soft = fbm(p * 0.35);
    vec3 c = mix(vec3(0.42, 0.32, 0.19), vec3(0.54, 0.43, 0.27), soft) * (0.86 + 0.28 * mix(0.5, grain, det));
    c *= 0.95 + 0.10 * smoothstep(-0.3, 0.3, sin(p.y * 4.0 + 3.0 * fbm(p * 0.5) + p.x * 0.6)) * det;
    float shell = step(0.994, hash1(floor(p * 24.0))) * smoothstep(0.75, 0.95, det);
    c = mix(c, vec3(0.70, 0.64, 0.55), shell * 0.5);
    wet = smoothstep(3.6, 1.2, shore + 1.3 * (noise(p * 0.5) - 0.5) + 0.5 * sin(misc.x * 0.55));
    c *= mix(1.0, 0.48, wet);
    float tuft = smoothstep(0.42, 0.62, fbm(p * 0.5 + 7.0) + 0.022 * (p.y - 31.0));
    vec3 g = mix(vec3(0.10, 0.12, 0.04), vec3(0.26, 0.24, 0.10), noise(p * vec2(21.0, 17.0)));
    return mix(c, g, tuft * smoothstep(0.35, 0.6, mix(0.6, noise(p * 6.0), det)));
}
vec3 garden(vec2 p, float det) {                     // striped lawn, gravel walks with stone edges, round flower beds
    float big = fbm(p * 0.07), fine = noise(p * 14.0) * 0.6 + noise(p * vec2(41.0, 37.0)) * 0.4;
    vec3 g = mix(vec3(0.050, 0.100, 0.024), vec3(0.085, 0.135, 0.036), big) * (0.75 + 0.6 * mix(0.5, fine, det));
    vec2 s = smoothstep(-0.12, 0.12, sin(p * 1.57)); g *= mix(1.0, 0.86 + 0.14 * s.x + 0.12 * s.y, smoothstep(90.0, 35.0, length(p)));
    vec2 a = abs(p), q = a - vec2(15.7, 3.1);
    float house = min(length(p) - 7.4, length(max(q, 0.0)) + min(max(q.x, q.y), 0.0));
    float d = house - 2.1;                                          // walk round the building
    d = min(d, p.y > 0.0 ? a.x - 1.7 : 1e3);                        // up to the front door
    d = min(d, length(p - vec2(0, 21)) - 5.0);                      // round place where the player starts
    d = min(d, max(abs(p.y - 21.0) - 1.1, a.x - 40.0));
    float bed = length(vec2(a.x - 7.6, p.y - 14.2)) - 2.7;
    vec3 gr = vec3(0.40, 0.33, 0.24) * (0.72 + 0.56 * mix(0.5, noise(p * 19.0) * 0.5 + noise(p * 47.0) * 0.5, det));
    vec3 kerb = vec3(0.48, 0.45, 0.39) * (0.8 + 0.4 * noise(p * 7.0));
    float px = fwidth(p.x) + fwidth(p.y) + 0.01;
    g = mix(g, vec3(0.075, 0.048, 0.030) * (0.6 + 0.8 * fine), 1.0 - smoothstep(-px, px, bed));
    g = mix(g, gr, 1.0 - smoothstep(-px, px, d));
    return mix(g, kerb, 1.0 - smoothstep(0.09 - px * 0.5, 0.09 + px, min(abs(d), abs(bed))));
}
void main() {
    vec2 p = wpos.xz;
    float d = length(cam.xyz - wpos), det = clamp(1.0 - d / 70.0, 0.0, 1.0), x = 0.0, gloss = 0.08, rough = 0.35;
    int kind = int(sunDir.w + 0.5);
    vec3 c;
    if (kind == 0) c = lawn(p, det);
    else if (kind == 1) { c = cape(p, det, x); rough = mix(0.35, 1.3, x); }
    else if (kind == 3) c = garden(p, det);
    else { c = beach(p, det, x); gloss = mix(0.05, 0.55, x); rough = mix(0.22, 0.05, x); }
    vec3 N = normalize(normalize(nrm) + vec3(noise(p * 9.0) - 0.5, 0, noise(p * 9.0 + 31.0) - 0.5) * rough * det);
    o = vec4(fog(lit(wpos, N, c, gloss, 0.0), wpos), 1);
}
)";
static const char* WATER_FS = R"(
in vec3 wpos; in vec3 nrm; in float shore; in float deep;
out vec4 o;
float swell(vec2 p) {
    float t = misc.x;
    return noise(p * 0.22 + vec2(t * 0.25, t * 0.18)) * 1.5 + noise(p * 0.7 - vec2(t * 0.35, -t * 0.3)) * 0.5 + noise(p * 2.3 + vec2(t * 0.8, -t * 0.5)) * 0.13;
}
void main() {
    vec2 p = wpos.xz;
    float d = length(cam.xyz - wpos), t = misc.x, e = 0.12 + d * 0.004, h = swell(p);
    vec3 N = normalize(vec3(h - swell(p + vec2(e, 0)), e / 0.42 * (1.0 + d * 0.012), h - swell(p + vec2(0, e))));
    vec3 V = normalize(cam.xyz - wpos), R = reflect(-V, N), H = normalize(V + sunDir.xyz);
    float fr = 0.02 + 0.80 * pow(1.0 - max(dot(N, V), 0.0), 4.0), sh = sunShadow(wpos, vec3(0, 1, 0));
    float shallow = exp(-max(deep, 0.0) * 1.1);
    vec3 body = mix(vec3(0.010, 0.045, 0.065), sunDir.w > 1.5 ? vec3(0.16, 0.21, 0.15) : vec3(0.03, 0.12, 0.12), shallow);
    vec3 light = vec3(0.34, 0.37, 0.56) + sunCol.rgb * sunDir.y * sh;
    vec3 c = body * light + fr * skyBase(normalize(vec3(R.x, abs(R.y) + 0.04, R.z)));
    c += sunCol.rgb * sh * 2.2 * pow(max(dot(N, H), 0.0), 260.0);
    // foam: a churning edge where the water meets the land, and lines of surf rolling in
    float out_ = -shore, n = fbm(p * 0.9 + vec2(t * 0.15, -t * 0.1)), bits = fbm(p * 3.1 - t * 0.2);
    float edge = 1.0 - smoothstep(0.2, 1.7 + 0.5 * sin(t * 0.8 + n * 5.0), out_ + 1.2 * (n - 0.5));
    float roll = sin(out_ * 0.85 + t * 0.75 + n * 5.0);
    float surf = smoothstep(0.80, 0.98, roll) * smoothstep(13.0, 3.0, out_) * (sunDir.w > 1.5 ? 1.0 : 0.6);
    float foam = clamp(edge + surf, 0.0, 1.0) * smoothstep(0.30, 0.62, bits + 0.25 * edge);
    c = mix(c, vec3(0.62, 0.64, 0.66) * light * 0.75, foam * 0.85);
    o = vec4(fog(c, wpos), 1);
}
)";

static const char* TRI_VS = R"(
out vec2 uv;
void main() { uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(uv * 2.0 - 1.0, 1.0, 1.0); }
)";
static const char* SKY_FS = R"(
in vec2 uv; out vec4 o;
void main() {
    vec4 p = iVP * vec4(uv * 2.0 - 1.0, 1, 1);
    vec3 d = normalize(p.xyz / p.w - cam.xyz);
    vec3 c = skyBase(d);
    float s = dot(d, sunDir.xyz);
    c += vec3(9.0, 5.5, 2.6) * smoothstep(0.99955, 0.9998, s);
    if (d.y > 0.0) {
        vec2 q = d.xz / (d.y + 0.16) * 1.1 + vec2(misc.x * 0.004, 0);
        float cl = smoothstep(0.48, 0.80, fbm(q) + 0.18 * fbm(q * 3.7));
        vec3 cc = mix(vec3(0.42, 0.33, 0.45), vec3(1.5, 0.78, 0.45), pow(max(s, 0.0), 1.5) * 0.7 + 0.25);
        c = mix(c, cc, cl * 0.75 * smoothstep(0.01, 0.14, d.y));
    }
    float a = atan(d.x, d.z);   // distant hills
    float hill = 0.035 + 0.045 * fbm(vec2(a * 3.0, 2.0)) + 0.012 * noise(vec2(a * 60.0, 5.0));
    float hill2 = 0.02 + 0.04 * fbm(vec2(a * 5.0, 9.0)) + 0.010 * noise(vec2(a * 110.0, 1.0));
    float inland = 1.0;
    if (sunDir.w > 0.5 && sunDir.w < 2.5) { inland = smoothstep(-0.05, 0.75, normalize(d.xz).y); hill *= inland; hill2 *= inland; }  // open sea the other way
    float seen = smoothstep(0.0, 0.1, inland);
    c = mix(c, skyBase(vec3(d.x, 0.02, d.z)) * vec3(0.42, 0.42, 0.52), seen * smoothstep(hill + 0.002, hill, d.y));
    c = mix(c, skyBase(vec3(d.x, 0.02, d.z)) * vec3(0.20, 0.22, 0.24), seen * smoothstep(hill2 + 0.002, hill2, d.y));
    o = vec4(c, 1);
}
)";

static const char* AO_FS = R"(
in vec2 uv; out vec4 o;
uniform sampler2D depthTex;
vec3 vpos(vec2 u) {
    float z = proj.w / ((texture(depthTex, u).r * 2.0 - 1.0) + proj.z);   // distance along -z
    return vec3((u * 2.0 - 1.0) / proj.xy * z, -z);
}
void main() {
    // This runs at half size, so uv falls exactly between depth pixels; step off the edge or rounding makes bands.
    vec2 t = 1.0 / misc.yz, at = uv + 0.5 * t;
    vec3 p = vpos(at);
    if (-p.z > 120.0) { o = vec4(1); return; }
    vec3 r = vpos(at + vec2(t.x, 0)) - p, l = p - vpos(at - vec2(t.x, 0)), u = vpos(at + vec2(0, t.y)) - p, d = p - vpos(at - vec2(0, t.y));
    vec3 n = normalize(cross(abs(r.z) < abs(l.z) ? r : l, abs(u.z) < abs(d.z) ? u : d));
    float R = 1.0, rad = R * proj.y * 0.5 / -p.z, a0 = 6.2831 * dither(gl_FragCoord.xy), s = 0.0;
    for (int i = 0; i < 14; i++) {
        float k = (float(i) + 0.5) / 14.0, a = a0 + float(i) * 2.39996;
        vec3 v = vpos(at + vec2(cos(a) * misc.z / misc.y, sin(a)) * rad * k) - p;
        float vv = dot(v, v), f = max(R * R - vv, 0.0);
        s += f * f * f * max((dot(v, n) - 0.02 - 0.0012 * -p.z) / (vv + 0.02), 0.0);
    }
    o = vec4(clamp(1.0 - s * 4.5 / 14.0, 0.0, 1.0));
}
)";
static const char* BLUR_FS = R"(
in vec2 uv; out vec4 o;
uniform sampler2D tex; uniform sampler2D depthTex;
float z(vec2 u) { return proj.w / ((texture(depthTex, u + 0.5 / misc.yz).r * 2.0 - 1.0) + proj.z); }
void main() {
    vec2 t = 2.0 / misc.yz; float c = z(uv), s = 0.0, w = 0.0;
    for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {
        vec2 u = uv + vec2(x, y) * t; float k = max(1.0 - abs(z(u) - c) * 3.0 / (1.0 + c * 0.1), 0.001);
        s += texture(tex, u).r * k; w += k;
    }
    o = vec4(s / w);
}
)";

static const char* PART_VS = R"(
layout(location = 0) in vec4 ip;   // per instance: position, size
layout(location = 1) in vec4 icol; // premultiplied colour
layout(location = 2) in vec4 im;   // rotation, noise, softness, ignore depth
out vec2 q; flat out vec4 col; flat out vec4 m; out float vz;
void main() {
    vec2 u = vec2[6](vec2(-1), vec2(1, -1), vec2(1), vec2(-1), vec2(1), vec2(-1, 1))[gl_VertexID];
    float s = sin(im.x), c = cos(im.x);
    vec4 v = V * vec4(ip.xyz, 1);
    v.xy += u * ip.w; q = mat2(c, s, -s, c) * u; vz = -v.z; col = icol; m = im;
    gl_Position = vec4(v.xy * proj.xy, proj.z * v.z + proj.w, -v.z);
}
)";
static const char* PART_FS = R"(
in vec2 q; flat in vec4 col; flat in vec4 m; in float vz; out vec4 o;
uniform sampler2D depthTex;
void main() {
    float r = length(q), a = 1.0 - smoothstep(0.0, 1.0, r);
    if (m.y > 0.0) a *= smoothstep(0.15, 0.85, fbm(q * 1.7 + m.x * 13.0) + 0.35 * (1.0 - r));
    else a *= a;
    if (m.w < 0.5) {
        float z = proj.w / ((texture(depthTex, gl_FragCoord.xy / misc.yz).r * 2.0 - 1.0) + proj.z);
        a *= clamp((z - vz) / max(m.z, 0.01) + (m.z < 0.02 ? 1.0 : 0.0), 0.0, 1.0);
    }
    a *= clamp((vz - 0.6) * 0.7, 0.0, 1.0);
    if (a < 0.002) discard;
    o = col * a;
}
)";

static const char* DOWN_FS = R"(
in vec2 uv; out vec4 o; uniform sampler2D tex; uniform vec4 k;  // texel, first
vec3 g(vec2 d) { vec3 c = min(texture(tex, uv + d * k.xy).rgb, vec3(40)); if (k.z > 0.5) { float l = max(c.r, max(c.g, c.b)); c *= smoothstep(1.6, 4.0, l) / (1.0 + l * 0.06); } return c; }
void main() { o = vec4((g(vec2(0)) * 4.0 + g(vec2(-1, -1)) + g(vec2(1, -1)) + g(vec2(-1, 1)) + g(vec2(1, 1)) + 2.0 * (g(vec2(2, 0)) + g(vec2(-2, 0)) + g(vec2(0, 2)) + g(vec2(0, -2)))) / 16.0, 1); }
)";
static const char* UP_FS = R"(
in vec2 uv; out vec4 o; uniform sampler2D tex; uniform vec4 k;
void main() { vec3 s = vec3(0); for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) s += texture(tex, uv + vec2(x, y) * k.xy).rgb * (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0); o = vec4(s / 16.0, 1); }
)";
static const char* POST_FS = R"(
in vec2 uv; out vec4 o; uniform sampler2D tex; uniform sampler2D bloom; uniform vec4 k;  // flash, dim
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
    vec3 c = texture(tex, uv).rgb + texture(bloom, uv).rgb * 0.20;
    c *= 0.80 + k.x;
    vec2 v = uv - 0.5; c *= 1.0 - dot(v, v) * 0.55;
    c = pow(aces(c), vec3(1.0 / 2.2));
    c = mix(vec3(dot(c, vec3(0.3, 0.6, 0.1))), c, 1.08) * (1.0 - k.y);
    o = vec4(c + (dither(gl_FragCoord.xy + misc.x) - 0.5) / 255.0, 1);
}
)";

static const char* HUD_VS = R"(
layout(location = 0) in vec4 ip;   // per instance: x y w h
layout(location = 1) in vec4 iuv;  // uv0, uv1
layout(location = 2) in vec4 icol;
layout(location = 3) in vec4 im;   // mode, parameters
out vec2 uv; out vec2 q; flat out vec4 col; flat out vec4 m;
void main() {
    vec2 u = vec2[6](vec2(0), vec2(1, 0), vec2(1), vec2(0), vec2(1), vec2(0, 1))[gl_VertexID];
    vec2 p = ip.xy + u * ip.zw;
    uv = mix(iuv.xy, iuv.zw, u); q = u * 2.0 - 1.0; col = icol; m = im;
    gl_Position = vec4(p / misc.yz * vec2(2, -2) + vec2(-1, 1), 0, 1);
}
)";
static const char* HUD_FS = R"(
in vec2 uv; in vec2 q; flat in vec4 col; flat in vec4 m; out vec4 o;
uniform sampler2D font;
void main() {
    float a = 1.0;
    if (m.x == 1.0) { a = texture(font, uv).r; }
    else if (m.x == 2.0) {   // ring or arc: inner radius m.y, fraction m.z
        float r = length(q), w = fwidth(r);
        a = smoothstep(1.0, 1.0 - 1.5 * w, r) * smoothstep(m.y - 1.5 * w, m.y, r);
        if (m.y <= 0.0) a = smoothstep(1.0, 1.0 - 1.5 * w, r);
        float t = atan(q.x, -q.y) / 6.28318; if (t < 0.0) t += 1.0;
        a *= step(t, m.z);
    } else if (m.x == 3.0) { a = smoothstep(1.0, 0.0, length(q)); a *= a; }
    else if (m.x == 4.0) { a = smoothstep(0.0, 0.5, 1.0 - abs(q.x)); }
    o = vec4(col.rgb, col.a * a);
}
)";
