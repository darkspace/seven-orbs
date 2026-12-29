// Mobile and touchscreen controls through SDL2 touch events (native and WebGL).
#pragma once
#include <cmath>
#include <string>
#include <SDL.h>
#include "render.h"

struct TouchBtn {
    float x = 0, y = 0, r = 0;  // centre and radius (circle when w == 0)
    float w = 0, h = 0;         // width and height (rectangle when w > 0)
    bool hit(float px, float py, float pad = 1.0f) const {
        if (w > 0) return std::fabs(px - x) <= w * 0.5f * pad && std::fabs(py - y) <= h * 0.5f * pad;
        float dx = px - x, dy = py - y;
        return dx * dx + dy * dy <= r * r * pad * pad;
    }
};

struct Touch {
    struct Finger { bool on = false; SDL_FingerID id = 0; float x = 0, y = 0, sx = 0, sy = 0; bool dragged = false; };

    // Layout metrics (in physical / HUD pixels), updated by layout().
    float W = 1600, H = 900, tu = 1;
    float safeL = 0, safeR = 0, safeT = 0, safeB = 0, dpr = 1;
    bool narrow = false;
    bool fullscreenOk = true;

    // Virtual joystick geometry.
    float baseX = 0, baseY = 0, stickX = 0, stickY = 0, stickR = 88;
    // Play buttons.
    TouchBtn btnFire, btnJump, btnZoom, btnSense, btnPause, btnAmmo1, btnAmmo2;
    // Pause and win menu buttons.
    enum PauseAct { PA_CONTINUE, PA_NEW, PA_CHOOSE, PA_MUTE, PA_FULL, PA_QUIT, PA_COUNT };
    TouchBtn pauseBtn[PA_COUNT];
    bool pauseShow[PA_COUNT] = {};
    TouchBtn winNew, winChoose, titlePlay;

    // Active finger tracking.
    Finger moveF, lookF, fireF, jumpF, zoomF, senseF, menuF;

    // Continuous outputs consumed each frame.
    float mx = 0, my = 0;
    float lookDx = 0, lookDy = 0;
    bool run = false, zoom = false;
    bool fireTap = false, jumpTap = false;

    // One-shot requests consumed by the event loop.
    bool pauseReq = false, senseReq = false;
    int ammoReq = 0;       // 1 or 2
    int titleSwipe = 0;    // -1 or +1
    bool tapReady = false;
    float tapX = 0, tapY = 0;

    void clearFingers() {
        moveF = lookF = fireF = jumpF = zoomF = senseF = menuF = {};
        mx = my = lookDx = lookDy = 0;
        run = fireTap = jumpTap = false;
    }
    void resetAll() {
        clearFingers();
        zoom = false;
        pauseReq = senseReq = tapReady = false;
        ammoReq = titleSwipe = 0;
    }

