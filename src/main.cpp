// Seven Orbs: knock a mansion, lighthouse or pirate ship down with a cannon to find the orbs hidden inside.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "audio.h"
#include "pad.h"
#include "render.h"
#include "site.h"
#include "touch.h"
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
static const bool WEB = true;
#else
static const bool WEB = false;
#endif

#ifdef _WIN32
// Laptops with two graphics chips: ask for the fast one.
extern "C" {
__declspec(dllexport) extern const uint32_t NvOptimusEnablement = 1;
__declspec(dllexport) extern const uint32_t AmdPowerXpressRequestHighPerformance = 1;
}
#endif

#ifndef __EMSCRIPTEN__
// 64x64 pixels made by tools/make_icon.py. The browser version's icon is in web/shell.html.
#ifdef __clang__
#pragma clang diagnostic ignored "-Wc23-extensions"
#if __has_warning("-Wc++26-extensions")
#pragma clang diagnostic ignored "-Wc++26-extensions"
#endif
#endif
static unsigned char iconPixels[] = {
#embed "../assets/icon.rgba"
};
static void setIcon(SDL_Window* w) {
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(iconPixels, 64, 64, 32, 64 * 4, SDL_PIXELFORMAT_RGBA32);
    if (!s) return;
    SDL_SetWindowIcon(w, s);
    SDL_FreeSurface(s);
}
#endif

static const float DT = 1 / 60.0f;
static const float SPEED = 52, BALL_R = 0.24f, LOOK_MAX = 1.45f;
static const float WALK = 4.6f, RUN = 8.0f, EYE = 1.65f, GUN = 0.33f, PAD_TURN = 3.2f;  // m/s, m/s, eye height, cannon model scale, stick turn speed (rad/s)
static const float SHAKE = 0.015f;  // strongest camera shake, in radians; 0 turns it off
static const int ORBS = 7, START_SHELLS = 4;
static const V3 TEAL(0.25f, 0.95f, 0.85f), GOLD(1.0f, 0.80f, 0.42f), CREAM(0.97f, 0.93f, 0.85f);

struct Particle { V3 pos, vel; float size, grow, life, max, rot, spin; V3 color; float alpha, grav, drag; int kind; };  // kind 0 dust, 1 glow
struct Orb { V3 pos, from; int state = 0; float t = 0; int spot = 0; };  // 0 hidden, 1 rising, 2 flying, 3 collected

struct Input { bool f = false, b = false, l = false, r = false, fast = false, fire = false, zoom = false, jump = false; float mx = 0, my = 0; };  // mx, my: left stick

struct Game {
    enum State { TITLE, PLAY, WIN } state = TITLE;
    World world;
    Site site;
    int kind = MANSION;            // which structure
    float optX[KINDS] = {}, optY[KINDS] = {}, optW = 0, optH = 0;  // their names on the title screen, in pixels
    Rng rng{1234};
    Audio audio;
    std::vector<Particle> parts;
    std::vector<Orb> orbs;
    std::vector<uint32_t> flags;   // per-piece render flags
    std::vector<std::pair<Light, float>> flashes;

    Walker me;
    V3 feet{0, 0, 20}, barrelDir{0, 0.1f, -1}, target;
    float yaw = 0, pitch = 0.02f, stride = 0, gunBack = 0, recoil = 0, reload = 0, shake = 0, fov = 1.05f;
    float time = 0, playTime = 0, acc = 0, sense = 0, senseCd = 0, slowmo = 0, winT = 0, flash = 0;
    int shots = 0, shells = START_SHELLS, ammo = 1, found = 0, stepSide = 0;
    bool paused = false, blocked = false;
    V3 blockAt;
    std::string msg, sub;
    bool padUi = false, padPS = false;  // show gamepad prompts, with PlayStation names
    bool touchUi = false;               // show on-screen touch controls and touch prompts
    Touch touch;
    float rumble = 0;                   // set by events, consumed by the main loop
    float msgT = 0;
    int sndBudget = 0;

    void start(uint32_t seed) {
        buildSite(world, site, kind, seed, ORBS);
        flags.assign(world.P.size(), 0);
        orbs.clear();
        for (int i = 0; i < (int)site.spots.size(); i++)
            if (site.spots[i].orb) {
                Orb o;
                o.pos = site.spots[i].pos;
                o.spot = i;
                orbs.push_back(o);
                for (int id : site.spots[i].chest) flags[id] = 1;
            }
        parts.clear(); flashes.clear();
        me = Walker(); me.pos = me.prev = feet = {0, 0, 20}; yaw = 0; pitch = 0.02f;
        shots = found = 0; shells = START_SHELLS; ammo = 1;
        playTime = acc = sense = senseCd = slowmo = winT = shake = reload = recoil = msgT = 0;
    }

    void choose(int k, uint32_t seed) {
        k = (k + KINDS) % KINDS;
        if (state != TITLE || k == kind) return;
        kind = k;
        start(seed);
        audio.play(S_CLICK, 0.7f);
    }

