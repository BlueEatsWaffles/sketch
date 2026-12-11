#include "FrameGapsCore.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>

namespace fgcore {

namespace {

constexpr float kInner = 0.3f;    // the small "inner" hitbox (hitting a block with it = dead)
constexpr int kRobotBoost = 40;   // robot: ticks a held jump keeps going up

float sizeOf(bool mini) { return mini ? 0.85f : 1.f; }  // ship / UFO / swing size factor

// orb jump strength per mode (cube, ship, ball, ufo, wave, robot, spider, swing)
constexpr float kOrbYellow[ModeCount] = {1.00f, 0.70f, 0.70f, 0.70f, 0.f, 0.90f, 0.70f, 0.70f};
constexpr float kOrbPink[ModeCount] = {0.72f, 0.37f, 0.54f, 0.42f, 0.f, 0.72f, 0.50f, 0.37f};
constexpr float kOrbRed[ModeCount] = {1.38f, 1.00f, 0.94f, 1.02f, 0.f, 1.28f, 0.94f, 1.00f};
constexpr float kPad[3] = {1.0f, 0.56f, 1.25f};  // yellow, pink, red pads

bool flying(int mode) { return mode == Ship || mode == Ufo || mode == Wave || mode == Swing; }

// does the player box (x, y half sizes) touch this shape?
bool boxHits(Shape const& s, float cx, float cy, float hw, float hh) {
    float bx0 = cx - hw, bx1 = cx + hw, by0 = cy - hh, by1 = cy + hh;
    if (bx1 <= s.x0 || bx0 >= s.x1 || by1 <= s.y0 || by0 >= s.y1) return false;
    if (s.geo == 0) return true;
    if (s.geo == 2) {
        float qx = std::clamp(s.cx, bx0, bx1), qy = std::clamp(s.cy, by0, by1);
        float dx = s.cx - qx, dy = s.cy - qy;
        return dx * dx + dy * dy < s.r * s.r;
    }
    // convex polygon vs box: separating axis test (box axes are done by the bounds check above)
    int n = s.n;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float ex = s.px[j] - s.px[i], ey = s.py[j] - s.py[i];
        float nx = -ey, ny = ex;
        float pmin = 1e30f, pmax = -1e30f;
        for (int k = 0; k < n; k++) {
            float d = s.px[k] * nx + s.py[k] * ny;
            pmin = std::min(pmin, d);
            pmax = std::max(pmax, d);
        }
        float c = cx * nx + cy * ny;
        float r = hw * std::fabs(nx) + hh * std::fabs(ny);
        if (c + r <= pmin || c - r >= pmax) return false;
    }
    return true;
}

// slope triangle: the long side as a line y = a*x + b over x0..x1, and whether
// the solid part is under it (a floor slope) or over it (a ceiling slope)
struct SlopeInfo {
    float a = 0, b = 0;
    bool floorSlope = true;
    bool ok = false;
};
SlopeInfo slopeOf(Shape const& s) {
    SlopeInfo r;
    if (s.geo != 1 || s.n != 3) return r;
    // the right-angle corner shares x with one corner and y with the other
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3, k = (i + 2) % 3;
        bool rightAngle = (std::fabs(s.px[i] - s.px[j]) < 0.01f && std::fabs(s.py[i] - s.py[k]) < 0.01f) ||
                          (std::fabs(s.px[i] - s.px[k]) < 0.01f && std::fabs(s.py[i] - s.py[j]) < 0.01f);
        if (!rightAngle) continue;
        float dx = s.px[k] - s.px[j];
        if (std::fabs(dx) < 0.01f) return r;
        r.a = (s.py[k] - s.py[j]) / dx;
        r.b = s.py[j] - r.a * s.px[j];
        r.floorSlope = s.py[i] < (s.y0 + s.y1) * 0.5f;  // right angle at the bottom = solid below the slope
        r.ok = true;
        return r;
    }
    return r;
}

float jumpVel(Params const& R, int mode, bool mini, bool up) {
    float l = R.jumpV[Params::key2(mode, mini, up)];
    if (l > 0.f) return l;
    float m = mini ? 0.8f : 1.f;
    switch (mode) {
        case Cube: return R.jump * m;
        case Robot: return R.jump * 0.6f * m;
        case Ball: return R.jump * 0.3f * m;
        case Ufo: return mini ? 6.8f : 7.f;
        default: return R.jump * m;
    }
}

// change of vy in one tick while in the air (world units, sign included)
float accelOf(Params const& R, int mode, bool mini, bool up, bool hold, float vy) {
    float f = up ? -1.f : 1.f;
    bool falling = vy * f < 0.f;
    float l = R.accel[Params::key(mode, mini, up, hold, falling)];
    if (l != 0.f) return l;
    float gt = R.g * R.tj;
    float ps = sizeOf(mini);
    switch (mode) {
        case Ship: {
            float a = hold ? -1.f : (falling ? 0.8f : 1.2f);
            float boost = hold && falling ? 0.5f : 0.4f;
            return -gt * f * a * boost / ps;
        }
        case Swing: {
            float a = falling ? 0.8f : 1.2f;
            return -gt * f * a * 0.4f / ps;
        }
        case Ufo: return -gt * f * (falling ? 0.8f : 1.2f) * 0.5f / ps;
        case Ball: return -gt * f * 0.6f;
        case Wave: return 0.f;
        default: return -gt * f;
    }
}

