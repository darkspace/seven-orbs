// The shape of the land around each structure, shared by the physics and the renderer.
#pragma once
#include <algorithm>
#include <cmath>

enum { LAWN, CAPE, BEACH, GARDEN };

struct Terrain {
    static constexpr float TOP = 2.2f;  // nothing is higher than this
    int kind = LAWN;

    bool coast() const { return kind == CAPE || kind == BEACH; }  // the others are flat
    float sea() const { return kind == CAPE ? -3.0f : kind == BEACH ? -0.9f : -100.0f; }
    static float ease(float a, float b, float v) { float t = std::min(1.0f, std::max(0.0f, (v - a) / (b - a))); return t * t * (3 - 2 * t); }

    // Roughly how many metres inland of the waterline a point is; negative is out at sea.
    float shore(float x, float z) const {
        if (kind == CAPE) {  // a rounded headland that widens into the mainland behind the player
            float dx = x - 1, wide = std::max(0.0f, z - 26);
            float d = z < 3 ? 21 - std::sqrt(dx * dx + (z - 3) * (z - 3)) : 21 + 0.06f * wide * wide - std::fabs(dx);
            return d + 1.1f * std::sin(x * 0.31f + z * 0.17f) + 0.7f * std::sin(z * 0.53f - x * 0.23f + 1) + 0.35f * std::sin(x * 1.1f + z * 0.9f);
        }
        if (kind == BEACH) {  // the sea is behind the ship and comes in close round the stern
            float in = 0.9f * std::min(25.0f, std::max(0.0f, -x - 18)) + 0.3f * std::min(60.0f, std::max(0.0f, x - 20));
            return z + 15.7f - in + 0.8f * std::sin(x * 0.13f) + 0.4f * std::sin(x * 0.31f + 1);
        }
        return 1000;
    }

    float height(float x, float z) const {
        if (!coast()) return 0;
        float d = shore(x, z);
        if (kind == CAPE) return d >= 3 ? 0 : d <= -1 ? std::max(-6.0f, -3 + d) : d > 0 ? -3 + 3 * ease(0, 3, d) : -3 + d;
        float a = sea() + 0.15f * d, k = std::max(0.3f - std::fabs(a), 0.0f) / 0.3f;
        float h = std::max(-7.0f, std::min(a, 0.0f) - k * k * 0.075f);
        h += ease(27, 42, z) * (0.9f + 0.5f * std::sin(x * 0.21f) + 0.3f * std::sin(x * 0.13f + z * 0.3f));  // dunes
        if (std::fabs(x) < 20 && std::fabs(z) < 8) {  // sand banked up against the hull, following its curve
            float c = std::min(x, 16.0f), plan = c < 4 ? 4.6f - 0.8f * (4 - c) * (4 - c) / 400 : 4.6f * (1 - (c - 4) * (c - 4) / 144);
            float q = std::max(0.0f, std::fabs(z) - 0.77f * plan - 0.15f) / (z > 0 ? 1.15f : 2.6f), e = std::max(0.0f, std::fabs(x) - 16.1f) / 2.5f;
            h = std::max(h, 1.1f * (1 - ease(0, 1, std::sqrt(q * q + e * e))) - 0.02f);
        }
        return h;
    }
};