    V3 look() const { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
    V3 right() const { return {std::cos(yaw), 0, std::sin(yaw)}; }
    V3 eye() const { return feet + V3(0, EYE, 0); }
    // The cannon rests on the right shoulder and swings with the view.
    V3 pivot() const { return eye() + right() * 0.33f - cross(right(), look()) * 0.27f + look() * 0.22f; }
    V3 muzzle() const { return pivot() + barrelDir * (1.8f * GUN - gunBack); }

    // ------------------------------------------------ effects
    void dust(const V3& p, int n, float size, float speed, const V3& col, float alpha, float life) {
        for (int i = 0; i < n && parts.size() < 2600; i++) {
            V3 d = rng.dir();
            Particle q;
            q.pos = p + d * (size * 0.4f);
            q.vel = V3(d.x, std::fabs(d.y) * 0.7f, d.z) * (speed * rng.r(0.3f, 1));
            q.size = size * rng.r(0.6f, 1.2f); q.grow = size * rng.r(0.5f, 1.0f);
            q.life = q.max = life * rng.r(0.6f, 1.2f);
            q.rot = rng.r(0, 6.28f); q.spin = rng.r(-0.4f, 0.4f);
            q.color = col * rng.r(0.85f, 1.1f); q.alpha = alpha; q.grav = -0.15f; q.drag = 1.6f; q.kind = 0;
            parts.push_back(q);
        }
    }
    void sparks(const V3& p, int n, float size, float speed, const V3& col, float life, float grav, const V3& bias = V3()) {
        for (int i = 0; i < n && parts.size() < 2900; i++) {
            Particle q;
            q.pos = p; q.vel = rng.dir() * (speed * rng.r(0.2f, 1)) + bias;
            q.size = size * rng.r(0.5f, 1.2f); q.grow = -size * 0.4f / life;
            q.life = q.max = life * rng.r(0.4f, 1.1f);
            q.rot = 0; q.spin = 0; q.color = col; q.alpha = 0; q.grav = grav; q.drag = 0.6f; q.kind = 1;
            parts.push_back(q);
        }
    }
    void addFlash(const V3& p, float r, const V3& c, float t) { flashes.push_back({{p, r, c}, t}); }
    void sound(Sfx s, const V3& p, float vol, float rate = 1) {
        if (sndBudget <= 0) return;
        sndBudget--;
        V3 d = p - eye();
        float l = len(d);
        audio.play(s, vol / (1 + l * 0.035f), dot(d, right()) / (l + 1), rate * rng.r(0.9f, 1.1f));
    }
    static V3 dustColor(Mat m) {
        switch (m) {
            case M_BRICK: return {0.60f, 0.44f, 0.36f};
            case M_SAIL: return {0.80f, 0.76f, 0.66f};
            case M_WOOD: case M_FLOOR: case M_FURN: case M_CHEST: case M_STAIR: return {0.52f, 0.44f, 0.34f};
            case M_CAR: case M_RUBBER: return {0.35f, 0.34f, 0.33f};
            case M_LEAF: return {0.20f, 0.28f, 0.10f};
            case M_ROOF: return {0.42f, 0.43f, 0.47f};
            case M_STEEL: return {0.74f, 0.74f, 0.72f};
            default: return {0.62f, 0.58f, 0.53f};
        }
    }

    void handleEvents() {
        for (const Event& e : world.events) {
            switch (e.type) {
                case EV_BELL:
                    sound(S_BELL, e.pos, e.mag > 0 ? 1.0f : 1.4f, e.mag > 0 ? 1.0f : 0.8f);
                    sparks(e.pos, e.mag > 0 ? 16 : 50, 0.06f, 7, V3(5, 3.2f, 1.0f), 0.6f, 9);
                    if (e.mag == 0) { sound(S_CRACK2, e.pos, 1.0f, 0.7f); dust(e.pos, 8, 0.7f, 3, {0.55f, 0.45f, 0.30f}, 0.4f, 2.0f); }
                    break;
                case EV_SPLASH: {
                    float k = clampf(e.mag / 9000, 0.25f, 1.3f);
                    dust(e.pos + V3(0, 0.3f, 0), (int)(4 + 8 * k), 0.5f + 0.8f * k, 3 + 3 * k, {0.75f, 0.85f, 0.95f}, 0.45f, 1.1f);
                    sparks(e.pos, (int)(14 + 26 * k), 0.07f, 4 + 4 * k, V3(0.7f, 0.8f, 0.95f), 0.9f, 9, V3(0, 3 + 4 * k, 0));
                    sound(S_SPLASH, e.pos, 0.4f + 0.7f * k, 1.25f - 0.4f * k);
                    break;
                }
                case EV_BREAK:
                    if (e.mat == M_SAIL) { dust(e.pos, 1, 0.5f, 1.5f, dustColor(e.mat), 0.25f, 1.2f); sound(S_WOOD2, e.pos, 0.12f, 1.6f); break; }
                    if (e.mat == M_STEEL) {  // iron rings and sparks
                        dust(e.pos, 1, 0.35f, 2, dustColor(e.mat), 0.3f, 1.2f);
                        sparks(e.pos, 6, 0.05f, 6, V3(4, 2.4f, 0.9f), 0.5f, 9);
                        sound(S_BELL, e.pos, 0.16f, 2.6f);
                        break;
                    }
                    dust(e.pos, 3, 0.55f, 2.2f, dustColor(e.mat), 0.42f, 1.8f);
                    sound(e.mat == M_FLOOR || e.mat == M_WOOD || e.mat == M_FURN || e.mat == M_CHEST || e.mat == M_STAIR ? (rng.f() < 0.5f ? S_WOOD1 : S_WOOD2) : (Sfx)(S_CRACK1 + rng.i(3)), e.pos, 0.55f);
                    break;
                case EV_GLASS:
                    sparks(e.pos, 14, 0.05f, 3.5f, V3(0.9f, 0.95f, 1.2f), 0.9f, 9, e.dir * 0.12f);
                    sound(S_GLASS, e.pos, 0.6f);
                    break;
                case EV_THUD:
                    if (e.mag > 1500 || rng.f() < 0.25f) dust(e.pos, e.mag > 6000 ? 3 : 1, clampf(e.mag / 6000, 0.35f, 1.1f), 1.4f, dustColor(e.mat), 0.30f, 1.8f);
                    if (e.mag > 900) sound(e.mat == M_FLOOR || e.mat == M_FURN || e.mat == M_STAIR ? S_WOOD1 : (Sfx)(S_CRACK1 + rng.i(3)), e.pos, clampf(e.mag / 9000, 0.12f, 0.6f), 0.75f);
                    shake = std::min(1.0f, shake + e.mag * 0.0000025f);
                    break;
                case EV_EXPLODE: {
                    V3 away = me.pos + V3(0, 1, 0) - e.pos;  // a close blast throws you back
                    float near = 1 - len(away) / 7;
                    rumble = std::max(rumble, clampf(1 - len(away) / 25, 0, 1) * 0.7f);
                    if (near > 0) { me.vel += norm(away + V3(0, 0.8f, 0)) * (11 * near); me.grounded = false; }
                    sound(S_EXPLODE, e.pos, 1.6f);
                    addFlash(e.pos, 22, V3(60, 30, 11), 0.35f);
                    sparks(e.pos, 26, 1.1f, 5, V3(3.4f, 1.5f, 0.45f), 0.45f, 0);
                    sparks(e.pos, 50, 0.09f, 15, V3(6, 2.8f, 0.8f), 1.1f, 9);
                    dust(e.pos, 26, 1.3f, 6, {0.33f, 0.30f, 0.28f}, 0.5f, 2.8f);
                    shake = std::min(1.0f, shake + 0.55f);
                    break;
                }
                case EV_COLLAPSE:
                    sound(S_RUMBLE, e.pos, clampf(e.mag / 60, 0.4f, 1.8f));
                    dust(e.pos, (int)clampf(e.mag / 8, 3, 22), 2.0f, 3.5f, {0.60f, 0.54f, 0.48f}, 0.34f, 3.6f);
                    shake = std::min(1.0f, shake + clampf(e.mag / 500, 0.05f, 0.5f));
                    break;
            }
        }
    }

    // ------------------------------------------------ cannon
    void aim() {
        V3 d = look(), o = eye();
        float t;
        target = o + d * 70.0f;
        if (world.raycast(o, d, 90, t, nullptr, true)) target = o + d * std::max(t, 1.5f);
        V3 to = target - pivot();
        float x = std::sqrt(to.x * to.x + to.z * to.z), y = to.y, v2 = SPEED * SPEED, g = 9.81f;
        barrelDir = norm(to);
        if (x > 5) {  // far enough for gravity to matter: raise the barrel to compensate
            float disc = v2 * v2 - g * (g * x * x + 2 * y * v2);
            if (disc > 0) {
                float el = std::atan((v2 - std::sqrt(disc)) / (g * x));
                barrelDir = norm(V3(to.x / x, 0, to.z / x) * std::cos(el) + V3(0, std::sin(el), 0));
            }
        }
        // Draw the cannon back when a wall is in the way of the barrel.
        float reach = 1.85f * GUN;
        gunBack = world.raycast(pivot(), barrelDir, reach, t) ? reach - t : 0;
        // Would something in the way (a hedge, a tree) stop the ball first?
        blocked = false;
        V3 p = pivot(), v = barrelDir * SPEED;
        for (int i = 0; i < 90; i++) {
            V3 q = p + v * 0.03f;
            float l = len(q - p);
            if (world.raycast(p, (q - p) / l, l, t, nullptr, true)) {
                blockAt = p + (q - p) * (t / l);
                blocked = len(blockAt - eye()) > 3 && len(blockAt - target) > 1.5f;
                break;
            }
            p = q;
            v.y -= g * 0.03f;
        }
    }
    bool fire() {
        if (reload > 0) return false;
        if (ammo == 2 && shells <= 0) { ammo = 1; audio.play(S_CLICK, 0.7f); say("OUT OF SHELLS", "Each orb you find brings one more"); return false; }
        if (ammo == 2) shells--;
        shots++;
        reload = ammo == 2 ? 0.9f : 0.65f;
        recoil = 1;
        rumble = std::max(rumble, 0.3f);
        V3 m = muzzle();
        world.fireBall(pivot() + barrelDir * 0.3f, barrelDir * SPEED, BALL_R, ammo);
        audio.play(S_BOOM, 1.3f, 0, rng.r(0.93f, 1.06f));
        addFlash(m, 16, V3(34, 18, 7), 0.12f);
        sparks(m, 10, 0.2f, 2, V3(4, 2, 0.6f), 0.10f, 0, barrelDir * 10);
        for (int i = 0; i < 7; i++) dust(m + barrelDir * (0.4f + i * 0.2f), 1, 0.28f, 0.9f, {0.72f, 0.68f, 0.64f}, 0.22f, 0.9f);
        shake = std::min(1.0f, shake + 0.22f);
        return true;
    }
    void say(const std::string& a, const std::string& b) { msg = a; sub = b; msgT = 3.4f; }
    void useSense() {
        if (senseCd > 0 || found >= ORBS) return;
        sense = 4;
        senseCd = 16;
        audio.play(S_PING, 1);
    }
    // The player can paddle but not swim, and stays back from the cliff edge.
    V3 ashore(V3 p) const {
        const Terrain& t = world.land;
        const float want = t.kind == CAPE ? 2.6f : -2.0f, e = 0.1f;
        for (int i = 0; i < 40 && t.coast(); i++) {
            float d = t.shore(p.x, p.z);
            if (d >= want) break;
            V3 g((t.shore(p.x + e, p.z) - d) / e, 0, (t.shore(p.x, p.z + e) - d) / e);
            p += g * (std::min(1.0f, want - d + 0.001f) / std::max(0.1f, len2(g)));
        }
        return p;
    }
    void walk(const Input& in, float dt) {
        V3 f(std::sin(yaw), 0, -std::cos(yaw)), v;
        if (in.f) v += f;
        if (in.b) v -= f;
        if (in.r) v += right();
        if (in.l) v -= right();
        v += right() * in.mx + f * in.my;
        if (len2(v) > 1) v = norm(v);  // a stick pushed part way walks slower
        v *= in.fast ? RUN : WALK;
        world.walk(me, v, in.jump, dt);
        float l = std::sqrt(me.pos.x * me.pos.x + me.pos.z * me.pos.z);
        if (l > 48) { me.pos.x *= 48 / l; me.pos.z *= 48 / l; }
        me.pos = ashore(me.pos);
        V3 d = me.pos - me.prev;
        if (me.grounded) stride += std::sqrt(d.x * d.x + d.z * d.z);
        if ((int)(stride / 1.9f) != stepSide) {
            stepSide = (int)(stride / 1.9f);
            bool indoors = me.pos.y > 1 + world.land.height(me.pos.x, me.pos.z);
            audio.play(indoors ? S_WOOD1 : S_CRACK2, indoors ? 0.10f : 0.05f, 0, rng.r(0.6f, 0.75f));
        }
    }

    // ------------------------------------------------ orbs
    void updateOrbs(float dt) {
        for (Orb& o : orbs) {
            if (o.state == 0) {
                const Spot& s = site.spots[o.spot];
                bool open = false;
                V3 c;
                int n = 0;
                for (int id : s.chest) {
                    const Piece& p = world.P[id];
                    if (p.body != 0) open = true;
                    if (p.body >= 0) { c += p.pos; n++; }
                }
                if (!open) continue;
                if (n) o.pos = c / (float)n;
                o.from = o.pos;
                o.state = 1;
                o.t = 0;
                for (int id : s.chest) flags[id] = 0;
                found++;
                shells++;
                say("ORB FOUND  " + std::to_string(found) + " / " + std::to_string(ORBS), "It was " + lower(s.name));
                audio.play(S_CHIME, 1.1f, 0, 1 + 0.05f * found);
                sparks(o.pos, 40, 0.16f, 6, TEAL * 3, 1.0f, 2);
                addFlash(o.pos, 14, TEAL * 14, 0.6f);
                if (found == ORBS) { slowmo = 1.6f; }
            } else if (o.state == 1) {
                o.t += dt / 1.5f;
                float k = std::min(1.0f, o.t), e = 1 - (1 - k) * (1 - k);
                o.pos = o.from + V3(0, (3.5f + std::max(0.0f, 4 - o.from.y)) * e, 0);
                if (o.t >= 1) { o.state = 2; o.t = 0; o.from = o.pos; }
            } else if (o.state == 2) {
                o.t += dt / 1.3f;
                float k = std::min(1.0f, o.t), e = k * k * (3 - 2 * k);
                V3 to = feet + V3(0, 1.3f, 0);
                o.pos = mix(o.from, to, e) + V3(0, std::sin(k * 3.14159f) * std::min(4.0f, len(to - o.from) * 0.15f), 0);
                if (o.t >= 1) {
                    o.state = 3;
                    audio.play(S_PING, 0.9f, 0, 1.2f);
                    sparks(o.pos, 24, 0.12f, 4, TEAL * 3, 0.7f, 3);
                }
            }
            if (o.state == 1 || o.state == 2) sparks(o.pos, 1, 0.13f, 0.8f, TEAL * 2, 0.7f, -0.5f);
        }
        if (state == PLAY && found == ORBS) {
            bool all = true;
            for (const Orb& o : orbs) all &= o.state == 3;
            if (all) { state = WIN; winT = 0; audio.play(S_FANFARE, 1.2f); }
        }
    }
    static std::string lower(std::string s) { for (char& c : s) c = (char)tolower(c); return s; }

    void fixedStep(float dt, const Input& in) {
        sndBudget = 5;
        if (state == PLAY) walk(in, dt);
        world.step(dt);
        if (flags.size() < world.P.size()) flags.resize(world.P.size(), 0);
        handleEvents();
        for (const Site::Jet& j : site.jets) {  // fountains
            if (!world.full(j.basin)) continue;
            for (int i = 0; i < 2 && parts.size() < 2000; i++) {
                float a = rng.r(0, 6.283f);
                V3 out(std::sin(a), 0, std::cos(a));
                sparks(j.pos + out * j.r, 1, 0.055f, 0.35f, V3(0.42f, 0.50f, 0.58f), j.up > 1 ? 0.95f : 0.55f, 9, out * 0.35f + V3(0, j.up, 0));
            }
        }
        updateOrbs(dt);
        for (size_t i = 0; i < parts.size();) {
            Particle& p = parts[i];
            p.life -= dt;
            if (p.life <= 0) { p = parts.back(); parts.pop_back(); continue; }
            p.vel.y -= p.grav * dt;
            p.vel *= std::max(0.0f, 1 - p.drag * dt);
            p.pos += p.vel * dt;
            p.size += p.grow * dt;
            p.rot += p.spin * dt;
            if (p.pos.y < Terrain::TOP && p.kind == 1)
              if (float h = std::max(world.land.height(p.pos.x, p.pos.z), world.land.sea()) + 0.03f; p.pos.y < h) { p.pos.y = h; p.vel = V3(p.vel.x * 0.5f, -p.vel.y * 0.3f, p.vel.z * 0.5f); }
            i++;
        }
        // iron balls leave a faint trail
        for (const Body& b : world.B) if (b.alive && b.ball && len2(b.v) > 200) {
            if (b.ball == 2) sparks(b.pos, 2, 0.12f, 1, V3(4, 1.8f, 0.5f), 0.35f, 0);
            else dust(b.pos, 1, 0.16f, 0.2f, {0.7f, 0.7f, 0.7f}, 0.13f, 0.5f);
        }
    }

    void update(float dt, const Input& in) {
        time += dt;
        if (paused) return;
        float sdt = slowmo > 0 ? dt * 0.35f : dt;
        slowmo = std::max(0.0f, slowmo - dt);
        if (state == PLAY) {
            playTime += dt;
        }
        if (state == WIN) winT += dt;
        reload = std::max(0.0f, reload - dt);
        recoil *= std::exp(-dt * 6);
        shake *= std::exp(-dt * 4.5f);
        sense = std::max(0.0f, sense - dt);
        senseCd = std::max(0.0f, senseCd - dt);
        msgT = std::max(0.0f, msgT - dt);
        fov += ((in.zoom && state == PLAY ? 0.42f : 1.05f) - fov) * (1 - std::exp(-dt * 12));
        for (size_t i = 0; i < flashes.size();) { flashes[i].second -= dt; if (flashes[i].second <= 0) { flashes[i] = flashes.back(); flashes.pop_back(); } else i++; }
        acc += std::min(sdt, 0.1f);
        int n = 0;
        while (acc >= DT && n < 3) { fixedStep(DT, in); acc -= DT; n++; }
        if (n == 3) acc = std::min(acc, DT);  // too far behind: slow down rather than spiral
        feet = mix(me.prev, me.pos, clampf(acc / DT, 0, 1));
        if (state == PLAY) {
            aim();
            if (in.fire) fire();
        }
    }

    // ------------------------------------------------ drawing
    void box(Scene& s, const V3& p, const Q& q, const V3& h, V3 c, int mat) {
        auto b = [](float v) { return (uint32_t)(clampf(v, 0, 1) * 255); };
        s.boxes.push_back({p, 0.3f, q, h, (float)mat, V3(), -1, b(c.x) | b(c.y) << 8 | b(c.z) << 16, 0, 0, 1});
    }
    // First person sees the cannon, arm and body; the title and win screens see the whole figure.
    void drawPlayer(Scene& s) {
        V3 f = norm(V3(barrelDir.x, 0, barrelDir.z) + V3(std::sin(yaw), 0, -std::cos(yaw)) * 0.01f), r = right();
        Q qb = axisAngle({0, 1, 0}, std::atan2(f.x, f.z)) * axisAngle({1, 0, 0}, -std::asin(clampf(barrelDir.y, -1, 1)));
        V3 gun = pivot() - barrelDir * (gunBack + 0.14f * recoil);
        s.meshes.push_back({MESH_BARREL, trs(gun, toM3(qb), V3(GUN)), {0.52f, 0.42f, 0.27f}, 0.62f, V3(), 0.85f});
        V3 coat(0.16f, 0.20f, 0.34f), skin(0.78f, 0.56f, 0.42f), dark(0.14f, 0.11f, 0.10f), leather(0.36f, 0.20f, 0.10f);
        auto limb = [&](V3 a, V3 b, float w, V3 c) {
            V3 d = b - a;
            float l = len(d);
            Q q = axisAngle({0, 1, 0}, std::atan2(d.x, d.z)) * axisAngle({1, 0, 0}, -std::asin(clampf(d.y / l, -1, 1)));
            box(s, (a + b) * 0.5f, q, {w, w, l * 0.5f}, c, M_PLASTER);
        };
        V3 fy(std::sin(yaw), 0, -std::cos(yaw)), b = feet - fy * 0.16f;
        Q qy = axisAngle({0, 1, 0}, std::atan2(fy.x, fy.z));
        V3 grip = gun + barrelDir * 0.30f - cross(r, barrelDir) * 0.14f;  // left hand steadies the barrel from below
        limb(b + V3(0, 1.28f, 0) - r * 0.24f, grip - r * 0.10f, 0.055f, coat);
        box(s, grip - r * 0.04f, qb, {0.075f, 0.045f, 0.055f}, skin, M_PLASTER);
        box(s, b + V3(0, 1.08f, 0), qy, {0.23f, 0.32f, 0.13f}, coat, M_PLASTER);
        float sw = std::sin(stride * 3.3f) * 0.28f * std::min(1.0f, len(V3(me.vel.x, 0, me.vel.z)) / WALK);
        for (float sd : {-1.0f, 1.0f}) {
            V3 foot = b + r * (0.11f * sd) + fy * (sw * sd) + V3(0, 0.08f, 0);
            limb(b + r * (0.11f * sd) + V3(0, 0.80f, 0), foot, 0.085f, dark);
            box(s, foot + fy * 0.05f, qy, {0.08f, 0.07f, 0.15f}, leather, M_PLASTER);
        }
        if (state != PLAY) {
            box(s, feet + V3(0, 1.62f, 0) - fy * 0.12f, qy, {0.12f, 0.15f, 0.13f}, skin, M_PLASTER);
            box(s, feet + V3(0, 1.80f, 0) - fy * 0.12f, qy, {0.20f, 0.035f, 0.20f}, dark, M_PLASTER);
            box(s, feet + V3(0, 1.88f, 0) - fy * 0.12f, qy, {0.12f, 0.07f, 0.12f}, dark, M_PLASTER);
        }
    }
    void buildScene(Scene& s, const Renderer& R) {
        s.boxes.clear(); s.meshes.clear(); s.parts.clear(); s.lights.clear(); s.hud.clear();
        s.time = time;
        s.land = world.land;
        s.flash = flash;
        s.dim = paused ? 0.35f : 0;
        if (state == TITLE || state == WIN) {
            float a = state == TITLE ? 0.35f + time * 0.06f : yaw + 3.14159f + winT * 0.08f;
            float r = state == TITLE ? 47 : 36;
            s.cam.pos = {std::sin(a) * r, 11.5f, std::cos(a) * r};
            if (state == TITLE) s.cam.pos.y = 14;
            s.cam.dir = norm(V3(0, state == TITLE ? kKind[kind].lookY : 4.0f, 0) - s.cam.pos);
            s.cam.fov = 0.9f;
        } else {
            s.cam.pos = eye();
            s.cam.dir = look();
            s.cam.fov = fov;
            float k = shake * shake * SHAKE * (fov / 1.05f);  // less when zoomed in
            s.cam.dir = norm(s.cam.dir + V3(std::sin(time * 61), std::sin(time * 73 + 1), std::sin(time * 67 + 2)) * k);
        }

        static std::vector<BoxInst> glass;
        glass.clear();
        // Between physics steps, moving pieces are advanced along their velocity.
        for (size_t i = 0; i < world.P.size(); i++) {
            const Piece& p = world.P[i];
            if (p.body < 0 || p.sphere) continue;
            V3 pos = p.pos;
            if (p.body > 0) { const Body& b = world.B[p.body]; if (!b.asleep) pos += (b.v + cross(b.w, p.pos - b.pos)) * acc; }
            (p.mat == M_GLASS ? glass : s.boxes).push_back({pos, p.seed, p.rot, p.half * 1.001f, (float)p.mat, p.rest, (float)p.innerFace, p.color, p.inner, flags[i] | (uint32_t)std::min<int>(p.cracks, 3) << 1, p.fade});
        }
        for (const Body& b : world.B) if (b.alive && b.ball)
            s.meshes.push_back({MESH_SPHERE, trs(b.pos + b.v * acc, toM3(b.rot), V3(BALL_R)), b.ball == 2 ? V3(0.25f, 0.05f, 0.03f) : V3(0.05f, 0.05f, 0.055f), 0.6f, V3(), 0.8f});
        for (const Orb& o : orbs) {
            if (o.state != 1 && o.state != 2) continue;
            s.meshes.push_back({MESH_SPHERE, trs(o.pos, toM3(axisAngle({0, 1, 0}, time)), V3(0.3f)), TEAL * 0.4f, 0.8f, TEAL * 1.6f, 0});
            s.parts.push_back({o.pos, 1.7f, 0.10f, 0.42f, 0.38f, 0, 0, 0, 0.6f, 1});
            s.lights.push_back({o.pos, 13, TEAL * 9});
        }
        // orb sense: show the glow through the walls
        if (sense > 0)
            for (const Orb& o : orbs) if (o.state == 0) {
                float k = std::min(1.0f, std::min(sense, 4 - sense) * 2) * (0.75f + 0.25f * std::sin(time * 7));
                s.parts.push_back({o.pos, 1.5f, 0.12f * k, 1.0f * k, 0.9f * k, 0, 0, 0, 1, 1});
                s.parts.push_back({o.pos, 0.35f, 1.5f * k, 2.5f * k, 2.4f * k, 0, 0, 0, 1, 1});
            }
        for (auto& [l, t] : flashes) { Light q = l; q.color = q.color * std::min(1.0f, t * 6); s.lights.push_back(q); }

        for (int id : site.lamps) {  // lamps, until they are knocked down
            if (!world.attached(id)) continue;
            const V3& l = world.P[id].pos;
            const float k = site.glow;
            s.parts.push_back({l, 2.6f * k, 0.40f * k, 0.28f * k, 0.13f * k, 0, 0, 0, 1, 1});
            s.parts.push_back({l, 0.8f * k, 0.9f, 0.7f, 0.4f, 0, 0, 0, 1, 1});
            s.lights.push_back({l, 12 * std::sqrt(k), V3(5.0f, 3.5f, 1.8f), 2.5f});
        }
        drawPlayer(s);
        // A lantern so rooms can be explored.
        if (state == PLAY) s.lights.insert(s.lights.begin(), {eye() + V3(0, 0.15f, 0) - look() * 0.1f, 17, V3(15.0f, 11.8f, 8.6f), 5.0f});

        for (const Particle& p : parts) {
            float k = p.life / p.max;
            if (p.kind == 1) { float b = std::min(1.0f, k * 2); s.parts.push_back({p.pos, std::max(0.01f, p.size), p.color.x * b, p.color.y * b, p.color.z * b, 0, 0, 0, 0.01f, 0}); }
            else {
                float a = p.alpha * std::min(1.0f, k * 1.6f) * std::min(1.0f, (1 - k) * 8 + 0.2f);
                V3 c = p.color * V3(1.15f, 0.88f, 0.72f) * a;
                s.parts.push_back({p.pos, p.size, c.x, c.y, c.z, a, p.rot, 1, 0.8f, 0});
            }
        }
        s.windows = (int)glass.size();
        s.boxes.insert(s.boxes.end(), glass.begin(), glass.end());
        buildHud(s, R);
    }

    static std::string clock(float t) { char b[16]; snprintf(b, sizeof b, "%d:%02d", (int)t / 60, (int)t % 60); return b; }
    const char* btn(int b) const {
        switch (b) {
            case PAD_A: return padPS ? "Cross" : "A";
            case PAD_X: return padPS ? "Square" : "X";
            case PAD_Y: return padPS ? "Triangle" : "Y";
            case PAD_BACK: return padPS ? "Share" : "Back";
            default: return padPS ? "Options" : "Start";
        }
    }
    const char* rank() const { return shots <= 14 ? "S" : shots <= 24 ? "A" : shots <= 36 ? "B" : "C"; }

    static float hudUnit(float W, float H) {
        return W < H * 1.15f ? std::min(W / 640.0f, H / 1000.0f) : std::min(H / 900.0f, W / 1280.0f);
    }

    void buildHud(Scene& s, const Renderer& R) {
        float W = (float)R.W, H = (float)R.H, u = hudUnit(W, H), cx = W / 2;
        bool narrow = W < H * 1.15f;
        touch.layout(W, H, u, WEB);
        float x0 = touch.safeL, x1 = W - touch.safeR, y0 = touch.safeT, y1 = H - touch.safeB;
        V3 ink(0.05f, 0.03f, 0.06f);
        if (state == TITLE) {
            if (narrow) {
                Renderer::band(s, 0, y0 + 28 * u, W, 174 * u, ink, 0.45f);
                R.text(s, cx, y0 + 44 * u, 74 * u, "Seven Orbs", CREAM, 1, 0.5f, 1);
                R.text(s, cx, y0 + 144 * u, 19.5f * u, "They are hidden inside. Break it open to find them.", GOLD, 1, 0.5f);
                optW = 280 * u; optH = 62 * u;
                for (int i = 0; i < KINDS; i++) {
                    bool on = i == kind;
                    optX[i] = cx + (i % 2 ? 150 * u : -150 * u);
                    optY[i] = y1 - (i < 2 ? 364 : 286) * u;
                    Renderer::rect(s, optX[i] - optW / 2, optY[i], optW, optH, ink, on ? 0.72f : 0.45f);
                    if (on) Renderer::rect(s, optX[i] - optW / 2, optY[i] + optH - 4 * u, optW, 4 * u, GOLD, 1);
                    R.text(s, optX[i], optY[i] + optH * 0.5f - 26 * u * 0.62f, 26 * u, kKind[i].name, on ? GOLD : CREAM, on ? 1 : 0.75f, 0.5f);
                }
                Renderer::band(s, 0, y1 - 208 * u, W, 188 * u, ink, 0.5f);
                if (touchUi) {
                    Touch::drawMenuBtn(s, R, touch.titlePlay, "Play", GOLD, true);
                    R.text(s, cx, y1 - 102 * u, 19 * u, "Drag left to walk    Drag right to look", CREAM, 0.9f, 0.5f);
                    R.text(s, cx, y1 - 70 * u, 19 * u, "Tap a structure or swipe to choose", CREAM, 0.9f, 0.5f);
                } else {
                    float bl = 0.75f + 0.25f * std::sin(time * 3.5f);
                    R.text(s, cx, y1 - 186 * u, 26 * u, padUi ? std::string("D-pad to choose, ") + btn(PAD_A) + " to start" : "Click or arrows to choose, Enter to start", CREAM, bl, 0.5f);
                    R.text(s, cx, y1 - 134 * u, 18 * u, padUi ? std::string("Left stick walk    Right stick look    ") + (padPS ? "R2 fire    L2 zoom" : "RT fire    LT zoom")
                                  : "Mouse aim    Click fire    WASD walk    Space jump", CREAM, 0.9f, 0.5f);
                    R.text(s, cx, y1 - 100 * u, 18 * u, padUi ? std::string(btn(PAD_A)) + " jump    " + btn(PAD_Y) + " ammo    " + btn(PAD_X) + " sense    " + btn(PAD_START) + " pause"
                                  : "1 / 2 ammo    E sense orbs    Esc pause", CREAM, 0.9f, 0.5f);
                }
            } else {
                Renderer::band(s, cx - 620 * u, y0 + 40 * u, 1240 * u, 190 * u, ink, 0.45f);
                R.text(s, cx, y0 + 58 * u, 84 * u, "Seven Orbs", CREAM, 1, 0.5f, 1);
                R.text(s, cx, y0 + 170 * u, 25 * u, "They are hidden inside. Break it open to find them.", GOLD, 1, 0.5f);
                optH = 58 * u; optW = 290 * u;
                for (int i = 0; i < KINDS; i++) {
                    bool on = i == kind;
                    optX[i] = cx + (i - (KINDS - 1) / 2.0f) * 310 * u;
                    optY[i] = y1 - 282 * u;
                    Renderer::rect(s, optX[i] - optW / 2, optY[i], optW, optH, ink, on ? 0.72f : 0.45f);
                    if (on) Renderer::rect(s, optX[i] - optW / 2, optY[i] + optH - 4 * u, optW, 4 * u, GOLD, 1);
                    R.text(s, optX[i], optY[i] + 11 * u, 28 * u, kKind[i].name, on ? GOLD : CREAM, on ? 1 : 0.75f, 0.5f);
                }
                Renderer::band(s, cx - 620 * u, y1 - 206 * u, 1240 * u, 176 * u, ink, 0.5f);
                if (touchUi) {
                    Touch::drawMenuBtn(s, R, touch.titlePlay, "Play", GOLD, true);
                    R.text(s, cx, y1 - 110 * u, 20 * u, "Drag left to walk (push further to run)    Drag right to look", CREAM, 0.9f, 0.5f);
                    R.text(s, cx, y1 - 76 * u, 20 * u, "Tap a structure or swipe to choose    Buttons to fire, jump, zoom and sense orbs", CREAM, 0.9f, 0.5f);
                } else {
                    float bl = 0.75f + 0.25f * std::sin(time * 3.5f);
                    R.text(s, cx, y1 - 188 * u, 34 * u, padUi ? std::string("D-pad to choose, ") + btn(PAD_A) + " to start" : "Arrow keys or click to choose, Enter to start", CREAM, bl, 0.5f);
                    R.text(s, cx, y1 - 128 * u, 20 * u, padUi ? std::string("Left stick walk    Press it to run    Right stick look    ") + (padPS ? "R2 fire    L2 zoom" : "RT fire    LT zoom")
                                  : "Mouse aim    Left click fire    Right click zoom    WASD walk    Shift run    Space jump", CREAM, 0.9f, 0.5f);
                    R.text(s, cx, y1 - 92 * u, 20 * u, padUi ? std::string(btn(PAD_A)) + " jump    " + btn(PAD_Y) + " change ammo    " + btn(PAD_X) + " sense orbs    " + btn(PAD_START) + " pause"
                                  : "1 iron ball    2 explosive shell    E sense orbs    Esc pause    F11 full screen", CREAM, 0.9f, 0.5f);
                }
            }
            return;
        }
        if (state == WIN) {
            float a = clampf(winT * 1.5f, 0, 1);
            if (narrow) {
                float top = std::max(y0 + 50 * u, H * 0.16f);
                float bandH = touchUi ? 550 * u : 460 * u;
                Renderer::band(s, 0, top, W, bandH, ink, 0.62f * a);
                R.text(s, cx, top + 24 * u, 56 * u, "All orbs found", CREAM, a, 0.5f, 1);
                Renderer::glow(s, cx, top + 188 * u, 128 * u, TEAL, 0.35f * a);
                R.text(s, cx, top + 126 * u, 108 * u, rank(), GOLD, a, 0.5f, 1);
                R.text(s, cx, top + 286 * u, 26 * u, std::to_string(shots) + " shots     " + clock(playTime), CREAM, a, 0.5f);
                R.text(s, cx, top + 328 * u, 19 * u, std::to_string(standing()) + "% of the " + kKind[kind].noun + " is still standing", CREAM, 0.85f * a, 0.5f);
                if (touchUi) touch.drawWin(s, R, kKind[kind].noun, a);
                else R.text(s, cx, top + 388 * u, 21 * u, (padUi ? std::string("Press ") + btn(PAD_A) : std::string("Click")) + " for a new " + kKind[kind].noun + "   " + (padUi ? btn(PAD_X) : "C") + " choose", TEAL, a * (0.75f + 0.25f * std::sin(time * 3.5f)), 0.5f);
            } else {
                Renderer::band(s, cx - 560 * u, 170 * u, 1120 * u, (touchUi ? 495 : 470) * u, ink, 0.62f * a);
                R.text(s, cx, 195 * u, 72 * u, "All orbs found", CREAM, a, 0.5f, 1);
                Renderer::glow(s, cx, 385 * u, 150 * u, TEAL, 0.35f * a);
                R.text(s, cx, 315 * u, 120 * u, rank(), GOLD, a, 0.5f, 1);
                R.text(s, cx, 485 * u, 28 * u, std::to_string(shots) + " shots     " + clock(playTime), CREAM, a, 0.5f);
                R.text(s, cx, 530 * u, 20 * u, std::to_string(standing()) + "% of the " + kKind[kind].noun + " is still standing", CREAM, 0.85f * a, 0.5f);
                if (touchUi) touch.drawWin(s, R, kKind[kind].noun, a);
                else R.text(s, cx, 585 * u, 24 * u, (padUi ? std::string("Press ") + btn(PAD_A) : std::string("Click")) + " for a new " + kKind[kind].noun + "     " + (padUi ? btn(PAD_X) : "C") + " to choose another", TEAL, a * (0.75f + 0.25f * std::sin(time * 3.5f)), 0.5f);
            }
            return;
        }
        // crosshair with reload ring
        float ready = 1 - reload / (ammo == 2 ? 0.9f : 0.65f), cy = H / 2;
        if (!(paused && touchUi)) {
            V3 ac = ammo == 2 ? V3(1, 0.5f, 0.25f) : CREAM;
            Renderer::ring(s, cx, cy, 19 * u, 0.86f, 1, ink, 0.45f);
            Renderer::ring(s, cx, cy, 18 * u, 0.88f, clampf(ready, 0, 1), ac, 0.95f);
            Renderer::ring(s, cx, cy, 3 * u, 0, 1, ac, 0.95f);
            float bx, by;
            if (blocked && R.project(blockAt, bx, by)) {
                Renderer::ring(s, bx, by, 9 * u, 0.6f, 1, V3(1, 0.3f, 0.2f), 0.9f);
                R.text(s, bx + 14 * u, by - 10 * u, 15 * u, "blocked", V3(1, 0.55f, 0.45f), 0.9f);
            }
        }
        // orbs, top centre
        float orbStep = narrow ? 42 * u : 46 * u;
        float ox = cx - (ORBS - 1) * orbStep * 0.5f;
        float orbBandW = narrow ? 460 * u : 520 * u;
        Renderer::band(s, cx - orbBandW * 0.5f, y0 + 14 * u, orbBandW, 58 * u, ink, 0.42f);
        for (int i = 0; i < ORBS; i++) {
            float x = ox + i * orbStep, y = y0 + 43 * u;
            if (i < found) { Renderer::glow(s, x, y, 30 * u, TEAL, 0.6f); Renderer::ring(s, x, y, 13 * u, 0, 1, TEAL, 1); Renderer::ring(s, x - 4 * u, y - 4 * u, 4 * u, 0, 1, V3(1), 0.8f); }
            else Renderer::ring(s, x, y, 13 * u, 0.80f, 1, CREAM, 0.65f);
        }
        // shots, time, and standing %, top corners
        float topRowY = narrow ? y0 + 82 * u : y0 + 24 * u;
        float leftTextX = touchUi ? x0 + 90 * touch.tu : x0 + 28 * u;
        R.text(s, x1 - 28 * u, topRowY, 26 * u, std::to_string(shots) + (shots == 1 ? " shot" : " shots"), CREAM, 1, 1);
        R.text(s, x1 - 28 * u, topRowY + 34 * u, 20 * u, clock(playTime), CREAM, 0.8f, 1);
        R.text(s, leftTextX, topRowY, 26 * u, std::to_string(standing()) + "%", CREAM, 1);
        R.text(s, leftTextX, topRowY + 34 * u, 18 * u, "still standing", CREAM, 0.8f);
        if (touchUi) {
            if (!paused) touch.drawPlay(s, R, ammo, shells, ready, sense, senseCd);
        } else {
            // ammo, bottom right
            for (int k = 1; k <= 2; k++) {
                float y = y1 - (k == 1 ? 112 : 64) * u, a = ammo == k ? 1 : 0.55f;
                if (ammo == k) Renderer::rect(s, x1 - 268 * u, y - 8 * u, 240 * u, 42 * u, ink, 0.55f);
                R.text(s, x1 - 254 * u, y, 21 * u, padUi ? (k == 1 ? "Iron ball" : "Shell") : k == 1 ? "1  Iron ball" : "2  Shell", k == 1 ? CREAM : V3(1, 0.62f, 0.36f), a);
                if (k == 2) R.text(s, x1 - 42 * u, y, 21 * u, "x" + std::to_string(shells), CREAM, a, 1);
            }
            // sense, bottom left
            float sx = x0 + 54 * u, sy = y1 - 62 * u;
            Renderer::ring(s, sx, sy, 28 * u, 0, 1, ink, 0.5f);
            Renderer::ring(s, sx, sy, 26 * u, 0.80f, 1 - senseCd / 16, TEAL, senseCd > 0 ? 0.5f : 1);
            R.text(s, sx, sy - (padUi && padPS ? 8 : 14) * u, (padUi && padPS ? 13 : 22) * u, padUi ? btn(PAD_X) : "E", CREAM, senseCd > 0 ? 0.5f : 1, 0.5f);
            R.text(s, sx + 42 * u, sy - 12 * u, 19 * u, sense > 0 ? "Sensing orbs" : senseCd > 0 ? "Recharging" : "Sense orbs", CREAM, 0.85f);
        }
        float msgY = y0 + (narrow ? 162 : 96) * u;
        if (msgT > 0) {
            float a = std::min(1.0f, msgT * 1.5f);
            float bw = narrow ? W : 840 * u;
            Renderer::band(s, cx - bw * 0.5f, msgY, bw, 92 * u, ink, 0.5f * a);
            R.text(s, cx, msgY + 8 * u, (narrow ? 28 : 34) * u, msg, TEAL, a, 0.5f);
            R.text(s, cx, msgY + 54 * u, (narrow ? 18 : 20) * u, sub, CREAM, a, 0.5f);
        } else if (playTime < 9 && shots == 0 && !(paused && touchUi)) {
            if (touchUi || narrow) {
                float bw = narrow ? W : 680 * u;
                Renderer::band(s, cx - bw * 0.5f, msgY, bw, 64 * u, ink, 0.32f);
                R.text(s, cx, msgY + 8 * u, 19 * u, kKind[kind].hint, CREAM, 0.95f, 0.5f);
                R.text(s, cx, msgY + 36 * u, 17 * u, "Every shot counts toward your rank.", CREAM, 0.85f, 0.5f);
            } else {
                R.text(s, cx, y1 - 150 * u, 22 * u, std::string(kKind[kind].hint) + " Every shot counts toward your rank.", CREAM, 0.9f, 0.5f);
            }
        }
        if (paused) {
            if (touchUi) {
                float titleY = touch.pauseBtn[0].y - touch.pauseBtn[0].h * 0.5f - 88 * u;
                R.text(s, cx, titleY, 64 * u, "Paused", CREAM, 1, 0.5f, 1);
                touch.drawPause(s, R, kKind[kind].noun, audio.muted);
            } else {
                R.text(s, cx, H * 0.34f, 64 * u, "Paused", CREAM, 1, 0.5f, 1);
                R.text(s, cx, H * 0.34f + 96 * u, 24 * u, padUi ? std::string("Press ") + btn(PAD_A) + " to continue" : "Click to continue", CREAM, 1, 0.5f);
                std::string fresh = std::string(" new ") + kKind[kind].noun + "     ";
                R.text(s, cx, H * 0.34f + 136 * u, 21 * u, padUi ? btn(PAD_Y) + fresh + btn(PAD_X) + " choose another     " + (WEB ? "" : std::string(btn(PAD_BACK)) + " quit")
                              : "N" + fresh + "C choose another     M mute     F11 full screen" + (WEB ? "" : "     Esc quit"), CREAM, 0.85f, 0.5f);
            }
        }
    }
    int standing() const { return world.origPieces ? (int)(100.0f * world.stats.attached / world.origPieces + 0.5f) : 100; }
};

// ---------------------------------------------------------------- scripted run used to test without a visible window

static void savePPM(const std::string& path, const std::vector<unsigned char>& rgb, int W, int H) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int y = H - 1; y >= 0; y--) fwrite(&rgb[(size_t)y * W * 3], 1, (size_t)W * 3, f);
    fclose(f);
}
static double ms() { using namespace std::chrono; return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count(); }