void capVy(Params const& R, P& p) {
    bool mini = p.flags & F_MINI, up = p.flags & F_UPSIDE;
    int k = Params::key2(p.mode, mini, up);
    float f = up ? -1.f : 1.f;
    float hi, lo;
    if (p.mode == Ship || p.mode == Ufo || p.mode == Swing) {
        float ps = sizeOf(mini);
        hi = (up ? 6.4f : 8.f) / ps;
        lo = -(up ? 8.f : 6.4f) / ps;
    } else {
        // only the fall is limited
        hi = up ? R.term : 1e9f;
        lo = up ? -1e9f : -R.term;
        (void)f;
    }
    if (R.capUp[k] > 0.f) hi = R.capUp[k];
    if (R.capDown[k] < 0.f) lo = R.capDown[k];
    p.vy = std::clamp(p.vy, lo, hi);
}

void flip(P& p) { p.flags ^= F_UPSIDE; }

// spider: jump straight to the nearest surface on the other side
void spiderJump(P& p, float cx, Sim::Ctx const& c, float hw, float hh) {
    float f = (p.flags & F_UPSIDE) ? -1.f : 1.f;
    float best = f > 0.f ? static_cast<float>(p.ceil) - hh : static_cast<float>(p.floor) + hh;
    bool found = f > 0.f ? p.ceil < 30000 : p.floor > -30000;
    for (Shape const* s : *c.around) {
        if (s->kind != Kind::Solid && s->kind != Kind::Slope) continue;
        if (s->x1 <= cx - hw || s->x0 >= cx + hw) continue;
        if (f > 0.f) {
            if (s->y0 >= p.y + hh - 1.f && s->y0 - hh < best) {
                best = s->y0 - hh;
                found = true;
            }
        } else {
            if (s->y1 <= p.y - hh + 1.f && s->y1 + hh > best) {
                best = s->y1 + hh;
                found = true;
            }
        }
    }
    flip(p);
    p.vy = 0.f;
    p.boost = 0;
    if (found) {
        p.y = best;
        p.flags |= F_GROUND;
    } else {
        p.flags &= ~F_GROUND;
    }
}

}  // namespace

float Params::halfW(int mode, bool mini) const {
    float l = half[mode & 7][mini ? 1 : 0][0];
    return l > 0.f ? l : (mini ? 9.f : 15.f);
}
float Params::halfH(int mode, bool mini) const {
    float l = half[mode & 7][mini ? 1 : 0][1];
    return l > 0.f ? l : (mini ? 9.f : 15.f);
}