    void layout(float w, float h, float u, bool web) {
        W = std::max(64.0f, w);
        H = std::max(64.0f, h);
        narrow = W < H * 1.15f;
        tu = std::min(W, H) / 700.0f;
        if (dpr > 0) tu = std::min(tu, 0.95f * dpr);
        float x0 = safeL, x1 = W - safeR, y0 = safeT, y1 = H - safeB;
        float cx = W * 0.5f;

        // Left side: floating joystick rest position and orb sense above it.
        stickR = 88 * tu;
        baseX = x0 + 132 * tu;
        baseY = y1 - 132 * tu;
        if (!moveF.on) { stickX = baseX; stickY = baseY; }
        btnSense = {x0 + 68 * tu, baseY - stickR - 84 * tu, 38 * tu, 0, 0};

        // Top-left pause button (stays clear of top orb bar in both landscape and portrait).
        float pauseY = narrow ? y0 + 104 * u : y0 + 46 * tu;
        btnPause = {x0 + 46 * tu, pauseY, 28 * tu, 0, 0};

        // Right side: Fire (primary), Jump (left of Fire), Zoom (above-left of Fire), Ammo pills above.
        btnFire = {x1 - 104 * tu, y1 - 116 * tu, 60 * tu, 0, 0};
        btnJump = {btnFire.x - 128 * tu, y1 - 80 * tu, 40 * tu, 0, 0};
        btnZoom = {btnFire.x - 88 * tu, btnFire.y - 110 * tu, 40 * tu, 0, 0};
        float ammoW = 164 * tu, ammoH = 46 * tu, ammoX = x1 - 24 * tu - ammoW * 0.5f;
        btnAmmo2 = {ammoX, btnZoom.y - 82 * tu, 0, ammoW, ammoH};
        btnAmmo1 = {ammoX, btnZoom.y - 138 * tu, 0, ammoW, ammoH};

        // Title play button (portrait and landscape).
        float playW = std::min(W - safeL - safeR - 48 * u, (narrow ? 340 : 320) * u);
        float playH = (narrow ? 68 : 58) * u;
        titlePlay = {cx, y1 - (narrow ? 148 : 158) * u, 0, playW, playH};

        // Pause menu button stack.
        pauseShow[PA_CONTINUE] = true;
        pauseShow[PA_NEW] = true;
        pauseShow[PA_CHOOSE] = true;
        pauseShow[PA_MUTE] = true;
        pauseShow[PA_FULL] = !web || fullscreenOk;
        pauseShow[PA_QUIT] = !web;
        int count = 0;
        for (int i = 0; i < PA_COUNT; i++) count += pauseShow[i];
        float pw = std::min(W - safeL - safeR - 64 * u, 380 * u);
        float ph = std::max(54 * u, 50 * tu);
        float gap = ph * 0.24f;
        float totalH = count * ph + (count - 1) * gap;
        float topY = std::max(y0 + 150 * u, H * 0.54f - totalH * 0.5f);
        int slot = 0;
        for (int i = 0; i < PA_COUNT; i++) {
            if (!pauseShow[i]) { pauseBtn[i] = {}; continue; }
            pauseBtn[i] = {cx, topY + slot * (ph + gap) + ph * 0.5f, 0, pw, ph};
            slot++;
        }

        // Win screen action buttons.
        float winBw = std::min((W - safeL - safeR - 80 * u) * (narrow ? 0.9f : 0.44f), 320 * u);
        float winBh = std::max(58 * u, 50 * tu);
        if (narrow) {
            float top = std::max(y0 + 50 * u, H * 0.16f);
            winNew = {cx, top + 408 * u, 0, winBw, winBh};
            winChoose = {cx, top + 408 * u + winBh + 18 * u, 0, winBw, winBh};
        } else {
            float y = 602 * u;
            winNew = {cx - winBw * 0.55f, y, 0, winBw, winBh};
            winChoose = {cx + winBw * 0.55f, y, 0, winBw, winBh};
        }
    }

    void updateStick(float px, float py) {
        moveF.x = px; moveF.y = py;
        float dx = px - stickX, dy = py - stickY;
        float d = std::sqrt(dx * dx + dy * dy);
        float dead = stickR * 0.12f;
        if (d < dead) { mx = my = 0; run = false; return; }
        float k = std::min(1.0f, (d - dead) / (stickR - dead)) / d;
        mx = dx * k;
        my = -dy * k;
        run = d > stickR * 1.15f;
    }