// Plays a whole game by itself, saving screenshots. Exits non-zero if it cannot be completed.
static int capture(Game& g, Renderer& R, const std::string& dir, uint32_t seed) {
    Scene s;
    std::vector<unsigned char> px;
    double worst = 0, sum = 0;
    int frames = -5;  // the first few frames include shader warm-up
    auto shot = [&](const char* name) { g.buildScene(s, R); R.draw(s, false); R.readback(px); savePPM(dir + "/" + name + ".ppm", px, R.W, R.H); };
    auto frame = [&](const Input& in, bool draw) {
        g.update(DT, in);
        if (!draw) return;
        double t = ms();
        g.buildScene(s, R);
        R.draw(s, false);
        glFinish();
        t = ms() - t;
        if (++frames > 0) { worst = std::max(worst, t); sum += t; }
    };
    Input idle;
    g.start(seed);
    g.time = 2;
    for (int i = 0; i < 5; i++) frame(idle, true);
    shot("01_title");
    g.padUi = g.padPS = true;  // gamepad prompts, with the longer PlayStation names
    shot("20_pad_title");
    g.state = Game::PLAY;
    g.paused = true;
    shot("21_pad_pause");
    g.padUi = g.padPS = g.paused = false;
    g.touchUi = true;          // touch controls and touch menus
    g.state = Game::TITLE;
    shot("22_touch_title");
    g.state = Game::PLAY;
    shot("23_touch_play");
    g.paused = true;
    shot("24_touch_pause");
    g.touchUi = g.paused = false;
    g.state = Game::PLAY;
    auto lookAtPoint = [&](V3 p) { V3 d = norm(p - g.eye()); g.yaw = std::atan2(d.x, -d.z); d = norm(p - g.eye()); g.pitch = std::asin(d.y); };
    frame(idle, true);
    shot("02_play");
    int k = 0;
    // Fire at walls, then hunt down each orb the way a player using the sense would.
    static const V3 aims[KINDS][3] = {{{5.8f, 3.4f, 5}, {-11.5f, 6.5f, 9}, {11.5f, 3, 9}}, {{-6, 5, 3.6f}, {7, 3, 3.5f}, {-6, 13, 3}}, {{6, 5, 4}, {-12, 9, 4}, {1, 6, 4.5f}}, {{-3.5f, 5, 6}, {11, 3.4f, 2.6f}, {0.8f, 10.5f, 5}}};
    for (V3 p : aims[g.kind]) {
        lookAtPoint(p);
        g.ammo = k == 1 ? 2 : 1;
        g.aim();
        g.fire();
        for (int i = 0; i < 62; i++) { frame(idle, i % 3 == 0); if (k == 1 && i == 38) shot("04_explosion"); if (k == 0 && i == 40) shot("03_first_hit"); }
        k++;
    }
    shot("05_damage");
    g.useSense();
    for (int i = 0; i < 40; i++) frame(idle, false);
    shot("06_sense");
    // Look around inside: hall, up the stairs, a bedroom.
    auto stand = [&](V3 p, V3 at, const char* name) {
        g.me.pos = g.me.prev = g.feet = p;
        g.me.vel = V3();
        lookAtPoint(at);
        for (int i = 0; i < 20; i++) frame(idle, true);
        shot(name);
    };
    if (g.kind == LIGHTHOUSE) {
        stand({-6, 0, 12}, {-6, 3, 3}, "10_door");
        stand({-6, 0.9f, 2.6f}, {-4.5f, 2.4f, -2}, "11_foot_of_stairs");
        stand({-7.2f, 4.5f, 0.9f}, {-4, 5.4f, -1}, "12_landing");
        stand({-5.2f, 15.3f, 1.1f}, {-6.4f, 16.3f, -0.6f}, "13_lamp_room");
        stand({-3.6f, 15.3f, 2.8f}, {-6.2f, 16.8f, 5}, "15_fog_bell");
        stand({5.4f, 1.2f, 2.2f}, {3.5f, 3.2f, -2}, "16_cottage");
        stand({5, 4.9f, -1.8f}, {9, 5.8f, 0.4f}, "17_loft");
        stand({-6, 0, 12}, {-6, 17, 5}, "18_bell_from_below");
        stand({19, 0, 23}, {-3, 6, 0}, "19_outside");
        stand({-17, 0, 14}, {-24, -1, -14}, "24_cliff");
        stand({-2.6f, 15.3f, 0}, {30, 0, -28}, "25_from_the_gallery");
    } else if (g.kind == CONSERVATORY) {
        stand({0, 0, 13}, {0, 4.5f, 5}, "10_door");
        stand({0, 0.45f, 6.2f}, {0, 3.6f, 0}, "11_fountain");
        stand({-3.2f, 0.45f, 2.2f}, {2.2f, 3.4f, -4.2f}, "12_stairs");
        stand({0, 4.2f, -5.9f}, {0, 3.4f, 4}, "13_gallery");
        stand({2.2f, 0.45f, 3.4f}, {-0.6f, 11, -0.8f}, "15_dome_from_below");
        stand({7.6f, 0.45f, 0}, {15, 2.4f, 0}, "16_flower_house");
        stand({-7.6f, 0.45f, 0}, {-15, 2.4f, 0}, "17_orangery");
        stand({15, 0, 17}, {0, 6, 0}, "19_outside");
        stand({24, 0, 5}, {10, 3, 0}, "22_wing_end");
        stand({-13, 0, -13}, {0, 6, 0}, "23_from_behind");
        stand({4.2f, 0, 18.5f}, {8, 0.8f, 13}, "24_flower_bed");
    } else if (g.kind == SHIP) {
        stand({-16, 0, 13}, {-6, 5, 5}, "10_scaffold");
        stand({-1.5f, 7, 3}, {7, 8.6f, 0.5f}, "11_main_deck");
        stand({3.4f, 7, 0.8f}, {6.3f, 8.4f, 2.3f}, "12_bell");
        stand({-2.8f, 7, 0}, {-9, 9, 0.6f}, "13_stern");
        stand({-1.2f, 4.2f, 1.2f}, {7, 5.2f, 2.6f}, "15_gun_deck");
        stand({3, 1.4f, 0}, {-8, 2.2f, 0.4f}, "16_hold");
        stand({-12.9f, 9.8f, -0.9f}, {-15.6f, 10.8f, 0.3f}, "17_captain");
        stand({-13, 12.6f, 0}, {4, 13, 0}, "18_from_the_poop");
        stand({9.2f, 7, -1}, {14, 8, 0.3f}, "19_forecastle");
        stand({24, 0, 16}, {2, 9, 0}, "22_bow");
        stand({12.5f, 0, 8.3f}, {8.8f, 2.6f, 3}, "27_hole");
        stand({7, 1.4f, -0.6f}, {9.2f, 2.4f, 3}, "28_hole_from_inside");
        stand({-2, 0, 17}, {3, 5, 6}, "29_fallen_mast");
        stand({-23, 0, -8}, {-4, 7, 0}, "23_stern_quarter");
        stand({22, 0, 22}, {13, 0, 13}, "24_rowing_boat");
        stand({17, 0, -7}, {-6, 1, -22}, "25_surf");
        stand({-14, 12.6f, 1}, {-32, 0, -20}, "26_out_to_sea");
    } else {
        stand({0, 0, 11.5f}, {0, 2.6f, 5}, "10_door");
        stand({1.2f, 0, 18.6f}, {5.3f, 0.7f, 14.6f}, "24_car");
        stand({9.6f, 0, 11.6f}, {5.3f, 0.7f, 14.6f}, "25_car_back");
        stand({2.0f, 0, 14.6f}, {5.3f, 0.8f, 14.6f}, "26_car_side");
        stand({0, 1.2f, 4}, {0, 3, -4}, "11_hall");
        stand({-9, 1.2f, 7.5f}, {-13, 2.2f, 3}, "12_library");
        stand({2.2f, 4.9f, 0.2f}, {0, 7.2f, 2.6f}, "15_attic_stairs");
        stand({-5.5f, 8.6f, 0}, {4, 9.2f, 0.3f}, "16_attic");
        stand({-13.2f, 1.2f, -3.6f}, {-15, 2.4f, -5}, "17_tower_door");
        stand({-15.9f, 1.2f, -5}, {-18, 3.0f, -5}, "18_tower");
        stand({-15.9f, 8.6f, -4.6f}, {-18, 9.4f, -5.6f}, "19_tower_top");
        stand({6.5f, 4.9f, 3.5f}, {5, 5.6f, -3}, "13_bedroom");
        stand({5.6f, 1.2f, 2.8f}, {5.8f, 2.7f, 5}, "22_looking_out");
        stand({-5.7f, 0, 9.0f}, {-5.7f, 2.6f, 0}, "23_looking_in");
        stand({6.5f, 4.9f, 3.5f}, {5, 5.6f, -3}, "13_bedroom");
    }
    if (g.kind == LIGHTHOUSE) stand({5, 4.9f, -1.8f}, {9, 5.8f, 0.4f}, "17_loft");
    if (g.kind == CONSERVATORY) stand({-2.6f, 0.45f, 0.4f}, {3.8f, 3.6f, 3.4f}, "11_from_inside");
    if (g.kind == SHIP) stand({-1.2f, 4.2f, 1.2f}, {7, 5.2f, 2.6f}, "15_gun_deck");
    if (g.kind == MANSION) lookAtPoint({5.5f, 6.0f, -3.4f});
    g.reload = 0; g.ammo = 1; g.aim(); g.fire();
    for (int i = 0; i < 25; i++) frame(idle, true);
    shot("14_indoor_shot");
    g.shots--;
    if (g.kind == MANSION) {  // crack a floor twice; it must still hold
        stand({-3.8f, 4.9f, 2.8f}, {-5.4f, 4.9f, 0.9f}, "27_floor");
        for (int k = 0; k < 2; k++) {
            g.reload = 0; g.aim(); g.fire(); g.shots--;
            for (int i = 0; i < 60; i++) frame(idle, i % 6 == 0);
        }
        shot("28_cracked_floor");
    }
    bool snap = false;
    for (int n = 0; n < 60 && g.found < ORBS; n++) {
        int best = -1;
        for (int i = 0; i < (int)g.orbs.size(); i++) if (g.orbs[i].state == 0) { best = i; break; }
        if (best < 0) break;
        V3 o = g.orbs[best].pos;
        float a = std::atan2(o.x, o.z + 0.01f);
        V3 at = g.ashore({std::sin(a) * 27, 0, std::cos(a) * 27});
        at.y = g.world.land.height(at.x, at.z);
        g.me.pos = g.me.prev = g.feet = at;
        g.me.vel = V3();
        lookAtPoint(o);
        g.reload = 0;
        g.ammo = g.shells > 0 && n % 3 == 2 ? 2 : 1;
        // aim straight at the orb: the ball has to chew through whatever is in front
        g.aim();
        g.target = o;
        V3 to = o - g.pivot();
        float x = std::sqrt(to.x * to.x + to.z * to.z), v2 = SPEED * SPEED, gr = 9.81f;
        float el = std::atan((v2 - std::sqrt(v2 * v2 - gr * (gr * x * x + 2 * to.y * v2))) / (gr * x));
        g.barrelDir = norm(norm(V3(to.x, 0, to.z)) * std::cos(el) + V3(0, std::sin(el), 0));
        g.fire();
        for (int i = 0; i < 80; i++) { g.reload = std::max(0.0f, g.reload); g.update(DT, idle); }
        if (g.found >= 1 && !snap) { frame(idle, true); shot("07_orb"); snap = true; }
        if (g.found == 4) { frame(idle, true); shot("08_ruin"); }
    }
    for (int i = 0; i < 420; i++) frame(idle, i % 6 == 0);
    shot("09_win");
    g.touchUi = true;
    shot("25_touch_win");
    g.touchUi = false;
    printf("%s seed %u: orbs %d/%d in %d shots, state %d, %d%% standing, frame avg %.1f ms worst %.1f ms (cpu+gpu), gpu %.1f ms, GL error %u\n",
           kKind[g.kind].arg, seed, g.found, ORBS, g.shots, (int)g.state, g.standing(), sum / std::max(1, frames), worst, R.gpuMs, glGetError());
    return g.found == ORBS && g.state == Game::WIN ? 0 : 1;
}