// ---------------------------------------------------------------------------
//  One tick for one player
// ---------------------------------------------------------------------------
Sim::Out Sim::step(P& p, bool hold, bool press, Ctx const& c) {
    Params const& R = *c.prm;
    bool mini = p.flags & F_MINI;
    bool up = p.flags & F_UPSIDE;
    float f = up ? -1.f : 1.f;
    bool ground = p.flags & F_GROUND;
    float dxs = c.x1 - c.x0;
    float hw = R.halfW(p.mode, mini), hh = R.halfH(p.mode, mini);
    float tp = R.tpLearned > 0.f ? R.tpLearned : R.tp;
    float y0 = p.y;

    // 1. speed (like the game's updateJump)
    switch (p.mode) {
        case Cube:
        case Robot:
            if (ground && hold) {
                p.vy = f * jumpVel(R, p.mode, mini, up);
                ground = false;
                p.boost = p.mode == Robot ? kRobotBoost : 0;
            } else if (p.mode == Robot && hold && p.boost > 0 && !ground) {
                p.boost--;  // a held robot jump keeps its speed for a moment
            } else {
                if (!hold) p.boost = 0;
                p.vy += accelOf(R, p.mode, mini, up, hold, p.vy);
            }
            break;
        case Ball:
            if (ground && press) {
                flip(p);
                up = !up;
                p.vy = -(up ? -1.f : 1.f) * jumpVel(R, Ball, mini, up);  // off toward the new floor
                f = up ? -1.f : 1.f;
                ground = false;
            } else {
                p.vy += accelOf(R, p.mode, mini, up, hold, p.vy);
            }
            break;
        case Spider:
            if (ground && press) {
                spiderJump(p, c.x1, c, hw, hh);
                up = p.flags & F_UPSIDE;
                f = up ? -1.f : 1.f;
                ground = p.flags & F_GROUND;
                y0 = p.y;
            } else {
                p.vy += accelOf(R, p.mode, mini, up, hold, p.vy);
            }
            break;
        case Ufo:
            if (press) {
                p.vy = f * jumpVel(R, Ufo, mini, up);
                ground = false;
            } else {
                p.vy += accelOf(R, p.mode, mini, up, hold, p.vy);
            }
            break;
        case Swing:
            if (press) {
                flip(p);
                up = !up;
                f = -f;
                ground = false;
            }
            p.vy += accelOf(R, p.mode, mini, up, hold, p.vy);
            break;
        case Ship:
            p.vy += accelOf(R, p.mode, mini, up, hold, p.vy);
            break;
        case Wave:
            break;
        default:
            break;
    }
    if (p.mode != Wave) capVy(R, p);

    // 2. move
    if (p.mode == Wave) {
        float slope = R.waveSlope[mini ? 1 : 0];
        float dy = f * (hold ? 1.f : -1.f) * slope * dxs;
        p.vy = tp > 0.f ? dy / tp : 0.f;
        p.y += dy;
    } else {
        p.y += p.vy * tp;
    }
    float cx = c.x1;
    ground = false;

    // 3. floor and ceiling of the level, blocks and slopes (in "gravity" terms: u = f * y, gravity pulls u down)
    float u = f * p.y, u0 = f * y0;
    float vu = f * p.vy;
    float tol = p.mode == Ship ? 6.f : 10.f;
    auto landOn = [&](float top) {  // something under the player (gravity side) with its surface at u = top
        u = top + hh;
        if (vu < 0.f) vu = 0.f;
        ground = true;
    };
    auto bumpInto = [&](float bottom) {  // something over the player with its surface at u = bottom
        u = bottom - hh;
        if (vu > 0.f) vu = 0.f;
    };
    {
        float gFloor = f > 0.f ? static_cast<float>(p.floor) : -static_cast<float>(p.ceil);
        float gCeil = f > 0.f ? static_cast<float>(p.ceil) : -static_cast<float>(p.floor);
        if (gFloor > -29999.f && u - hh < gFloor) landOn(gFloor);
        if (gCeil < 29999.f && u + hh > gCeil) bumpInto(gCeil);
    }
    // blocks
    for (Shape const* s : *c.around) {
        if (s->kind != Kind::Solid) continue;
        float py = f * u;
        if (cx + hw <= s->x0 || cx - hw >= s->x1 || py + hh <= s->y0 || py - hh >= s->y1) continue;
        float sLo = f > 0.f ? s->y0 : -s->y1, sHi = f > 0.f ? s->y1 : -s->y0;
        float mid = (sLo + sHi) * 0.5f;
        if (vu <= 0.001f && u - hh + tol >= sHi && u + hh >= mid && u0 - hh >= sHi - tol - std::fabs(u - u0)) {
            landOn(sHi);
        } else if (vu >= -0.001f && u + hh - tol <= sLo && u - hh <= mid && u0 + hh <= sLo + tol + std::fabs(u - u0)) {
            bumpInto(sLo);
        }
    }
    // slopes: slide along the long side (worked out in gravity terms too)
    for (Shape const* s : *c.around) {
        if (s->kind != Kind::Slope) continue;
        if (!boxHits(*s, cx, f * u, hw, hh)) continue;
        SlopeInfo si = slopeOf(*s);
        if (!si.ok) continue;
        float xa = std::max(cx - hw, s->x0), xb = std::min(cx + hw, s->x1);
        if (xa > xb) continue;
        float au = f * si.a, bu = f * si.b;          // the long side as u = au * x + bu
        bool under = si.floorSlope == (f > 0.f);      // solid part on the gravity side (something to stand on)
        float uLo = f > 0.f ? s->y0 : -s->y1, uHi = f > 0.f ? s->y1 : -s->y0;
        float slack = tol + std::fabs(si.a) * (std::fabs(dxs) + 1.f);
        if (under) {
            float su = std::max(au * xa + bu, au * xb + bu);  // highest point under the box
            if (su + hh - u <= slack && vu <= 2.f) landOn(su);
            else if (u + hh - tol <= uLo && vu >= 0.f) bumpInto(uLo);  // its flat side, from the other side
        } else {
            float su = std::min(au * xa + bu, au * xb + bu);  // lowest point over the box
            if (u - (su - hh) <= slack && vu >= -2.f) bumpInto(su);
            else if (u - hh + tol >= uHi && vu <= 0.f) landOn(uHi);
        }
    }
    p.y = f * u;
    p.vy = f * vu;
    if (p.y < c.set->killBelow || p.y > c.set->killAbove) return Out::Dead;

    // 4. dead? (hazards with the full hitbox, blocks and slopes with the small inner one)
    float iw = hw * kInner, ih = hh * kInner;
    bool stop = false;
    bool stillTouching = false;
    for (Shape const* s : *c.around) {
        switch (s->kind) {
            case Kind::Hazard:
                if (boxHits(*s, cx, p.y, hw, hh)) return Out::Dead;
                break;
            case Kind::Solid:
            case Kind::Slope:
                if (boxHits(*s, cx, p.y, iw, ih)) return Out::Dead;
                break;
            case Kind::Stop:
                if (boxHits(*s, cx, p.y, hw, hh)) stop = true;
                break;
            default:
                break;
        }
    }

    // 5. portals, pads and orbs
    for (Shape const* s : *c.around) {
        if (s->kind == Kind::Hazard || s->kind == Kind::Solid || s->kind == Kind::Slope || s->kind == Kind::Stop ||
            s->kind == Kind::SpeedPortal)
            continue;
        if (!boxHits(*s, cx, p.y, hw, hh)) continue;
        bool fresh = p.touch != s->id;
        if (!fresh) stillTouching = true;
        up = p.flags & F_UPSIDE;
        f = up ? -1.f : 1.f;
        mini = p.flags & F_MINI;
        switch (s->kind) {
            case Kind::ModePortal:
                if (p.mode != s->sub && s->sub < ModeCount) {
                    if (s->sub == Ship) p.vy *= 0.5f;
                    p.mode = s->sub;
                    p.boost = 0;
                    // flying parts get a floor and ceiling around the portal
                    float hgt = (s->sub == Ball) ? 240.f : (s->sub == Spider) ? 270.f : flying(s->sub) ? 300.f : 0.f;
                    if (hgt > 0.f) {
                        float cy = (s->y0 + s->y1) * 0.5f;
                        float bottom = std::max(90.f, std::round((cy - hgt * 0.5f) / 30.f) * 30.f);
                        p.floor = static_cast<int16_t>(bottom);
                        p.ceil = static_cast<int16_t>(bottom + hgt);
                    } else {
                        p.floor = 90;
                        p.ceil = 30000;
                    }
                }
                break;
            case Kind::GravPortal: {
                bool want = s->sub == 1 ? true : s->sub == 0 ? false : (fresh ? !up : up);
                if (s->sub == 2) {
                    p.touch = s->id;
                    stillTouching = true;
                }
                if (want != up) {
                    flip(p);
                    p.vy *= 0.5f;
                }
                break;
            }
            case Kind::SizePortal:
                if (s->sub) p.flags |= F_MINI;
                else p.flags &= ~F_MINI;
                break;
            case Kind::Pad:
                if (!fresh) break;
                p.touch = s->id;
                stillTouching = true;
                if (s->sub == PadSpider) {
                    spiderJump(p, cx, c, hw, hh);
                } else if (s->sub == PadGravity) {
                    flip(p);
                    if (p.mode != Wave) p.vy = f * 8.f * (mini ? 0.8f : 1.f);
                } else if (p.mode != Wave && s->sub <= PadRed) {
                    float v = 16.f * kPad[s->sub] * (mini ? 0.8f : 1.f) * ((p.mode == Ball || p.mode == Spider) ? 0.6f : 1.f);
                    p.vy = f * v;
                    p.boost = 0;
                }
                p.flags &= ~F_GROUND;
                break;
            case Kind::Orb: {
                bool use = press || (hold && (p.mode == Cube || p.mode == Robot) && fresh);
                if (!fresh || !use) break;
                p.touch = s->id;
                stillTouching = true;
                float m = mini ? 0.8f : 1.f;
                int md = p.mode;
                switch (s->sub) {
                    case OrbYellow: if (md != Wave) p.vy = f * R.jump * kOrbYellow[md] * m; break;
                    case OrbPink: if (md != Wave) p.vy = f * R.jump * kOrbPink[md] * m; break;
                    case OrbRed: if (md != Wave) p.vy = f * R.jump * kOrbRed[md] * m; break;
                    case OrbGravity:
                        flip(p);
                        if (md != Wave) p.vy = f * R.jump * 0.4f * m;
                        break;
                    case OrbGreen:
                        flip(p);
                        if (md != Wave) p.vy = -f * R.jump * kOrbYellow[md] * m;
                        break;
                    case OrbBlack:
                        if (md != Wave) p.vy = f * -(md == Ship ? 14.f : md == Ufo ? 11.2f : md == Spider ? 16.5f : 15.f) * m;
                        break;
                    case OrbSpider: spiderJump(p, cx, c, hw, hh); break;
                    default: break;
                }
                p.boost = 0;
                p.flags &= ~F_GROUND;
                ground = false;
                break;
            }
            default:
                break;
        }
    }
    if (!stillTouching) p.touch = -1;

    if (ground) p.flags |= F_GROUND;
    else p.flags &= ~F_GROUND;
    return stop ? Out::Stop : Out::Alive;
}