    void onDown(SDL_FingerID id, float nx, float ny, bool inPlay) {
        float px = nx * W, py = ny * H;
        if (!inPlay) {
            if (!menuF.on) menuF = {true, id, px, py, px, py, false};
            return;
        }
        // Hit-test buttons first with generous thumb padding.
        if (btnPause.hit(px, py, 1.25f)) { pauseReq = true; return; }
        if (btnFire.hit(px, py, 1.15f) && !fireF.on) {
            fireF = {true, id, px, py, px, py, false};
            fireTap = true;
            return;
        }
        if (btnJump.hit(px, py, 1.18f) && !jumpF.on) {
            jumpF = {true, id, px, py, px, py, false};
            jumpTap = true;
            return;
        }
        if (btnZoom.hit(px, py, 1.18f) && !zoomF.on) {
            zoomF = {true, id, px, py, px, py, false};
            zoom = !zoom;
            return;
        }
        if (btnSense.hit(px, py, 1.2f) && !senseF.on) {
            senseF = {true, id, px, py, px, py, false};
            senseReq = true;
            return;
        }
        if (btnAmmo1.hit(px, py, 1.15f)) { ammoReq = 1; return; }
        if (btnAmmo2.hit(px, py, 1.15f)) { ammoReq = 2; return; }

        // Left region: floating movement joystick.
        if (px < W * 0.45f && py > safeT + 90 * tu && !moveF.on) {
            moveF = {true, id, px, py, px, py, false};
            float m = stickR * 1.15f;
            stickX = clampf(px, safeL + m, W * 0.45f - stickR * 0.3f);
            stickY = clampf(py, safeT + m + 80 * tu, H - safeB - m);
            updateStick(px, py);
            return;
        }
        // Right region (or fallback if stick is busy): direct drag look.
        if (!lookF.on) {
            lookF = {true, id, px, py, px, py, false};
        }
    }

    void onMove(SDL_FingerID id, float nx, float ny, bool inPlay) {
        float px = nx * W, py = ny * H;
        if (!inPlay) {
            if (menuF.on && menuF.id == id) {
                menuF.x = px; menuF.y = py;
                if (std::hypot(px - menuF.sx, py - menuF.sy) > 20 * tu) menuF.dragged = true;
            }
            return;
        }
        if (moveF.on && moveF.id == id) {
            updateStick(px, py);
        } else if (lookF.on && lookF.id == id) {
            lookDx += px - lookF.x;
            lookDy += py - lookF.y;
            lookF.x = px; lookF.y = py;
        } else if (fireF.on && fireF.id == id) {
            // Aim while holding Fire, after a small deadzone so quick taps stay steady.
            if (!fireF.dragged && std::hypot(px - fireF.sx, py - fireF.sy) > 10 * tu) {
                fireF.dragged = true;
                fireF.x = px; fireF.y = py;
            } else if (fireF.dragged) {
                lookDx += px - fireF.x;
                lookDy += py - fireF.y;
                fireF.x = px; fireF.y = py;
            }
        }
    }

    void onUp(SDL_FingerID id, float nx, float ny, bool inPlay) {
        float px = nx * W, py = ny * H;
        if (moveF.on && moveF.id == id) { moveF.on = false; mx = my = 0; run = false; stickX = baseX; stickY = baseY; }
        if (lookF.on && lookF.id == id) lookF.on = false;
        if (fireF.on && fireF.id == id) fireF.on = false;
        if (jumpF.on && jumpF.id == id) jumpF.on = false;
        if (zoomF.on && zoomF.id == id) zoomF.on = false;
        if (senseF.on && senseF.id == id) senseF.on = false;
        if (!inPlay && menuF.on && menuF.id == id) {
            menuF.on = false;
            float dx = px - menuF.sx, dy = py - menuF.sy;
            if (std::fabs(dx) > 60 * tu && std::fabs(dx) > std::fabs(dy) * 1.4f) {
                titleSwipe = dx < 0 ? 1 : -1;
            } else {
                tapReady = true;
                tapX = px; tapY = py;
            }
        }
    }

    bool fireActive() const { return fireF.on || fireTap; }
    bool jumpActive() const { return jumpF.on || jumpTap; }
    void consumeStep() { fireTap = jumpTap = false; lookDx = lookDy = 0; }