// Plays with SDL's virtual gamepad so the real event loop gets exercised. Frames are 1/60 s.
struct PadTest {
    int frame = 0, fails = 0, index = -1;
    float a = 0, b = 0, top = 0;
    void attach() { index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 15, 0); }
    void check(bool ok, const char* what) { printf("  [%s] %s\n", ok ? "ok" : "FAIL", what); fails += !ok; }
    bool step(Game& g, Pad& p) {
        int f = frame++;
        if (f < 5) return true;
        if (f <= 340 && !p.dev) { check(false, "gamepad detected"); return false; }
        SDL_Joystick* j = p.dev ? SDL_GameControllerGetJoystick(p.dev) : nullptr;
        auto axis = [&](int i, int v) { SDL_JoystickSetVirtualAxis(j, i, (int16_t)v); };
        auto tap = [&](int at, int btn) { if (f == at) SDL_JoystickSetVirtualButton(j, btn, 1); if (f == at + 4) SDL_JoystickSetVirtualButton(j, btn, 0); };
        if (f == 5) { axis(PAD_LT, -32768); axis(PAD_RT, -32768); check(g.padUi, "gamepad detected, prompts switched"); }
        tap(6, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        if (f == 9) check(g.kind == KINDS - 1 && g.state == Game::TITLE, "D-pad chooses another structure");
        tap(11, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        if (f == 14) check(g.kind == MANSION, "and back again");
        tap(16, PAD_A);
        if (f == 23) check(g.state == Game::PLAY && g.me.pos.y < 0.01f, "A starts the game without jumping");
        if (f == 25) { a = g.feet.z; axis(1, -32767); }
        if (f == 85) { check(std::fabs(a - g.feet.z - WALK) < 0.6f, "left stick walks forward at full speed"); axis(1, -18000); }
        if (f == 105) a = g.feet.z;
        if (f == 135) { check(a - g.feet.z > 0.4f && a - g.feet.z < WALK * 0.4f, "half stick walks slower"); axis(1, 0); b = g.yaw; axis(2, 32767); }
        if (f == 155) { check(g.yaw - b > 0.6f, "right stick turns right"); axis(2, 0); b = g.pitch; axis(3, -32767); }
        if (f == 170) { check(g.pitch - b > 0.2f, "right stick up looks up"); axis(3, 0); }
        if (f == 175) { check(g.shots == 0, "nothing fired yet"); axis(PAD_RT, 32767); }
        if (f == 180) axis(PAD_RT, -32768);
        if (f == 190) { check(g.shots == 1, "right trigger fires once"); axis(PAD_LT, 32767); }
        if (f == 210) { check(g.fov < 0.6f, "left trigger zooms"); axis(PAD_LT, -32768); }
        tap(215, PAD_Y);
        if (f == 222) check(g.ammo == 2, "Y changes ammo");
        tap(225, PAD_X);
        if (f == 232) check(g.sense > 0, "X senses orbs");
        tap(240, PAD_A);
        if (f > 240 && f < 290) top = std::max(top, g.feet.y);
        if (f == 290) check(top > 0.6f, "A jumps");
        tap(300, PAD_START);
        if (f == 310) check(g.paused, "Start pauses");
        tap(315, PAD_A);
        if (f == 325) check(!g.paused, "A continues");
        if (f == 340) SDL_JoystickDetachVirtual(index);
        if (f == 350) { check(!p.dev && g.paused && !g.padUi, "unplugging pauses the game"); printf(fails ? "gamepad: FAILED\n" : "gamepad: all passed\n"); return false; }
        return true;
    }
};

// Plays with synthetic SDL touch events so the real event loop and multi-touch logic get exercised.
struct TouchTest {
    int frame = 0, fails = 0;
    float a = 0, ax = 0, b = 0, top = 0;
    void check(bool ok, const char* what) { printf("  [%s] %s\n", ok ? "ok" : "FAIL", what); fails += !ok; }
    static void push(uint32_t type, SDL_FingerID id, float px, float py, float W, float H) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.touchId = 1;
        e.tfinger.fingerId = id;
        e.tfinger.x = px / std::max(1.0f, W);
        e.tfinger.y = py / std::max(1.0f, H);
        e.tfinger.pressure = type == SDL_FINGERUP ? 0.0f : 1.0f;
        SDL_PushEvent(&e);
    }
    bool step(Game& g) {
        int f = frame++;
        const Touch& t = g.touch;
        float W = t.W, H = t.H;
        auto down = [&](SDL_FingerID id, float x, float y) { push(SDL_FINGERDOWN, id, x, y, W, H); };
        auto move = [&](SDL_FingerID id, float x, float y) { push(SDL_FINGERMOTION, id, x, y, W, H); };
        auto up = [&](SDL_FingerID id, float x, float y) { push(SDL_FINGERUP, id, x, y, W, H); };
        auto tap = [&](int at, SDL_FingerID id, float x, float y) { if (f == at) down(id, x, y); if (f == at + 2) up(id, x, y); };

        if (f < 4) return true;
        // Title screen: tap Lighthouse card (finger id 0), swipe left to Ship, swipe right back, tap Mansion, tap Play.
        tap(5, 0, g.optX[LIGHTHOUSE], g.optY[LIGHTHOUSE] + g.optH * 0.5f);
        if (f == 10) check(g.touchUi && g.kind == LIGHTHOUSE && g.state == Game::TITLE, "tap chooses structure and enables touch UI");
        if (f == 12) down(0, W * 0.65f, H * 0.45f);
        if (f == 14) move(0, W * 0.35f, H * 0.45f);
        if (f == 15) up(0, W * 0.35f, H * 0.45f);
        if (f == 18) check(g.kind == SHIP && g.state == Game::TITLE, "swipe left chooses next structure");
        tap(20, 0, g.optX[MANSION], g.optY[MANSION] + g.optH * 0.5f);
        if (f == 25) check(g.kind == MANSION, "tap chooses mansion");
        tap(28, 0, t.titlePlay.x, t.titlePlay.y);
        if (f == 34) check(g.state == Game::PLAY && g.me.pos.y < 0.01f && g.shots == 0, "Play button starts without jumping or firing");

        // Virtual joystick walk, then sprint past outer edge.
        if (f == 38) { a = g.feet.z; down(0, t.baseX, t.baseY); }
        if (f == 39) move(0, t.baseX, t.baseY - t.stickR);
        if (f == 99) { check(std::fabs(a - g.feet.z - WALK) < 0.7f, "left joystick walks forward at full speed"); a = g.feet.z; move(0, t.baseX, t.baseY - t.stickR * 1.4f); }
        if (f == 159) { check(a - g.feet.z > WALK + 1.5f, "pushing past edge runs faster"); up(0, t.baseX, t.baseY - t.stickR * 1.4f); }

        // Direct drag look on right half.
        if (f == 165) { b = g.yaw; down(1, W * 0.65f, H * 0.45f); }
        if (f == 167) move(1, W * 0.65f + std::min(W, H) * 0.25f, H * 0.45f);
        if (f == 170) { check(g.yaw - b > 0.6f, "drag right turns right"); b = g.pitch; move(1, W * 0.65f + std::min(W, H) * 0.25f, H * 0.45f - std::min(W, H) * 0.15f); }
        if (f == 174) { check(g.pitch - b > 0.25f, "drag up looks up"); up(1, W * 0.65f + std::min(W, H) * 0.25f, H * 0.45f - std::min(W, H) * 0.15f); }

        // Zoom toggle on and off.
        tap(178, 1, t.btnZoom.x, t.btnZoom.y);
        if (f == 202) check(g.fov < 0.6f && t.zoom, "Zoom button toggles zoom on");
        tap(204, 1, t.btnZoom.x, t.btnZoom.y);
        if (f == 230) check(g.fov > 0.9f && !t.zoom, "Zoom button toggles zoom off");

        // Fire button + aim while holding Fire.
        if (f == 235) { b = g.yaw; down(1, t.btnFire.x, t.btnFire.y); }
        if (f == 238) move(1, t.btnFire.x + 40 * t.tu, t.btnFire.y);
        if (f == 241) move(1, t.btnFire.x + 120 * t.tu, t.btnFire.y);
        if (f == 244) up(1, t.btnFire.x + 120 * t.tu, t.btnFire.y);
        if (f == 248) check(g.shots >= 1 && g.yaw - b > 0.15f, "Fire shoots and dragging while firing aims");

        // Ammo switch, orb sense, jump.
        tap(252, 1, t.btnAmmo2.x, t.btnAmmo2.y);
        if (f == 257) check(g.ammo == 2, "Shell pill selects explosive shell");
        tap(260, 1, t.btnAmmo1.x, t.btnAmmo1.y);
        if (f == 265) check(g.ammo == 1, "Iron ball pill selects iron ball");
        tap(268, 0, t.btnSense.x, t.btnSense.y);
        if (f == 273) check(g.sense > 0, "Sense button senses orbs");
        tap(278, 1, t.btnJump.x, t.btnJump.y);
        if (f > 278 && f < 325) top = std::max(top, g.feet.y);
        if (f == 325) check(top > 0.6f, "Jump button jumps");

        // Multi-touch: walk with finger 0 while turning with finger 1 and firing with finger 2.
        if (f == 330) { ax = g.feet.x; a = g.feet.z; b = g.yaw; down(0, t.baseX, t.baseY); down(1, W * 0.62f, H * 0.40f); }
        if (f == 332) { move(0, t.baseX, t.baseY - t.stickR); move(1, W * 0.62f + std::min(W, H) * 0.15f, H * 0.40f); }
        if (f == 345) down(2, t.btnFire.x, t.btnFire.y);
        if (f == 348) up(2, t.btnFire.x, t.btnFire.y);
        if (f == 360) {
            check(std::hypot(g.feet.x - ax, g.feet.z - a) > 0.5f && g.yaw - b > 0.25f && g.shots >= 2, "multi-touch walks, aims and fires together");
            up(0, t.baseX, t.baseY - t.stickR); up(1, W * 0.62f + std::min(W, H) * 0.15f, H * 0.40f);
        }

        // Pause menu: Pause -> Mute -> Continue -> Pause -> Choose another.
        tap(366, 0, t.btnPause.x, t.btnPause.y);
        if (f == 372) check(g.paused, "Pause button pauses");
        tap(376, 0, t.pauseBtn[Touch::PA_MUTE].x, t.pauseBtn[Touch::PA_MUTE].y);
        if (f == 382) check(g.audio.muted, "Sound button mutes audio");
        tap(386, 0, t.pauseBtn[Touch::PA_CONTINUE].x, t.pauseBtn[Touch::PA_CONTINUE].y);
        if (f == 392) check(!g.paused, "Continue button resumes");
        tap(396, 0, t.btnPause.x, t.btnPause.y);
        tap(404, 0, t.pauseBtn[Touch::PA_CHOOSE].x, t.pauseBtn[Touch::PA_CHOOSE].y);
        if (f == 412) { check(g.state == Game::TITLE && !g.paused, "Choose another returns to title"); printf(fails ? "touch: FAILED\n" : "touch: all passed\n"); return false; }
        return true;
    }
};