// ---------------------------------------------------------------------------
//  Learning the real numbers
// ---------------------------------------------------------------------------
bool Learner::Ring::median(float& out) const {
    if (n < 8) return false;
    float t[24];
    std::memcpy(t, v, sizeof(float) * n);
    std::nth_element(t, t + n / 2, t + n);
    out = t[n / 2];
    return true;
}

void Learner::observe(Obs const& o, Params const& now) {
    (void)now;
    if (!o.sameMode) return;
    float dx = o.x1 - o.x0;
    if (!(dx > 0.05f && dx < 20.f)) return;
    float f = o.up ? -1.f : 1.f;
    int mini = o.mini ? 1 : 0;
    m_count++;
    if (o.mode == Wave) {
        if (!o.ground0 && !o.ground1) {
            float s = std::fabs(o.y1 - o.y0) / dx;
            if (s > 0.3f && s < 4.f) m_slope[mini].add(s);
        }
        return;
    }
    if (!o.ground1 && std::fabs(o.vy1) > 3.f) {  // fast enough that the tick's speed change barely matters
        float t = (o.y1 - o.y0) / o.vy1;
        if (t > 0.1f && t < 0.5f) m_tp.add(t);
    }
    float dv = o.vy1 - o.vy0;
    int k2 = Params::key2(o.mode, o.mini, o.up);
    if (o.ground0 && !o.ground1 && o.hold && o.vy1 * f > 2.f && (o.mode == Cube || o.mode == Robot)) {
        m_jump[k2].add(o.vy1 * f);
        return;
    }
    if (o.mode == Ufo && o.press && dv * f > 2.f && o.vy1 * f > 2.f) {
        m_jump[k2].add(o.vy1 * f);
        return;
    }
    if (o.ground0 || o.ground1 || o.press || o.up0 != o.up) return;
    if (o.mode == Robot && o.hold) return;  // the held boost isn't gravity
    if (std::fabs(dv) > 2.5f) return;       // a pad, orb or bump: not free flight
    if (std::fabs(dv) < 1e-6f) {
        if (o.mode == Ship || o.mode == Ufo || o.mode == Swing || std::fabs(o.vy1) > 5.f) {
            if (o.vy1 > 0.5f) m_capUp[k2].add(o.vy1);
            else if (o.vy1 < -0.5f) m_capDown[k2].add(o.vy1);
        }
        return;
    }
    bool falling = o.vy0 * f < 0.f;
    m_accel[Params::key(o.mode, o.mini, o.up, o.hold, falling) & 127].add(dv);
}