    // ------------------------------------------------ drawing helpers
    static void drawCircleBtn(Scene& s, const Renderer& R, const TouchBtn& b, const char* label,
                              V3 accent, float fillA, float ringA, float arc = 1.0f, float textScale = 0.44f) {
        V3 ink(0.05f, 0.03f, 0.06f);
        Renderer::ring(s, b.x, b.y, b.r, 0, 1, ink, fillA);
        Renderer::ring(s, b.x, b.y, b.r, 0.86f, clampf(arc, 0, 1), accent, ringA);
        if (label && *label) {
            float sz = b.r * textScale;
            R.text(s, b.x, b.y - sz * 0.62f, sz, label, accent, std::min(1.0f, ringA + 0.1f), 0.5f);
        }
    }

    static void drawMenuBtn(Scene& s, const Renderer& R, const TouchBtn& b, const std::string& label,
                            V3 accent, bool primary, float alpha = 1.0f) {
        V3 ink(0.05f, 0.03f, 0.06f);
        V3 cream(0.97f, 0.93f, 0.85f);
        float x = b.x - b.w * 0.5f, y = b.y - b.h * 0.5f;
        Renderer::rect(s, x, y, b.w, b.h, ink, (primary ? 0.78f : 0.58f) * alpha);
        if (primary) Renderer::rect(s, x, y + b.h - std::max(3.0f, b.h * 0.07f), b.w, std::max(3.0f, b.h * 0.07f), accent, alpha);
        float sz = b.h * 0.44f;
        R.text(s, b.x, b.y - sz * 0.62f, sz, label, primary ? accent : cream, (primary ? 1.0f : 0.9f) * alpha, 0.5f);
    }