int main(int argc, char** argv) {
    // Everything the main loop uses is static, because in a browser the loop outlives main().
    std::string capDir;
    static int kind = MANSION;
    static uint32_t seed = (uint32_t)std::chrono::system_clock::now().time_since_epoch().count();
    static bool padTest = false, touchTest = false;
    static double bench = 0;
    bool windowed = WEB, gles = WEB;
    int winW = 1600, winH = 900;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--capture") && i + 1 < argc) capDir = argv[++i];
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = (uint32_t)strtoul(argv[++i], nullptr, 10);
        else if (!strcmp(argv[i], "--structure") && i + 1 < argc) {
            for (kind = 0, i++; kind < KINDS && strcmp(argv[i], kKind[kind].arg);) kind++;
            if (kind == KINDS) { printf("--structure takes mansion, lighthouse, ship or conservatory\n"); return 1; }
        }
        else if (!strcmp(argv[i], "--windowed")) windowed = true;
        else if (!strcmp(argv[i], "--size") && i + 1 < argc && sscanf(argv[i + 1], "%dx%d", &winW, &winH) == 2) { i++; windowed = true; }
        else if (!strcmp(argv[i], "--gles")) gles = true;  // use the same OpenGL level as the browser version
        else if (!strcmp(argv[i], "--padtest")) padTest = windowed = true;
        else if (!strcmp(argv[i], "--touchtest")) touchTest = windowed = true;
        else if (!strcmp(argv[i], "--bench") && i + 1 < argc) bench = atof(argv[++i]);
        else { printf("usage: %s [--windowed] [--size WxH] [--structure mansion|lighthouse|ship|conservatory] [--seed N] [--bench SECONDS] [--padtest] [--touchtest] [--capture DIR] [--gles]\n", argv[0]); return 1; }
    }
    bool cap = !capDir.empty();
    if (padTest) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");  // handle touch directly without synthetic mouse clicks
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");  // render at full resolution on scaled Windows displays
    if (SDL_Init(SDL_INIT_VIDEO | (cap ? 0 : SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER))) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gles ? 0 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, gles ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    uint32_t wf = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (cap || padTest || touchTest || bench > 0 ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN) | (cap || windowed ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    static SDL_Window* win = SDL_CreateWindow("Seven Orbs", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, winW, winH, wf);
    if (!win || !SDL_GL_CreateContext(win)) { fprintf(stderr, "Could not create an OpenGL 3.3 window: %s\n", SDL_GetError()); return 1; }
#ifndef __EMSCRIPTEN__
    setIcon(win);
#endif
    static Renderer R;
    if (!R.init(SDL_GL_GetProcAddress)) return 1;
    static Game g;
    g.kind = kind;
    if (cap) { R.autoScale = false; R.resize(winW, winH); int r = capture(g, R, capDir, seed); SDL_Quit(); return r; }

    if (!g.audio.init()) fprintf(stderr, "No audio device: %s\n", SDL_GetError());
    SDL_GL_SetSwapInterval(bench > 0 || padTest || touchTest ? 0 : 1);
    g.start(seed);
#ifdef __EMSCRIPTEN__
    g.touchUi = EM_ASM_INT({ return window.matchMedia && window.matchMedia('(pointer: coarse)').matches ? 1 : 0; }) != 0;
    g.touch.fullscreenOk = EM_ASM_INT({ return (document.fullscreenEnabled || document.webkitFullscreenEnabled) ? 1 : 0; }) != 0;
#endif
    static Input in;
    static Pad pad;
    static PadTest test;
    static TouchTest ttest;
    static bool clicked = false;  // a quick click can press and release within one frame
    static bool mouseFire = false, mouseZoom = false, padRun = false, padJumpHeld = false;
    if (padTest) { pad.virtualOnly = true; test.attach(); }
    static Scene s;
    static bool quit = false;
    static uint64_t last = SDL_GetPerformanceCounter();
    static const uint8_t* keys = SDL_GetKeyboardState(nullptr);
    static auto toggleFullscreen = [] {
#ifdef __EMSCRIPTEN__
        EM_ASM({
            if (document.fullscreenElement || document.webkitFullscreenElement) (document.exitFullscreen || document.webkitExitFullscreen).call(document);
            else if (document.documentElement.requestFullscreen) document.documentElement.requestFullscreen().catch(() => {});
            else if (document.documentElement.webkitRequestFullscreen) document.documentElement.webkitRequestFullscreen();
        });
#else
        SDL_SetWindowFullscreen(win, (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
#endif
    };
    static auto pause = [](bool p) {
        g.paused = p;
        mouseFire = mouseZoom = padRun = false;
        padJumpHeld = true;
        g.touch.clearFingers();
        if (p || g.state != Game::PLAY) g.touch.zoom = false;
        SDL_SetRelativeMouseMode(!p && g.state == Game::PLAY && !g.touchUi ? SDL_TRUE : SDL_FALSE);
    };
    // The main button: start, continue, or the next mansion. Returns false during play.
    static auto confirm = [] {
        if (g.state == Game::TITLE) { g.state = Game::PLAY; pause(false); }
        else if (g.state == Game::WIN) { if (g.winT > 1.2f) { g.start(++seed); g.state = Game::PLAY; pause(false); } }
        else if (g.paused) pause(false);
        else return false;
        return true;
    };
    // Back to the title screen to choose another structure.
    static auto toTitle = [] { if (g.paused || (g.state == Game::WIN && g.winT > 1.2f)) { g.state = Game::TITLE; pause(false); g.start(++seed); } };
    static bool layoutReady = false;
    static const double t0 = ms();
    static int benchFrames = 0;
    static double cpuSum = 0, cpuWorst = 0;
    // One frame. Returns false when the game should end.
    static auto tick = []() -> bool {
        if (bench > 0 && ms() - t0 > bench * 1000) {
            printf("bench: %d frames, %.0f fps, window %dx%d, scene %dx%d, gpu %.1f ms, game and physics avg %.1f worst %.1f ms\n",
                   benchFrames, benchFrames / bench, R.W, R.H, R.rW, R.rH, R.gpuMs, cpuSum / benchFrames, cpuWorst);
            return false;
        }
        benchFrames++;
        if (!layoutReady) {
            int iw = 1600, ih = 900;
            SDL_GL_GetDrawableSize(win, &iw, &ih);
            g.touch.layout((float)iw, (float)ih, Game::hudUnit((float)iw, (float)ih), WEB);
            layoutReady = true;
        }
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit = true;
            else if (e.type == SDL_WINDOWEVENT && (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST || e.window.event == SDL_WINDOWEVENT_HIDDEN || e.window.event == SDL_WINDOWEVENT_MINIMIZED) && g.state == Game::PLAY) pause(true);
            else if (e.type == SDL_MOUSEMOTION && e.motion.which != SDL_TOUCH_MOUSEID && g.state == Game::PLAY && !g.paused) {
                float k = 0.0021f * g.fov / 1.05f;
                g.yaw += e.motion.xrel * k;
                g.pitch = clampf(g.pitch - e.motion.yrel * k, -LOOK_MAX, LOOK_MAX);
            } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.which != SDL_TOUCH_MOUSEID) {
                g.padUi = g.touchUi = false;
                if (g.state == Game::PLAY && !g.paused) SDL_SetRelativeMouseMode(SDL_TRUE);
                int over = -1;
                if (g.state == Game::TITLE) {  // the event is in window units, the names in pixels
                    int ww, wh;
                    SDL_GetWindowSize(win, &ww, &wh);
                    float x = (float)e.button.x * R.W / std::max(1, ww), y = (float)e.button.y * R.H / std::max(1, wh);
                    for (int i = 0; i < KINDS; i++) if (std::fabs(x - g.optX[i]) < g.optW / 2 && y > g.optY[i] && y < g.optY[i] + g.optH) over = i;
                }
                if (over >= 0 && over != g.kind) g.choose(over, seed);
                else if (confirm()) {}
                else if (e.button.button == 1) mouseFire = clicked = true;
                else if (e.button.button == 3) mouseZoom = true;
            } else if (e.type == SDL_MOUSEBUTTONUP && e.button.which != SDL_TOUCH_MOUSEID) {
                if (e.button.button == 1) mouseFire = false;
                if (e.button.button == 3) mouseZoom = false;
            } else if (e.type == SDL_MOUSEWHEEL && g.state == Game::TITLE) { if (e.wheel.y) g.choose(g.kind + (e.wheel.y < 0 ? 1 : -1), seed); }
            else if (e.type == SDL_MOUSEWHEEL && g.state == Game::PLAY && !g.paused) { g.ammo = 3 - g.ammo; g.audio.play(S_CLICK, 0.5f); }
            else if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) {
                if (e.type == SDL_FINGERDOWN) {
                    if (!g.touchUi) { g.touchUi = true; g.padUi = false; SDL_SetRelativeMouseMode(SDL_FALSE); }
                }
                bool inPlay = g.state == Game::PLAY && !g.paused;
                if (e.type == SDL_FINGERDOWN) g.touch.onDown(e.tfinger.fingerId, e.tfinger.x, e.tfinger.y, inPlay);
                else if (e.type == SDL_FINGERMOTION) g.touch.onMove(e.tfinger.fingerId, e.tfinger.x, e.tfinger.y, inPlay);
                else g.touch.onUp(e.tfinger.fingerId, e.tfinger.x, e.tfinger.y, inPlay);
                if (g.touch.pauseReq) { g.touch.pauseReq = false; if (g.state == Game::PLAY && !g.paused) pause(true); }
                if (g.touch.senseReq) { g.touch.senseReq = false; if (g.state == Game::PLAY && !g.paused) g.useSense(); }
                if (g.touch.ammoReq) {
                    if (g.state == Game::PLAY && !g.paused && g.ammo != g.touch.ammoReq) { g.ammo = g.touch.ammoReq; g.audio.play(S_CLICK, 0.5f); }
                    g.touch.ammoReq = 0;
                }
                if (g.touch.titleSwipe) {
                    if (g.state == Game::TITLE) g.choose(g.kind + g.touch.titleSwipe, seed);
                    g.touch.titleSwipe = 0;
                }
                if (g.touch.tapReady) {
                    float tx = g.touch.tapX, ty = g.touch.tapY;
                    g.touch.tapReady = false;
                    if (g.state == Game::TITLE) {
                        int over = -1;
                        for (int i = 0; i < KINDS; i++) if (std::fabs(tx - g.optX[i]) < g.optW / 2 && ty > g.optY[i] && ty < g.optY[i] + g.optH) over = i;
                        if (over >= 0 && over != g.kind) g.choose(over, seed);
                        else confirm();
                    } else if (g.paused) {
                        for (int i = 0; i < Touch::PA_COUNT; i++) {
                            if (!g.touch.pauseShow[i] || !g.touch.pauseBtn[i].hit(tx, ty, 1.08f)) continue;
                            if (i == Touch::PA_CONTINUE) pause(false);
                            else if (i == Touch::PA_NEW) { g.start(++seed); pause(false); }
                            else if (i == Touch::PA_CHOOSE) toTitle();
                            else if (i == Touch::PA_MUTE) { g.audio.muted = !g.audio.muted; g.audio.play(S_CLICK, 0.5f); }
                            else if (i == Touch::PA_FULL) toggleFullscreen();
                            else if (i == Touch::PA_QUIT && !WEB) quit = true;
                            break;
                        }
                    } else if (g.state == Game::WIN && g.winT > 1.2f) {
                        if (g.touch.winNew.hit(tx, ty, 1.08f)) confirm();
                        else if (g.touch.winChoose.hit(tx, ty, 1.08f)) toTitle();
                    }
                }
            } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                int k = e.key.keysym.scancode;
                g.padUi = g.touchUi = false;
                if (k == SDL_SCANCODE_ESCAPE) { if (g.state == Game::PLAY && !g.paused) pause(true); else if (!WEB) quit = true; }
                else if (k == SDL_SCANCODE_F11) toggleFullscreen();
                else if (k == SDL_SCANCODE_M) g.audio.muted = !g.audio.muted;
                else if (g.state == Game::TITLE && (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_A)) g.choose(g.kind - 1, seed);
                else if (g.state == Game::TITLE && (k == SDL_SCANCODE_RIGHT || k == SDL_SCANCODE_D)) g.choose(g.kind + 1, seed);
                else if (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) confirm();
                else if (k == SDL_SCANCODE_C && (g.paused || g.state == Game::WIN)) toTitle();
                else if (k == SDL_SCANCODE_N && g.paused) { g.start(++seed); pause(false); }
                else if (g.state == Game::PLAY && !g.paused) {
                    if (k == SDL_SCANCODE_1 || k == SDL_SCANCODE_2) { g.ammo = k == SDL_SCANCODE_1 ? 1 : 2; g.audio.play(S_CLICK, 0.5f); }
                    if (k == SDL_SCANCODE_E) g.useSense();
                }
            } else if (e.type == SDL_CONTROLLERDEVICEADDED) {
                pad.open(e.cdevice.which);
                g.padUi = pad.dev;
                if (pad.dev) g.touchUi = false;
                g.padPS = pad.playstation;
            } else if (e.type == SDL_CONTROLLERDEVICEREMOVED && e.cdevice.which == pad.id) {
                pad.close();
                g.padUi = false;
                for (int i = 0; i < SDL_NumJoysticks(); i++) pad.open(i);  // fall back to another one
                if (g.state == Game::PLAY && !g.paused) pause(true);
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.which == pad.id) {
                int b = e.cbutton.button;
                bool wasPaused = g.paused;
                g.padUi = true; g.touchUi = false;
                if (g.state == Game::TITLE && (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT || b == PAD_LB)) g.choose(g.kind - 1, seed);
                else if (g.state == Game::TITLE && (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT || b == PAD_RB)) g.choose(g.kind + 1, seed);
                else if ((b == PAD_A || b == PAD_START) && confirm()) {}
                else if (b == PAD_X && (wasPaused || g.state == Game::WIN)) toTitle();
                else if (b == PAD_START) pause(true);
                else if (wasPaused && b == PAD_Y) { g.start(++seed); pause(false); }
                else if (wasPaused && b == PAD_BACK && !WEB) quit = true;
                else if (g.state == Game::PLAY && !g.paused) {
                    if (b == PAD_Y || b == PAD_LB || b == PAD_RB) { g.ammo = 3 - g.ammo; g.audio.play(S_CLICK, 0.5f); }
                    if (b == PAD_X) g.useSense();
                    if (b == PAD_LS) padRun = !padRun;
                }
            }
        }
        in.f = keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]; in.b = keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN];
        in.l = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]; in.r = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];
        // Gamepad + touch. Jump must be released first, so the A that starts the game does not also jump.
        float padX, padY, lookX, lookY;
        pad.stick(PAD_LX, padX, padY);
        pad.stick(PAD_RX, lookX, lookY);
        if (padX == 0 && padY == 0) padRun = false;
        if (!pad.button(PAD_A)) padJumpHeld = false;
        if (padX != 0 || padY != 0 || lookX != 0 || lookY != 0 || pad.trigger(PAD_RT)) { g.padUi = true; g.touchUi = false; }
        in.mx = clampf(padX + g.touch.mx, -1.0f, 1.0f);
        in.my = clampf(padY + g.touch.my, -1.0f, 1.0f);
        in.fast = keys[SDL_SCANCODE_LSHIFT] || padRun || g.touch.run;
        in.jump = keys[SDL_SCANCODE_SPACE] || (pad.button(PAD_A) && !padJumpHeld) || g.touch.jumpActive();
        in.fire = mouseFire || clicked || pad.trigger(PAD_RT) || g.touch.fireActive();
        clicked = false;
        in.zoom = mouseZoom || pad.trigger(PAD_LT) || g.touch.zoom;
        uint64_t now = SDL_GetPerformanceCounter();
        float dt = std::min(0.1f, (float)((double)(now - last) / (double)SDL_GetPerformanceFrequency()));
        last = now;
        if (padTest) {
            dt = DT;
            if (!test.step(g, pad)) return false;
        } else if (touchTest) {
            dt = DT;
            if (!ttest.step(g)) return false;
        }
        if (g.state == Game::PLAY && !g.paused) {
            // Squared response: fine aim near the centre, quick turns at the edge. Slower when zoomed in.
            float k = std::sqrt(lookX * lookX + lookY * lookY) * dt * g.fov / 1.05f;
            g.yaw += lookX * k * PAD_TURN;
            g.pitch = clampf(g.pitch + lookY * k * PAD_TURN * 0.65f, -LOOK_MAX, LOOK_MAX);
            if (g.touch.lookDx != 0 || g.touch.lookDy != 0) {
                float tk = 3.2f / std::max(1.0f, std::min(g.touch.W, g.touch.H)) * (g.fov / 1.05f);
                g.yaw += g.touch.lookDx * tk;
                g.pitch = clampf(g.pitch - g.touch.lookDy * tk * 0.85f, -LOOK_MAX, LOOK_MAX);
            }
        }
        g.touch.consumeStep();
        Game::State before = g.state;
        if (bench > 0) {  // circle the house and keep firing
            g.state = Game::PLAY;
            in.fire = in.l = true;
            g.yaw = std::atan2(-g.feet.x, g.feet.z) + 0.25f * std::sin(g.time);
        }
        double cpu0 = ms();
        g.update(dt, in);
        double cpu = ms() - cpu0;
        cpuSum += cpu;
        cpuWorst = std::max(cpuWorst, cpu);
        if (g.rumble > 0) {
            pad.rumble(g.rumble, 160);
#ifdef __EMSCRIPTEN__
            if (g.touchUi) EM_ASM({ if (navigator.vibrate) navigator.vibrate($0); }, (int)(25 + g.rumble * 55));
#endif
            g.rumble = 0;
        }
        if (bench <= 0 && g.state != before) pause(false);  // releases the mouse on the win screen
        int w, h;