void Learner::observeSize(int mode, bool mini, float hw, float hh) {
    if (mode < 0 || mode >= ModeCount || !(hw > 1.f && hw < 60.f && hh > 1.f && hh < 60.f)) return;
    m_half[mode][mini ? 1 : 0][0] = hw;
    m_half[mode][mini ? 1 : 0][1] = hh;
}

bool Learner::apply(Params& p) {
    bool big = false;
    auto put = [&](float& dst, Ring const& r, float lo, float hi) {
        float m;
        if (!r.median(m) || !(m >= lo && m <= hi)) return;
        float old = dst;
        dst = m;
        if (old == 0.f || std::fabs(m - old) > 0.06f * std::max(std::fabs(old), 0.05f)) big = true;
    };
    for (int i = 0; i < 128; i++) put(p.accel[i], m_accel[i], -3.f, 3.f);
    for (int i = 0; i < 32; i++) {
        put(p.capUp[i], m_capUp[i], 0.5f, 40.f);
        put(p.capDown[i], m_capDown[i], -40.f, -0.5f);
        put(p.jumpV[i], m_jump[i], 1.f, 40.f);
    }
    put(p.tpLearned, m_tp, 0.1f, 0.5f);
    put(p.waveSlope[0], m_slope[0], 0.3f, 4.f);
    put(p.waveSlope[1], m_slope[1], 0.3f, 4.f);
    for (int m = 0; m < ModeCount; m++)
        for (int s = 0; s < 2; s++)
            for (int a = 0; a < 2; a++)
                if (m_half[m][s][a] > 0.f) {
                    if (std::fabs(p.half[m][s][a] - m_half[m][s][a]) > 0.5f) big = true;
                    p.half[m][s][a] = m_half[m][s][a];
                }
    m_applied = m_count;
    return big;
}

void Learner::clear() { *this = Learner{}; }

// ---------------------------------------------------------------------------
//  The search
// ---------------------------------------------------------------------------
namespace {
uint64_t mix(uint64_t h, uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    h *= 0xBF58476D1CE4E5B9ull;
    return h ^ (h >> 31);
}
}  // namespace

void Sim::clear() {
    auto xs = m_xs;
    auto truth = m_truth;
    float tol = m_truthTol;
    *this = Sim{};
    m_xs = xs;
    m_truth = truth;
    m_truthTol = tol;
}

void Sim::start(World* w, Params const& prm, Settings const& s, State const& first, int players, float x, float dx) {
    start(w, prm, s, std::vector<State>{first}, players, x, dx);
}

bool Sim::aliveAt(int tick, std::vector<State>& out) const {
    if (tick < m_base || tick >= m_base + static_cast<int>(m_layers.size())) return false;
    Layer const& L = m_layers[static_cast<size_t>(tick - m_base)];
    if (L.st.empty()) return false;
    for (size_t i = 0; i < L.st.size(); i++)
        if (i >= L.alive.size() || L.alive[i]) out.push_back(L.st[i]);
    return true;
}

void Sim::start(World* w, Params const& prm, Settings const& s, std::vector<State> const& firsts, int players, float x, float dx) {
    clear();
    m_world = w;
    m_prm = prm;
    m_set = s;
    m_players = players < 2 ? 1 : 2;
    m_dx = dx > 0.01f ? dx : 1.3f;
    m_base = 0;
    Layer L;
    L.x = x;
    m_layers.push_back(std::move(L));
    // merge the starting states like any other tick
    size_t tbl = 1;
    while (tbl < static_cast<size_t>(m_set.cap) * 4) tbl <<= 1;
    m_hk.assign(tbl, 0ull);
    m_hv.assign(tbl, -1);
    m_bucket.clear();
    for (auto const& f : firsts) {
        int32_t idx = -1;
        insert(m_layers.back(), f, idx);
        if (m_layers.back().st.size() >= static_cast<size_t>(m_set.cap)) break;
    }
    m_bandFirst = 0;
    prepareShapes(x - 40.f, x + 120.f);
}