    void drawPlay(Scene& s, const Renderer& R, int ammo, int shells, float reloadReady, float sense, float senseCd) const {
        V3 ink(0.05f, 0.03f, 0.06f), cream(0.97f, 0.93f, 0.85f), gold(1.0f, 0.80f, 0.42f), teal(0.25f, 0.95f, 0.85f);
        V3 shellCol(1.0f, 0.55f, 0.25f);

        // Pause button (two vertical bars inside a soft circle).
        Renderer::ring(s, btnPause.x, btnPause.y, btnPause.r, 0, 1, ink, 0.45f);
        Renderer::ring(s, btnPause.x, btnPause.y, btnPause.r, 0.86f, 1, cream, 0.55f);
        float bw = btnPause.r * 0.22f, bh = btnPause.r * 0.78f, bg = btnPause.r * 0.24f;
        Renderer::rect(s, btnPause.x - bg - bw * 0.5f, btnPause.y - bh * 0.5f, bw, bh, cream, 0.85f);
        Renderer::rect(s, btnPause.x + bg - bw * 0.5f, btnPause.y - bh * 0.5f, bw, bh, cream, 0.85f);

        // Virtual movement joystick (left).
        float sx = moveF.on ? stickX : baseX, sy = moveF.on ? stickY : baseY;
        V3 stickCol = run ? gold : cream;
        Renderer::ring(s, sx, sy, stickR, 0, 1, ink, moveF.on ? 0.34f : 0.20f);
        Renderer::ring(s, sx, sy, stickR, 0.90f, 1, stickCol, moveF.on ? 0.68f : 0.35f);
        float kx = sx, ky = sy;
        if (moveF.on) {
            float dx = moveF.x - sx, dy = moveF.y - sy;
            float d = std::sqrt(dx * dx + dy * dy), cap = stickR * 1.18f;
            if (d > cap) { dx *= cap / d; dy *= cap / d; }
            kx = sx + dx; ky = sy + dy;
        }
        Renderer::ring(s, kx, ky, 34 * tu, 0, 1, stickCol, moveF.on ? 0.55f : 0.28f);
        Renderer::ring(s, kx, ky, 34 * tu, 0.84f, 1, stickCol, moveF.on ? 0.92f : 0.50f);
        if (run) R.text(s, sx, sy - stickR - 26 * tu, 18 * tu, "RUN", gold, 0.95f, 0.5f);

        // Sense orbs button (left, above stick).
        float sc = 1.0f - senseCd / 16.0f;
        if (sense > 0) Renderer::glow(s, btnSense.x, btnSense.y, btnSense.r * 1.45f, teal, 0.45f);
        Renderer::ring(s, btnSense.x, btnSense.y, btnSense.r, 0, 1, ink, senseF.on ? 0.65f : 0.45f);
        Renderer::ring(s, btnSense.x, btnSense.y, btnSense.r, 0.82f, clampf(sc, 0, 1), teal, senseCd > 0 ? 0.50f : 0.95f);
        float ssz = btnSense.r * 0.38f;
        R.text(s, btnSense.x, btnSense.y - ssz * 0.62f, ssz, "SENSE", sense > 0 ? teal : cream, senseCd > 0 ? 0.55f : 0.95f, 0.5f);

        // Fire button (right primary) with reload ring.
        V3 fireCol = ammo == 2 ? shellCol : gold;
        Renderer::ring(s, btnFire.x, btnFire.y, btnFire.r, 0, 1, fireF.on ? fireCol : ink, fireF.on ? 0.38f : 0.48f);
        Renderer::ring(s, btnFire.x, btnFire.y, btnFire.r, 0.86f, 1, ink, 0.40f);
        Renderer::ring(s, btnFire.x, btnFire.y, btnFire.r, 0.86f, clampf(reloadReady, 0, 1), fireCol, 0.95f);
        float fsz = btnFire.r * 0.40f;
        R.text(s, btnFire.x, btnFire.y - fsz * 0.62f, fsz, "FIRE", fireF.on ? cream : fireCol, 0.98f, 0.5f);

        // Jump and Zoom buttons.
        drawCircleBtn(s, R, btnJump, "JUMP", cream, jumpF.on ? 0.65f : 0.42f, jumpF.on ? 0.95f : 0.68f, 1.0f, 0.40f);
        drawCircleBtn(s, R, btnZoom, "ZOOM", zoom ? gold : cream, zoom || zoomF.on ? 0.65f : 0.42f, zoom ? 0.98f : 0.68f, 1.0f, 0.40f);

        // Interactive ammo selector pills (Iron ball / Shell xN).
        for (int k = 1; k <= 2; k++) {
            const TouchBtn& b = k == 1 ? btnAmmo1 : btnAmmo2;
            bool on = ammo == k;
            float x = b.x - b.w * 0.5f, y = b.y - b.h * 0.5f;
            V3 ac = k == 1 ? cream : shellCol;
            Renderer::rect(s, x, y, b.w, b.h, ink, on ? 0.68f : 0.36f);
            if (on) Renderer::rect(s, x, y + b.h - 3 * tu, b.w, 3 * tu, ac, 0.95f);
            float sz = b.h * 0.42f;
            R.text(s, x + 12 * tu, b.y - sz * 0.62f, sz, k == 1 ? "Iron ball" : "Shell", ac, on ? 1.0f : 0.65f);
            if (k == 2) R.text(s, x + b.w - 12 * tu, b.y - sz * 0.62f, sz, "x" + std::to_string(shells), cream, on ? 1.0f : 0.65f, 1.0f);
        }
    }

    void drawPause(Scene& s, const Renderer& R, const char* noun, bool muted) const {
        V3 gold(1.0f, 0.80f, 0.42f), cream(0.97f, 0.93f, 0.85f);
        const std::string labels[PA_COUNT] = {
            "Continue",
            std::string("New ") + noun,
            "Choose another",
            muted ? "Sound: Off" : "Sound: On",
            "Full screen",
            "Quit",
        };
        for (int i = 0; i < PA_COUNT; i++)
            if (pauseShow[i]) drawMenuBtn(s, R, pauseBtn[i], labels[i], i == PA_CONTINUE ? gold : cream, i == PA_CONTINUE);
    }

    void drawWin(Scene& s, const Renderer& R, const char* noun, float alpha) const {
        V3 teal(0.25f, 0.95f, 0.85f), cream(0.97f, 0.93f, 0.85f);
        drawMenuBtn(s, R, winNew, std::string("New ") + noun, teal, true, alpha);
        drawMenuBtn(s, R, winChoose, "Choose another", cream, false, alpha);
    }
};
