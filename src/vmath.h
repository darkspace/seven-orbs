// Small vector / quaternion / matrix library.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

struct V3 {
    float x = 0, y = 0, z = 0;
    V3() = default;
    V3(float a, float b, float c) : x(a), y(b), z(c) {}
    explicit V3(float a) : x(a), y(a), z(a) {}
    float& operator[](int i) { return (&x)[i]; }
    float operator[](int i) const { return (&x)[i]; }
    V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(float s) const { return {x * s, y * s, z * s}; }
    V3 operator*(const V3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    V3 operator/(float s) const { return *this * (1.0f / s); }
    V3 operator-() const { return {-x, -y, -z}; }
    V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    V3& operator-=(const V3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    V3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float len2(const V3& a) { return dot(a, a); }
inline float len(const V3& a) { return std::sqrt(dot(a, a)); }
inline V3 norm(const V3& a) { float l = len(a); return l > 1e-9f ? a / l : V3(0, 1, 0); }
inline V3 vmin(const V3& a, const V3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline V3 vmax(const V3& a, const V3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline V3 mix(const V3& a, const V3& b, float t) { return a + (b - a) * t; }

struct M3 {  // columns
    V3 c[3];
    V3 operator*(const V3& v) const { return c[0] * v.x + c[1] * v.y + c[2] * v.z; }
    V3 tmul(const V3& v) const { return {dot(c[0], v), dot(c[1], v), dot(c[2], v)}; }
};
inline M3 mul(const M3& a, const M3& b) { return {{a * b.c[0], a * b.c[1], a * b.c[2]}}; }
inline M3 transpose(const M3& a) {
    return {{V3(a.c[0].x, a.c[1].x, a.c[2].x), V3(a.c[0].y, a.c[1].y, a.c[2].y), V3(a.c[0].z, a.c[1].z, a.c[2].z)}};
}
inline M3 inverse(const M3& m) {
    V3 r0 = cross(m.c[1], m.c[2]), r1 = cross(m.c[2], m.c[0]), r2 = cross(m.c[0], m.c[1]);
    float d = dot(m.c[0], r0);
    float id = std::fabs(d) > 1e-20f ? 1.0f / d : 0.0f;
    M3 t = {{r0 * id, r1 * id, r2 * id}};
    return transpose(t);
}

struct Q {
    float x = 0, y = 0, z = 0, w = 1;
    Q operator*(const Q& b) const {
        return {w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
                w * b.z + x * b.y - y * b.x + z * b.w, w * b.w - x * b.x - y * b.y - z * b.z};
    }
};
inline Q axisAngle(const V3& axis, float a) {
    float s = std::sin(a * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(a * 0.5f)};
}
inline Q normq(const Q& q) {
    float l = 1.0f / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return {q.x * l, q.y * l, q.z * l, q.w * l};
}
inline M3 toM3(const Q& q) {
    float x2 = q.x + q.x, y2 = q.y + q.y, z2 = q.z + q.z;
    float xx = q.x * x2, xy = q.x * y2, xz = q.x * z2, yy = q.y * y2, yz = q.y * z2, zz = q.z * z2;
    float wx = q.w * x2, wy = q.w * y2, wz = q.w * z2;
    return {{V3(1 - yy - zz, xy + wz, xz - wy), V3(xy - wz, 1 - xx - zz, yz + wx), V3(xz + wy, yz - wx, 1 - xx - yy)}};
}

struct M4 {  // column-major
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};
inline M4 mul(const M4& a, const M4& b) {
    M4 r;
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 4; i++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + i] * b.m[c * 4 + k];
            r.m[c * 4 + i] = s;
        }
    return r;
}
inline M4 perspective(float fovy, float aspect, float n, float f) {
    M4 r;
    float t = 1.0f / std::tan(fovy * 0.5f);
    for (float& v : r.m) v = 0;
    r.m[0] = t / aspect;
    r.m[5] = t;
    r.m[10] = (f + n) / (n - f);
    r.m[11] = -1;
    r.m[14] = 2 * f * n / (n - f);
    return r;
}
inline M4 ortho(float hw, float hh, float n, float f) {
    M4 r;
    r.m[0] = 1 / hw;
    r.m[5] = 1 / hh;
    r.m[10] = -2 / (f - n);
    r.m[14] = -(f + n) / (f - n);
    return r;
}
inline M4 lookAt(const V3& e, const V3& target, const V3& up) {
    V3 f = norm(target - e), s = norm(cross(f, up)), u = cross(s, f);
    M4 r;
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
    r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -dot(s, e); r.m[13] = -dot(u, e); r.m[14] = dot(f, e);
    return r;
}
inline M4 trs(const V3& p, const M3& R, const V3& s) {
    M4 r;
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 3; i++) r.m[c * 4 + i] = R.c[c][i] * s[c];
    r.m[12] = p.x; r.m[13] = p.y; r.m[14] = p.z;
    return r;
}
inline M4 inverse(const M4& a) {  // general, Gauss-Jordan
    double w[4][8];
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) { w[r][c] = a.m[c * 4 + r]; w[r][c + 4] = r == c; }
    for (int i = 0; i < 4; i++) {
        int p = i;
        for (int r = i + 1; r < 4; r++) if (std::fabs(w[r][i]) > std::fabs(w[p][i])) p = r;
        for (int c = 0; c < 8; c++) std::swap(w[i][c], w[p][c]);
        double d = 1.0 / w[i][i];
        for (int c = 0; c < 8; c++) w[i][c] *= d;
        for (int r = 0; r < 4; r++) if (r != i) {
            double f = w[r][i];
            for (int c = 0; c < 8; c++) w[r][c] -= f * w[i][c];
        }
    }
    M4 o;
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) o.m[c * 4 + r] = (float)w[r][c + 4];
    return o;
}

struct Rng {
    uint32_t s = 0x9E3779B9u;
    explicit Rng(uint32_t seed = 1) : s(seed * 2654435761u + 0x9E3779B9u) { if (!s) s = 1; next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (next() >> 8) * (1.0f / 16777216.0f); }
    float r(float a, float b) { return a + (b - a) * f(); }
    int i(int n) { return (int)(next() % (uint32_t)n); }
    V3 dir() {
        for (;;) {
            V3 v(r(-1, 1), r(-1, 1), r(-1, 1));
            float l = len2(v);
            if (l > 0.01f && l < 1) return v / std::sqrt(l);
        }
    }
};