uint64_t Sim::keyOf(State const& s) const {
    uint64_t h = 1469598103934665603ull;
    float qy = m_set.qy * m_coarse;
    bool needHeld = false;
    for (int i = 0; i < m_players; i++) {
        P const& p = s.p[i];
        int64_t yi = static_cast<int64_t>(std::floor(p.y / (p.mode == Wave ? qy * 2.f : qy)));  // wave: no speed to keep apart
        int64_t vi = 0;
        bool grounded = p.flags & F_GROUND;
        switch (p.mode) {
            case Wave: break;
            case Cube:
            case Robot: vi = grounded ? 0 : static_cast<int64_t>(std::floor(p.vy / (0.04f * m_coarse))); break;
            default: vi = static_cast<int64_t>(std::floor(p.vy / (0.1f * m_coarse))); break;
        }
        if (p.mode == Ball || p.mode == Ufo || p.mode == Swing || p.mode == Spider) needHeld = true;
        h = mix(h, static_cast<uint64_t>(yi));
        h = mix(h, static_cast<uint64_t>(vi));
        h = mix(h, static_cast<uint64_t>(p.mode) | (static_cast<uint64_t>(p.flags & 7) << 8) |
                       (static_cast<uint64_t>(p.mode == Robot ? p.boost / 4 : 0) << 16));
        h = mix(h, static_cast<uint64_t>(static_cast<uint32_t>(p.touch)));
        h = mix(h, (static_cast<uint64_t>(static_cast<uint16_t>(p.floor)) << 16) | static_cast<uint16_t>(p.ceil));
    }
    if (needHeld) h = mix(h, s.held);
    return h | 1ull;  // never 0 (0 = empty slot)
}

// How far "out" a state is (where it will be in a little while). Each merge
// bucket keeps its most-out and least-out states, so the edges of the band
// never get eaten away by merging.
float Sim::score(State const& s) const {
    float v = 0.f;
    for (int i = 0; i < m_players; i++) v += s.p[i].y + (s.p[i].mode == Wave ? 0.f : s.p[i].vy * 8.f);
    return v;
}

void Sim::insert(Layer& L, State const& s, int32_t& outIdx) {
    uint64_t k = keyOf(s);
    size_t mask = m_hk.size() - 1;
    size_t i = static_cast<size_t>(k) & mask;
    while (m_hk[i] && m_hk[i] != k) i = (i + 1) & mask;
    float sc = score(s);
    if (!m_hk[i]) {
        m_hk[i] = k;
        m_hv[i] = static_cast<int32_t>(m_bucket.size());
        int32_t idx = static_cast<int32_t>(L.st.size());
        L.st.push_back(s);
        m_bucket.push_back({idx, idx});
        outIdx = idx;
        return;
    }
    auto& b = m_bucket[static_cast<size_t>(m_hv[i])];
    float hi = score(L.st[static_cast<size_t>(b.second)]), lo = score(L.st[static_cast<size_t>(b.first)]);
    constexpr float eps = 1e-4f;
    if (b.first == b.second) {
        if (sc > hi + eps || sc < lo - eps) {
            int32_t idx = static_cast<int32_t>(L.st.size());
            L.st.push_back(s);
            if (sc > hi) b.second = idx;
            else b.first = idx;
            outIdx = idx;
        } else {
            outIdx = b.first;
        }
        return;
    }
    if (sc > hi) {
        L.st[static_cast<size_t>(b.second)] = s;
        outIdx = b.second;
    } else if (sc < lo) {
        L.st[static_cast<size_t>(b.first)] = s;
        outIdx = b.first;
    } else {
        outIdx = (sc - lo < hi - sc) ? b.first : b.second;
    }
}

void Sim::rehash(Layer& L) {
    std::fill(m_hk.begin(), m_hk.end(), 0ull);
    m_bucket.clear();
    std::vector<State> old;
    old.swap(L.st);
    std::vector<int32_t> remap(old.size());
    for (size_t i = 0; i < old.size(); i++) insert(L, old[i], remap[i]);
    // the previous tick points at these states: fix its pointers
    if (m_layers.size() >= 2) {
        Layer& prev = m_layers[m_layers.size() - 2];
        for (int in = 0; in < 2; in++)
            for (auto& kd : prev.kid[in])
                if (kd >= 0) kd = remap[static_cast<size_t>(kd)];
    }
}