#ifdef __EMSCRIPTEN__
        // The page's CSS decides how big the canvas looks; give it one pixel per screen pixel.
        double cw = 1, ch = 1, dpr = emscripten_get_device_pixel_ratio();
        emscripten_get_element_css_size("#canvas", &cw, &ch);
        int haveW = 0, haveH = 0;
        w = std::max(64, (int)(cw * dpr + 0.5)); h = std::max(64, (int)(ch * dpr + 0.5));
        emscripten_get_canvas_element_size("#canvas", &haveW, &haveH);
        if (w != haveW || h != haveH || benchFrames == 1) {
            if (w != haveW || h != haveH) emscripten_set_canvas_element_size("#canvas", w, h);
            g.touch.dpr = (float)dpr;
            g.touch.safeT = (float)(EM_ASM_DOUBLE({ return parseFloat(getComputedStyle(document.documentElement).getPropertyValue('--sat')) || 0; }) * dpr);
            g.touch.safeR = (float)(EM_ASM_DOUBLE({ return parseFloat(getComputedStyle(document.documentElement).getPropertyValue('--sar')) || 0; }) * dpr);
            g.touch.safeB = (float)(EM_ASM_DOUBLE({ return parseFloat(getComputedStyle(document.documentElement).getPropertyValue('--sab')) || 0; }) * dpr);
            g.touch.safeL = (float)(EM_ASM_DOUBLE({ return parseFloat(getComputedStyle(document.documentElement).getPropertyValue('--sal')) || 0; }) * dpr);
        }
#else
        SDL_GL_GetDrawableSize(win, &w, &h);
#endif
        R.frameMs = dt * 1000;
        R.cpuMs = (float)cpu;
        R.resize(w, h);
        g.buildScene(s, R);
        R.draw(s, true);
        SDL_GL_SwapWindow(win);
        return !quit;
    };
#ifdef __EMSCRIPTEN__
    // The browser swallows the Esc that releases the mouse, so pause when the mouse is released.
    emscripten_set_pointerlockchange_callback(EMSCRIPTEN_EVENT_TARGET_DOCUMENT, nullptr, false, [](int, const EmscriptenPointerlockChangeEvent* e, void*) -> bool {
        if (!e->isActive && g.state == Game::PLAY && !g.paused && !g.padUi && !g.touchUi) pause(true);
        return true;
    });
    emscripten_set_main_loop([] { if (!tick()) emscripten_cancel_main_loop(); }, 0, true);
#else
    while (tick()) {}
#endif
    pad.close();
    g.audio.shutdown();
    SDL_Quit();
    return test.fails || ttest.fails ? 1 : 0;
}