void Sim::prepareShapes(float x0, float x1) {
    if (!m_world || x1 <= m_gathered) return;
    float from = std::max(x0, m_gathered);
    float to = std::min(std::max(x1, from + 90.f), m_world->coverage());
    if (to <= m_gathered) return;
    std::vector<Shape> got;
    m_world->gather(from, to, got);
    static thread_local std::unordered_set<int> seen;
    if (m_seen.empty()) seen.clear();
    std::vector<Shape> fresh;
    for (auto& s : got) {
        if (seen.count(s.id)) continue;
        seen.insert(s.id);
        m_seen.push_back(s.id);
        fresh.push_back(s);
    }
    std::sort(fresh.begin(), fresh.end(), [](Shape const& a, Shape const& b) { return a.x0 < b.x0; });
    // keep m_shapes sorted by x0 (new ones are almost always further right)
    for (auto& s : fresh) m_shapes.push_back(s);
    if (!fresh.empty()) {
        size_t firstNew = m_shapes.size() - fresh.size();
        if (firstNew > 0 && m_shapes[firstNew].x0 < m_shapes[firstNew - 1].x0) {
            std::stable_sort(m_shapes.begin() + static_cast<long>(m_next), m_shapes.end(),
                             [](Shape const& a, Shape const& b) { return a.x0 < b.x0; });
        }
    }
    m_gathered = to;
    m_active.clear();  // pointers may have moved
    for (size_t i = 0; i < m_next && i < m_shapes.size(); i++) m_active.push_back(&m_shapes[i]);
}

int Sim::extend(int n) {
    if (!m_world || m_ended || m_layers.empty()) return 0;
    int done = 0;
    float hwMax = 0.f;
    for (int m = 0; m < ModeCount; m++)
        for (int s = 0; s < 2; s++) hwMax = std::max(hwMax, m_prm.halfW(m, s));
    for (; done < n; done++) {
        Layer& cur = m_layers.back();
        int tNext = m_base + static_cast<int>(m_layers.size());  // the tick being made
        bool haveTruth = m_truth && tNext < static_cast<int>(m_truth->size());
        if (cur.st.empty() && !haveTruth) {
            m_ended = true;
            break;
        }
        float x0 = cur.x, x1 = cur.x + m_dx;
        if (m_xs && tNext < static_cast<int>(m_xs->size())) x1 = (*m_xs)[static_cast<size_t>(tNext)];
        prepareShapes(x1 - hwMax - 40.f, x1 + hwMax + 200.f);
        // shapes near x1 (and speed portals passed)
        while (m_next < m_shapes.size() && m_shapes[m_next].x0 <= x1 + hwMax + 2.f) m_active.push_back(&m_shapes[m_next++]);
        m_near.clear();
        size_t keep = 0;
        float newDx = m_dx;
        for (size_t i = 0; i < m_active.size(); i++) {
            Shape const* s = m_active[i];
            if (s->x1 < x1 - hwMax - 2.f) continue;  // left behind for good
            m_active[keep++] = s;
            if (s->kind == Kind::SpeedPortal) {
                if (s->x0 <= x1 && s->x1 >= x0 && s->sub < 5) newDx = m_prm.speeds[s->sub] * m_prm.speedScale;
                continue;
            }
            m_near.push_back(s);
        }
        m_active.resize(keep);

        // merging: go back to fine merging when the ticks are small again
        if (m_coarse > 1.f && cur.st.size() < static_cast<size_t>(m_set.cap / 4)) m_coarse = std::max(1.f, m_coarse * 0.5f);
        size_t tbl = 1;
        while (tbl < static_cast<size_t>(m_set.cap) * 4) tbl <<= 1;
        if (m_hk.size() != tbl) {
            m_hk.assign(tbl, 0ull);
            m_hv.assign(tbl, -1);
        } else {
            std::fill(m_hk.begin(), m_hk.end(), 0ull);
        }
        m_bucket.clear();

        Layer next;
        next.x = x1;
        m_layers.push_back(std::move(next));
        Layer& prev = m_layers[m_layers.size() - 2];
        Layer& nx = m_layers.back();
        prev.kid[0].assign(prev.st.size(), -1);
        prev.kid[1].assign(prev.st.size(), -1);
        Ctx ctx{x0, x1, &m_near, &m_prm, &m_set};
        for (size_t i = 0; i < prev.st.size(); i++) {
            for (int in = 0; in < 2; in++) {
                State s = prev.st[i];
                bool hold = in == 1;
                bool press = hold && !s.held;
                Out res = Out::Alive;
                for (int pl = 0; pl < m_players && res != Out::Dead; pl++) {
                    Out r = step(s.p[pl], hold, press, ctx);
                    if (r == Out::Dead) res = Out::Dead;
                    else if (r == Out::Stop) res = Out::Stop;
                }
                s.held = hold ? 1 : 0;
                if (res == Out::Dead) {
                    prev.kid[in][i] = -1;
                } else if (res == Out::Stop) {
                    prev.kid[in][i] = -2;
                } else {
                    int32_t idx = -1;
                    insert(nx, s, idx);
                    prev.kid[in][i] = idx;
                    if (nx.st.size() > static_cast<size_t>(m_set.cap)) {
                        // too many: merge more loosely, until it fits
                        while (nx.st.size() > static_cast<size_t>(m_set.cap) * 3 / 4 && m_coarse < 64.f) {
                            m_coarse *= 2.f;
                            rehash(nx);
                        }
                    }
                }
            }
        }
        m_dx = newDx;
        if (haveTruth) {
            State const& tr = (*m_truth)[static_cast<size_t>(tNext)];
            // the level's floor / ceiling here are known from the real run: they're the same for everyone
            for (auto& st : nx.st)
                for (int pl = 0; pl < m_players; pl++) {
                    st.p[pl].floor = tr.p[pl].floor;
                    st.p[pl].ceil = tr.p[pl].ceil;
                }
            // is the real state among the guesses? if not, add it
            bool found = false;
            for (auto const& st : nx.st) {
                bool all = true;
                for (int pl = 0; pl < m_players && all; pl++) {
                    P const& a = st.p[pl];
                    P const& b = tr.p[pl];
                    if (a.mode != b.mode || (a.flags & (F_UPSIDE | F_MINI)) != (b.flags & (F_UPSIDE | F_MINI)) ||
                        std::fabs(a.y - b.y) > m_truthTol)
                        all = false;
                }
                if (all) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                int32_t idx = -1;
                insert(nx, tr, idx);
                m_injected++;
            }
        }
        if (nx.st.empty()) {
            m_ended = true;
            done++;
            break;
        }
    }
    return done;
}

void Sim::finish() {
    if (m_layers.empty()) return;
    // 1. who survives (from the newest tick backwards). A tick whose answer didn't
    //    change means every older tick stays the same too: stop there.
    size_t n = m_layers.size();
    int last = m_base + static_cast<int>(n) - 1;
    if (static_cast<int>(m_band.size()) < last - m_bandFirst + 1) m_band.resize(static_cast<size_t>(last - m_bandFirst + 1));
    std::vector<uint8_t> before;
    std::vector<std::pair<float, float>> tmp;
    for (size_t li = n; li-- > 0;) {
        Layer& L = m_layers[li];
        int t = m_base + static_cast<int>(li);
        if (L.st.empty()) break;  // older ticks are final
        before.swap(L.alive);
        L.alive.assign(L.st.size(), 0);
        if (li + 1 == n) {
            std::fill(L.alive.begin(), L.alive.end(), static_cast<uint8_t>(m_ended ? 0 : 1));
        } else {
            Layer const& N = m_layers[li + 1];
            for (size_t i = 0; i < L.st.size(); i++) {
                bool a = false;
                for (int in = 0; in < 2 && !a; in++) {
                    if (i >= L.kid[in].size()) continue;
                    int32_t k = L.kid[in][i];
                    if (k == -2) a = true;
                    else if (k >= 0 && static_cast<size_t>(k) < N.alive.size() && N.alive[static_cast<size_t>(k)]) a = true;
                }
                L.alive[i] = a ? 1 : 0;
            }
        }
        bool same = before == L.alive;
        if (same && t < m_doneUpTo) break;
        // 2. the band at this tick
        if (t < m_bandFirst) continue;
        BandTick& B = m_band[static_cast<size_t>(t - m_bandFirst)];
        B.x = L.x;
        float hwB = 0.f;
        for (int pl = 0; pl < m_players; pl++) {
            tmp.clear();
            for (size_t i = 0; i < L.st.size(); i++) {
                if (!L.alive[i]) continue;
                P const& p = L.st[i].p[pl];
                bool mini = p.flags & F_MINI;
                float hh = m_prm.halfH(p.mode, mini);
                hwB = std::max(hwB, m_prm.halfW(p.mode, mini));
                tmp.push_back({p.y - hh, p.y + hh});
            }
            std::sort(tmp.begin(), tmp.end());
            auto& out = B.s[pl];
            out.clear();
            for (auto const& sp : tmp) {
                if (!out.empty() && sp.first <= out.back().hi + 1.5f) out.back().hi = std::max(out.back().hi, sp.second);
                else out.push_back({sp.first, sp.second});
            }
        }
        if (hwB > 0.f) B.hw = hwB;
    }
    m_doneUpTo = last;
    // 3. ticks far enough behind are final: let go of their states
    while (m_layers.size() > static_cast<size_t>(m_set.keepTicks) + 1) {
        m_layers.pop_front();
        m_base++;
    }
}

BandTick const* Sim::band(int tick) const {
    if (tick < m_bandFirst || tick >= m_bandFirst + static_cast<int>(m_band.size())) return nullptr;
    return &m_band[static_cast<size_t>(tick - m_bandFirst)];
}

float Sim::xAt(int tick) const {
    if (auto b = band(tick)) return b->x;
    if (tick >= m_base && tick < m_base + static_cast<int>(m_layers.size())) return m_layers[static_cast<size_t>(tick - m_base)].x;
    return 0.f;
}

size_t Sim::states(int tick) const {
    if (tick >= m_base && tick < m_base + static_cast<int>(m_layers.size())) return m_layers[static_cast<size_t>(tick - m_base)].st.size();
    return 0;
}

bool Sim::contains(int tick, int player, float y, float tol) const {
    if (tick >= m_base && tick < m_base + static_cast<int>(m_layers.size())) {
        Layer const& L = m_layers[static_cast<size_t>(tick - m_base)];
        if (!L.st.empty()) {
            float t = tol + m_set.qy * m_coarse;
            for (auto const& s : L.st)
                if (std::fabs(s.p[player].y - y) <= t) return true;
            return false;
        }
    }
    if (auto b = band(tick)) {
        for (auto const& sp : b->s[player])
            if (y >= sp.lo - tol && y <= sp.hi + tol) return true;
        return false;
    }
    return false;
}

}  // namespace fgcore
