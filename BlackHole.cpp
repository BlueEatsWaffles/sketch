#include "BlackHole.hpp"

#include <cmath>
#include <cstdint>

namespace ui {

namespace {

constexpr float kTau = 6.28318531f;
constexpr float kPi = 3.14159265f;

float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float lerpf(float x, float y, float t) { return x + (y - x) * t; }
float smooth(float e0, float e1, float x) {
    float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.f - 2.f * t);
}
float fract(float x) { return x - std::floor(x); }

uint32_t mixBits(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
float rand01(uint32_t& s) {
    s = mixBits(s + 0x9E3779B9u);
    return static_cast<float>(s >> 8) / 16777216.f;
}

struct C4 {
    float r, g, b, a;
};
C4 c4(Col const& c, float a = 1.f) { return C4{c.r, c.g, c.b, a}; }
C4 mixC(C4 x, C4 y, float t) {
    return C4{lerpf(x.r, y.r, t), lerpf(x.g, y.g, t), lerpf(x.b, y.b, t), lerpf(x.a, y.a, t)};
}
C4 withA(C4 c, float a) { return C4{c.r, c.g, c.b, a}; }
C4 const kWhite{1.f, 1.f, 1.f, 1.f};
ImU32 pack(C4 c) {
    auto q = [](float v) { return static_cast<unsigned>(clamp01(v) * 255.f + 0.5f); };
    return IM_COL32(q(c.r), q(c.g), q(c.b), q(c.a));
}

// ---- little mesh helpers (smooth color gradients, no hard edges) --------------

// A ring (or part of one) split into rows and columns. colorAt(rr, angle) gives each
// corner its color; rr goes 0 (inside edge) .. 1 (outside edge). sy squashes it into an oval.
template <class F>
void ringMesh(ImDrawList* dl, ImVec2 uv, ImVec2 c, float r0, float r1, int nr, float t0, float t1, int nt, float sy,
              F&& colorAt, float cr = 1.f, float sr = 0.f) {
    int vc = (nr + 1) * (nt + 1);
    dl->PrimReserve(nr * nt * 6, vc);
    unsigned base = dl->_VtxCurrentIdx;
    for (int i = 0; i <= nr; i++) {
        float rr = static_cast<float>(i) / static_cast<float>(nr);
        float r = lerpf(r0, r1, rr);
        for (int j = 0; j <= nt; j++) {
            float th = lerpf(t0, t1, static_cast<float>(j) / static_cast<float>(nt));
            float dx = r * std::cos(th), dy = r * std::sin(th) * sy;  // (cr, sr) turns the whole ring
            dl->PrimWriteVtx(ImVec2(c.x + dx * cr - dy * sr, c.y + dx * sr + dy * cr), uv, pack(colorAt(rr, th)));
        }
    }
    for (int i = 0; i < nr; i++)
        for (int j = 0; j < nt; j++) {
            unsigned p = base + static_cast<unsigned>(i * (nt + 1) + j);
            unsigned q = p + static_cast<unsigned>(nt + 1);
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(p));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(p + 1));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(q + 1));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(p));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(q + 1));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(q));
        }
}

// Soft round glow: bright middle, fades to nothing at the edge.
void softDot(ImDrawList* dl, ImVec2 uv, ImVec2 c, float rad, float sy, C4 col, int segs = 10) {
    if (col.a <= 0.003f || rad <= 0.05f) return;
    dl->PrimReserve(segs * 3, segs + 1);
    unsigned base = dl->_VtxCurrentIdx;
    dl->PrimWriteVtx(c, uv, pack(col));
    ImU32 edge = pack(withA(col, 0.f));
    for (int i = 0; i < segs; i++) {
        float th = kTau * static_cast<float>(i) / static_cast<float>(segs);
        dl->PrimWriteVtx(ImVec2(c.x + rad * std::cos(th), c.y + rad * std::sin(th) * sy), uv, edge);
    }
    for (int i = 0; i < segs; i++) {
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(base));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + static_cast<unsigned>(i)));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + static_cast<unsigned>((i + 1) % segs)));
    }
}

// A soft line through points: 3 strips side by side (faded edge, bright middle, faded edge).
void softStrip(ImDrawList* dl, ImVec2 uv, ImVec2 const* p, float const* wid, C4 const* col, int n) {
    if (n < 2) return;
    dl->PrimReserve((n - 1) * 2 * 6, n * 3);
    unsigned base = dl->_VtxCurrentIdx;
    for (int i = 0; i < n; i++) {
        ImVec2 d = p[i < n - 1 ? i + 1 : i];
        ImVec2 o = p[i < n - 1 ? i : i - 1];
        float dx = d.x - o.x, dy = d.y - o.y;
        float l = std::sqrt(dx * dx + dy * dy);
        float nx = l > 1e-4f ? -dy / l : 0.f, ny = l > 1e-4f ? dx / l : 1.f;
        ImU32 mid = pack(col[i]), side = pack(withA(col[i], 0.f));
        dl->PrimWriteVtx(ImVec2(p[i].x + nx * wid[i], p[i].y + ny * wid[i]), uv, side);
        dl->PrimWriteVtx(p[i], uv, mid);
        dl->PrimWriteVtx(ImVec2(p[i].x - nx * wid[i], p[i].y - ny * wid[i]), uv, side);
    }
    for (int i = 0; i < n - 1; i++)
        for (int s = 0; s < 2; s++) {
            unsigned a0 = base + static_cast<unsigned>(i * 3 + s), b0 = a0 + 3;
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(a0));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(a0 + 1));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(b0 + 1));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(a0));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(b0 + 1));
            dl->PrimWriteIdx(static_cast<ImDrawIdx>(b0));
        }
}

// A straight soft line from a to b (bright in the middle of its length too).
void softLine(ImDrawList* dl, ImVec2 uv, ImVec2 a, ImVec2 b, float wid, C4 col, bool fadeEnds = true) {
    ImVec2 p[5];
    float w[5];
    C4 c[5];
    for (int i = 0; i < 5; i++) {
        float f = static_cast<float>(i) / 4.f;
        p[i] = ImVec2(lerpf(a.x, b.x, f), lerpf(a.y, b.y, f));
        float bell = fadeEnds ? std::sin(f * kPi) : 1.f;
        w[i] = wid * (0.4f + 0.6f * bell);
        c[i] = withA(col, col.a * bell);
    }
    softStrip(dl, uv, p, w, c, 5);
}

// Everything the black hole needs to know about where it is and what it looks like.
struct Scene {
    ImVec2 C;
    float R, q, rin, rout;
    float cr = 1.f, sr = 0.f;  // how much the disk is turned on screen
    float time, A, flash;
    C4 disk, hot, deep, red, star, jet;
    C4 white, yellow, orange, ember, soot;  // fire colors, hottest to coolest
};

Scene makeColors(ThemeColors const& t) {
    Scene sc{};
    sc.disk = c4(t.pattern);
    sc.hot = mixC(c4(t.accent), C4{1.f, 0.97f, 0.9f, 1.f}, 0.45f);
    sc.deep = mixC(c4(t.outline), sc.disk, 0.5f);
    sc.red = mixC(sc.disk, C4{0.85f, 0.1f, 0.22f, 1.f}, 0.55f);
    sc.star = c4(t.text);
    sc.jet = mixC(sc.star, C4{0.55f, 0.75f, 1.f, 1.f}, 0.55f);
    sc.white = C4{1.f, 0.98f, 0.92f, 1.f};
    sc.yellow = mixC(c4(t.accent), C4{1.f, 0.88f, 0.45f, 1.f}, 0.6f);
    sc.orange = sc.disk;
    sc.ember = mixC(sc.disk, C4{0.62f, 0.1f, 0.03f, 1.f}, 0.65f);
    sc.soot = mixC(sc.ember, C4{0.12f, 0.03f, 0.03f, 1.f}, 0.7f);
    return sc;
}

// A point on the disk (radius r, angle th) to the screen.
ImVec2 onDisk(Scene const& s, float r, float th) {
    float dx = r * std::cos(th), dy = r * std::sin(th) * s.q;
    return ImVec2(s.C.x + dx * s.cr - dy * s.sr, s.C.y + dx * s.sr + dy * s.cr);
}

// heat 0 (cool, sooty red) .. 1+ (white hot)
C4 fire(Scene const& s, float heat) {
    heat = clampf(heat, 0.f, 1.2f);
    if (heat < 0.22f) return mixC(s.soot, s.ember, heat / 0.22f);
    if (heat < 0.48f) return mixC(s.ember, s.orange, (heat - 0.22f) / 0.26f);
    if (heat < 0.74f) return mixC(s.orange, s.yellow, (heat - 0.48f) / 0.26f);
    return mixC(s.yellow, s.white, clamp01((heat - 0.74f) / 0.3f));
}

// Swirly brightness of the disk at (rr = 0 inside .. 1 outside, angle), plus dark dust
// lanes. Three bands spin at their own speed (inside fastest, like real orbits) and the
// stripes curl into spiral arms.
float swirl(Scene const& s, float rr, float th, float* lane = nullptr) {
    float sum = 0.f, env = 0.f, ln = 0.f;
    float const centers[3] = {0.08f, 0.35f, 0.72f};
    for (int bnd = 0; bnd < 3; bnd++) {
        float d = (rr - centers[bnd]) / 0.24f;
        float e = std::exp(-d * d);
        float rb = lerpf(s.rin, s.rout, centers[bnd]);
        float om = 1.4f * std::pow(s.rin / rb, 1.5f);
        float ang = th - s.time * om;
        float fb = static_cast<float>(bnd);
        float tw = 7.f * std::log(1.f + 3.f * rr);  // curls the stripes into spiral arms
        float p = 0.5f + 0.5f * (0.55f * std::sin(2.f * ang + tw + fb * 1.7f) + 0.45f * std::sin(5.f * ang + 1.2f * tw + 2.3f + fb));
        float l = 0.5f + 0.5f * std::sin(3.f * ang + 1.1f * tw + 1.7f + fb * 2.9f);
        sum += e * p;
        ln += e * l;
        env += e;
    }
    if (env < 1e-4f) env = 1e-4f;
    if (lane) *lane = smooth(0.55f, 0.9f, ln / env);
    return sum / env;
}

C4 diskColor(Scene const& s, float rr, float th) {
    float lane = 0.f;
    float st = swirl(s, rr, th, &lane);
    float dop = 1.f - 0.45f * std::cos(th);  // the left side (coming towards us) is brighter
    float rim = std::exp(-((rr - 0.015f) / 0.04f) * ((rr - 0.015f) / 0.04f));  // the white-hot inside edge
    float heat = std::exp(-rr * 3.1f) * 1.3f * (0.6f + 0.55f * st) * dop * (1.f - 0.3f * lane) + 0.7f * rim;
    heat *= 1.f + 0.3f * s.flash;
    float body = smooth(0.f, 0.025f, rr) * (1.f - smooth(0.55f, 1.f, rr));
    float al = body * (0.62f + 0.38f * clamp01(heat * 1.4f)) * (0.85f + 0.15f * st);
    return withA(fire(s, heat), clamp01(al) * s.A);
}

// Long swirly brush strokes in the disk: bright ones (hot gas) and dark ones (dust),
// each going round at its own speed and curling outwards into a spiral.
void streaks(ImDrawList* dl, ImVec2 uv, Scene const& s, int count) {
    uint32_t sd = 0x57EAu;
    constexpr int n = 12;
    for (int i = 0; i < count; i++) {
        float u = rand01(sd), lenR = rand01(sd), ph = rand01(sd) * kTau, wr = rand01(sd), kind = rand01(sd), hv = rand01(sd);
        float rr = 0.02f + 0.9f * std::pow(u, 1.25f);
        float r = lerpf(s.rin, s.rout, rr);
        float om = 1.4f * std::pow(s.rin / r, 1.5f);
        float len = 0.6f + 1.7f * lenR;
        float th0 = ph + s.time * om;
        bool dark = kind < 0.38f;
        float heat = std::exp(-rr * 2.5f) * 1.3f * (0.75f + 0.5f * hv) + 0.12f;
        float width = s.R * (0.04f + 0.2f * wr) * (0.5f + 1.2f * rr) * (dark ? 1.4f : 1.f);
        ImVec2 pts[n];
        float wid[n];
        C4 cols[n];
        for (int j = 0; j < n; j++) {
            float f = static_cast<float>(j) / static_cast<float>(n - 1);
            float th = th0 - len * f;
            float rj = r * (1.f + 0.18f * f);  // the tail curls outwards (spiral)
            pts[j] = onDisk(s, rj, th);
            // hidden where it goes behind the black circle
            float dx = pts[j].x - s.C.x, dy = pts[j].y - s.C.y;
            float vis = std::sin(th) < 0.f ? smooth(s.R * 0.97f, s.R * 1.2f, std::sqrt(dx * dx + dy * dy)) : 1.f;
            float bell = std::sin(f * 3.14159f) * vis;
            float dop = 1.f - 0.45f * std::cos(th);
            wid[j] = width * (0.4f + 0.6f * bell);
            if (dark)
                cols[j] = withA(s.soot, 0.42f * bell * s.A);
            else
                cols[j] = withA(fire(s, heat * dop + 0.15f), clamp01(0.5f * bell * (0.5f + 0.5f * clamp01(heat)) * dop) * s.A);
        }
        softStrip(dl, uv, pts, wid, cols, n);
    }
}

// Glowing bits of debris orbiting in the disk (little tails show they're racing round).
void sparks(ImDrawList* dl, ImVec2 uv, Scene const& s, bool front, int count, float k) {
    uint32_t sd = 0x5BA4Cu;
    for (int i = 0; i < count; i++) {
        float u = rand01(sd), ph = rand01(sd) * kTau, sz = rand01(sd), tw0 = rand01(sd);
        float rr = u * u * 0.85f;  // more of them near the inside
        float r = lerpf(s.rin * 1.04f, s.rout, rr);
        float om = 1.4f * std::pow(s.rin / r, 1.5f) * 1.15f;
        float th0 = ph + s.time * om;
        float heat = std::exp(-rr * 2.5f) * 1.3f + 0.15f;
        C4 col = fire(s, heat + 0.25f);
        float tw = 0.6f + 0.4f * std::sin(s.time * (2.f + 3.f * tw0) + ph * 5.f);
        float size = (0.5f + 1.2f * sz * sz) * k;
        for (int j = 2; j >= 0; j--) {
            float th = th0 - static_cast<float>(j) * 0.05f * (1.f + 2.f * (1.f - rr));
            if ((std::sin(th) >= 0.f) != front) continue;
            float f = 1.f - static_cast<float>(j) / 3.f;
            ImVec2 p = onDisk(s, r, th);
            float vis = front ? 1.f : 1.f - (1.f - smooth(s.R * 0.97f, s.R * 1.2f, std::hypot(p.x - s.C.x, p.y - s.C.y)));
            float al = tw * f * f * vis * s.A * (0.5f + 0.5f * clamp01(heat));
            softDot(dl, uv, p, size * 2.6f, 1.f, withA(col, al * 0.55f), 8);
            if (j == 0) softDot(dl, uv, p, size, 1.f, withA(mixC(col, kWhite, 0.6f), al), 6);
        }
    }
}

// 0 when something "behind" the hole is inside the black circle on screen, else 1
float visibleAt(Scene const& s, ImVec2 p, bool behind) {
    if (!behind) return 1.f;
    float dx = p.x - s.C.x, dy = p.y - s.C.y;
    return smooth(s.R * 0.97f, s.R * 1.25f, std::sqrt(dx * dx + dy * dy));
}

// A rectangle with a different color in each corner.
void quad4(ImDrawList* dl, ImVec2 uv, ImVec2 a, ImVec2 b, C4 tl, C4 tr, C4 br, C4 bl) {
    dl->PrimReserve(6, 4);
    unsigned base = dl->_VtxCurrentIdx;
    dl->PrimWriteVtx(a, uv, pack(tl));
    dl->PrimWriteVtx(ImVec2(b.x, a.y), uv, pack(tr));
    dl->PrimWriteVtx(b, uv, pack(br));
    dl->PrimWriteVtx(ImVec2(a.x, b.y), uv, pack(bl));
    unsigned idx[6] = {0, 1, 2, 0, 2, 3};
    for (unsigned i : idx) dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i));
}

}  // namespace

void blackHole(ImDrawList* dl, ImVec2 a, ImVec2 b, ThemeColors const& t, float k, float time, float alpha, ImVec2 look) {
    float w = b.x - a.x, h = b.y - a.y;
    if (w < 8.f || h < 8.f || alpha <= 0.003f) return;
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    float lx = clampf(look.x, -1.f, 1.f), ly = clampf(look.y, -1.f, 1.f);

    Scene s = makeColors(t);
    s.A = clamp01(alpha);
    s.time = time;
    // where the hole sits: lower right of the page (so the settings stay easy to read),
    // or in the middle of the tiny theme cards. It drifts a little with the mouse.
    bool tiny = (w < 150.f || h < 110.f);
    float m = w < h ? w : h;
    s.C = tiny ? ImVec2(a.x + w * 0.52f, a.y + h * 0.52f) : ImVec2(a.x + w * 0.68f, a.y + h * 0.6f);
    s.C.x += lx * w * 0.012f;
    s.C.y += ly * h * 0.012f;
    s.R = tiny ? m * 0.11f : m * 0.085f;
    if (!tiny && s.R > 60.f * k) s.R = 60.f * k;
    float R = s.R;
    s.q = clampf(0.5f + 0.1f * ly, 0.3f, 0.65f);  // we look at the disk from above; the mouse tilts it
    float turn = -0.33f + 0.08f * lx;                // and it leans like in the picture
    s.cr = std::cos(turn);
    s.sr = std::sin(turn);
    s.rin = 1.25f * R;
    s.rout = 7.5f * R;
    ImVec2 C = s.C;
    float A = s.A;

    // a comet gets eaten every 9 seconds -> flash, shockwave and a lens flare
    float const cyc = 9.f;
    float cc = fract(time / cyc);
    float const eatAt = 0.8f;
    // fades in over a quarter second, then dies down slowly (no sudden pop)
    float since = (cc - eatAt) * cyc;
    s.flash = cc < eatAt ? 0.f : (since < 0.25f ? smooth(0.f, 0.25f, since) : std::exp(-(since - 0.25f) * 1.8f) * (1.f - smooth(1.3f, 1.75f, since)));
    float flash = s.flash;
    float Re = 2.1f * R;  // Einstein ring: light from behind bends around this circle

    // ---- 1) blue space haze far away, bent into arcs around the hole ----------------------
    {
        uint32_t sd = 0xC10D5u;
        int n = tiny ? 3 : 7;
        C4 nebA = mixC(c4(t.outline), C4{0.2f, 0.35f, 1.f, 1.f}, 0.6f);
        C4 nebB = mixC(c4(t.outline), C4{0.55f, 0.2f, 0.75f, 1.f}, 0.4f);
        for (int i = 0; i < n; i++) {
            float u = rand01(sd), v = rand01(sd), sz = rand01(sd), tint = rand01(sd);
            float size = (0.18f + 0.22f * sz) * m;
            float x = a.x - 0.2f * w + fract(u + time * 0.003f) * 1.4f * w - lx * 6.f * k;
            float y = a.y + v * h * 0.8f + std::sin(time * 0.1f + static_cast<float>(i)) * 0.02f * h - ly * 4.f * k;
            float dx = x - C.x, dy = y - C.y;
            float beta = std::sqrt(dx * dx + dy * dy) + 0.5f;
            float r1 = 0.5f * (beta + std::sqrt(beta * beta + 4.f * Re * Re));
            float stretch = r1 / beta;
            float ang0 = std::atan2(dy, dx);
            float span = clampf(size * stretch / r1, 0.f, 2.4f);
            float al = 0.08f * A * (0.7f + 0.3f * std::sin(time * 0.3f + static_cast<float>(i) * 2.f));
            for (int j = 0; j < 5; j++) {
                float f = (static_cast<float>(j) / 4.f - 0.5f) * span;
                ImVec2 p(C.x + r1 * std::cos(ang0 + f), C.y + r1 * std::sin(ang0 + f));
                softDot(dl, uv, p, size * 0.6f / std::sqrt(stretch > 1.f ? stretch : 1.f) + size * 0.15f, 1.f,
                        withA(mixC(nebA, nebB, tint), al), 16);
            }
        }
    }

    // ---- 2) background stars, bent around the hole (gravitational lensing) -------------
    {
        uint32_t sd = 0xB1AC4u;
        int n = static_cast<int>(w * h / (2400.f * k * k));
        n = n < 10 ? 10 : (n > 100 ? 100 : n);
        for (int i = 0; i < n; i++) {
            float u = rand01(sd), v = rand01(sd), depth = rand01(sd), sz = rand01(sd), tint = rand01(sd);
            float size = (0.55f + 1.5f * sz * sz) * k * (tiny ? 0.8f : 1.f);
            float span = w + 40.f * k;
            float x = a.x - 20.f * k + fract(u + time * (0.003f + 0.009f * depth)) * span - lx * (4.f + 12.f * depth) * k;
            float y = a.y + v * h - ly * (3.f + 9.f * depth) * k;
            float dx = x - C.x, dy = y - C.y;
            float beta = std::sqrt(dx * dx + dy * dy);
            if (beta < 0.5f) continue;
            float ux = dx / beta, uy = dy / beta;
            float root = std::sqrt(beta * beta + 4.f * Re * Re);
            float uu = beta / Re;
            float muBase = (uu * uu + 2.f) / (2.f * uu * std::sqrt(uu * uu + 4.f));
            float tw = 0.65f + 0.35f * std::sin(time * (1.1f + 2.f * depth) + static_cast<float>(i) * 1.7f);
            C4 col = mixC(s.star, tint < 0.4f ? C4{0.7f, 0.82f, 1.f, 1.f} : (tint > 0.85f ? s.yellow : s.star), 0.35f);
            for (int img = 0; img < 2; img++) {
                float r = img == 0 ? 0.5f * (beta + root) : 0.5f * (beta - root);  // 2nd image: other side
                float mu = img == 0 ? muBase + 0.5f : muBase - 0.5f;
                float rr = std::fabs(r);
                if (img == 1 && (rr < R * 1.05f || mu < 0.04f)) continue;  // hidden in the shadow / too faint
                float bright = clamp01((img == 0 ? 0.55f : 0.9f) * (mu > 3.f ? 3.f : mu)) * tw * A;
                ImVec2 P(C.x + ux * r, C.y + uy * r);
                float stretch = rr / beta;  // light gets smeared around the ring
                if (stretch < 1.25f) {
                    softDot(dl, uv, P, size * 2.4f, 1.f, withA(col, bright * 0.9f), 8);
                    softDot(dl, uv, P, size * 0.9f, 1.f, withA(mixC(col, kWhite, 0.5f), bright), 6);
                    if (sz > 0.86f && img == 0) {  // the big ones sparkle
                        float L = size * (6.f + 4.f * tw);
                        C4 sp = withA(mixC(col, kWhite, 0.6f), bright * 0.55f);
                        softLine(dl, uv, ImVec2(P.x - L, P.y), ImVec2(P.x + L, P.y), size * 0.45f, sp);
                        softLine(dl, uv, ImVec2(P.x, P.y - L * 0.8f), ImVec2(P.x, P.y + L * 0.8f), size * 0.45f, sp);
                    }
                } else {
                    float len = size * 2.2f * (stretch > 7.f ? 7.f : stretch);
                    if (len > 1.3f * R) len = 1.3f * R;
                    float ang0 = std::atan2(uy * (r < 0 ? -1.f : 1.f), ux * (r < 0 ? -1.f : 1.f));
                    float half = len / rr * 0.5f;
                    ImVec2 pts[7];
                    float wid[7];
                    C4 cols[7];
                    for (int j = 0; j < 7; j++) {
                        float f = static_cast<float>(j) / 6.f;
                        float an = ang0 - half + 2.f * half * f;
                        pts[j] = ImVec2(C.x + rr * std::cos(an), C.y + rr * std::sin(an));
                        float bell = std::sin(f * kPi);
                        wid[j] = size * (0.6f + 0.9f * bell);
                        cols[j] = withA(mixC(col, kWhite, 0.3f), bright * bell);
                    }
                    softStrip(dl, uv, pts, wid, cols, 7);
                }
            }
        }
    }

    // ---- 3) glow of the fire, and gravity ripples rolling out -----------------------------
    {
        ImVec2 g = onDisk(s, 1.6f * R, kPi);  // brightest on the left
        softDot(dl, uv, C, 9.f * R, s.q + 0.15f, withA(s.ember, 0.22f * A), 28);
        softDot(dl, uv, ImVec2((C.x + g.x) * 0.5f, (C.y + g.y) * 0.5f), 5.f * R, 0.75f, withA(s.orange, (0.22f + 0.25f * flash) * A), 28);
        for (int j = 0; j < 2; j++) {
            float age = fract(time / 5.f + static_cast<float>(j) * 0.5f);
            float rw = R * (2.f + age * 9.f);
            float al = (1.f - age) * (1.f - age) * smooth(0.f, 0.08f, age) * 0.07f * A;
            if (al < 0.004f) continue;
            ringMesh(
                dl, uv, C, rw * 0.95f, rw * 1.05f, 2, 0.f, kTau, tiny ? 32 : 72, s.q + 0.2f,
                [&](float rr, float) -> C4 { return withA(s.yellow, (1.f - std::fabs(rr - 0.5f) * 2.f) * al); }, s.cr, s.sr);
        }
    }

    // ---- 4) back half of the fiery disk (behind the hole) ---------------------------------
    int nt = tiny ? 40 : 112;
    int nr = tiny ? 6 : 12;
    auto dcol = [&](float rr, float th) { return diskColor(s, rr, th); };
    ringMesh(dl, uv, C, s.rin, s.rout, nr, kTau * 0.5f, kTau, nt, s.q, dcol, s.cr, s.sr);
    sparks(dl, uv, s, false, tiny ? 14 : 60, k);

    // ---- 5) light from the far side, bent over the top of the hole ------------------------
    ringMesh(dl, uv, C, R * 1.02f, R * 1.7f, tiny ? 4 : 8, 0.f, kTau, tiny ? 48 : 120, 1.f, [&](float rr, float ph) -> C4 {
        // "up" for the tilted disk
        float up = -(std::sin(ph) * s.cr - std::cos(ph) * s.sr);
        float vis = up > 0.f ? std::pow(up, 0.6f) : 0.f;
        float prof = smooth(0.f, 0.06f, rr) * std::pow(1.f - rr, 2.f);
        float st = swirl(s, 0.05f + 0.3f * rr, ph);
        float heat = (1.15f - rr * 0.8f) * (0.6f + 0.6f * st) * (1.f - 0.35f * std::cos(ph));
        return withA(fire(s, heat), clamp01(vis * prof * 1.6f) * A);
    });

    // ---- 6) the shadow (nothing gets out of here) ----------------------------------------
    softDot(dl, uv, C, R * 1.3f, 1.f, C4{0.f, 0.f, 0.f, 0.3f * A}, 40);
    dl->AddCircleFilled(C, R * 1.01f, pack(C4{0.f, 0.f, 0.f, clamp01(0.4f + A)}), 64);

    // ---- 7) the white-hot rim (brightest on the upper left, like in the picture) ---------
    {
        float pulse = 0.9f + 0.1f * std::sin(time * 2.3f);
        float boost = 1.f + 1.1f * flash;
        float lit = std::atan2(-0.55f, -1.f);
        ringMesh(dl, uv, C, R * 0.98f, R * 1.55f, 6, 0.f, kTau, tiny ? 40 : 112, 1.f, [&](float rr, float ph) -> C4 {
            float side = 0.5f + 0.5f * std::cos(ph - lit);
            float prof = rr < 0.08f ? smooth(0.f, 0.08f, rr) : std::pow(1.f - smooth(0.08f, 1.f, rr), 1.6f);
            float flick = 0.88f + 0.12f * std::sin(ph * 7.f - time * 4.f);
            float heat = 0.75f + 0.5f * side;
            return withA(fire(s, heat), clamp01(prof * (0.6f + 0.6f * side) * pulse * boost * flick) * A);
        });
        // shockwave when the comet is eaten
        if (flash > 0.01f) {
            float age = (cc - eatAt) * cyc;
            float rw = R * (1.2f + age * 3.f);
            ringMesh(dl, uv, C, rw * 0.9f, rw * 1.1f, 2, 0.f, kTau, tiny ? 32 : 72, 0.8f, [&](float rr, float) -> C4 {
                float prof = 1.f - std::fabs(rr - 0.5f) * 2.f;
                return withA(s.white, clamp01(prof * flash * 0.5f) * A);
            });
        }
    }

    // ---- 8) front half of the disk (crosses just in front of the hole) ------------------
    ringMesh(dl, uv, C, s.rin, s.rout, nr, 0.f, kTau * 0.5f, nt, s.q, dcol, s.cr, s.sr);
    streaks(dl, uv, s, tiny ? 18 : 70);
    sparks(dl, uv, s, true, tiny ? 14 : 60, k);
    // the white-hot glow where the disk comes towards us
    {
        ImVec2 g = onDisk(s, 1.9f * R, kPi * 0.93f);
        softDot(dl, uv, g, 2.4f * R, 0.75f, withA(mixC(s.yellow, s.white, 0.5f), (0.3f + 0.3f * flash) * A), 24);
    }

    // ---- 9) stars falling in: they spiral, flatten into the disk and stretch ------------
    auto fall = [&](float u, float r0, float th0, float size, C4 col, float tailMul) {
        if (u <= 0.f || u >= 1.f) return;
        float rEnd = s.rin * 1.05f;
        auto pos = [&](float uu, float* thOut) {
            uu = clamp01(uu);
            float r = rEnd + (r0 - rEnd) * std::pow(1.f - uu, 1.7f);
            float th = th0 + (std::sqrt(r0 / r) - 1.f) * 1.9f;
            *thOut = th;
            // far away it moves freely, close in it lies flat in the disk
            float flat = smooth(rEnd, r0 * 0.85f, r);
            ImVec2 pd = onDisk(s, r, th);
            ImVec2 pf(C.x + r * std::cos(th), C.y + r * std::sin(th));
            return ImVec2(lerpf(pd.x, pf.x, flat), lerpf(pd.y, pf.y, flat));
        };
        float fade = smooth(0.f, 0.08f, u) * (1.f - smooth(0.9f, 1.f, u));
        float tail = (0.035f + 0.13f * u * u * u) * tailMul;  // longer tail near the hole (spaghetti!)
        constexpr int n = 9;
        ImVec2 pts[n];
        float wid[n];
        C4 cols[n];
        float thH = 0.f;
        for (int j = 0; j < n; j++) {
            float f = static_cast<float>(j) / static_cast<float>(n - 1);  // 0 = tail end, 1 = head
            float thj;
            pts[j] = pos(u - tail * (1.f - f), &thj);
            if (j == n - 1) thH = thj;
            float behind = visibleAt(s, pts[j], std::sin(thj) < 0.f);
            wid[j] = size * (0.35f + 0.9f * f) * (1.15f - 0.55f * u);
            cols[j] = withA(mixC(col, s.yellow, smooth(0.45f, 1.f, u)), f * f * fade * behind * A);
        }
        softStrip(dl, uv, pts, wid, cols, n);
        float behindH = visibleAt(s, pts[n - 1], std::sin(thH) < 0.f);
        softDot(dl, uv, pts[n - 1], size * 3.2f, 1.f, withA(mixC(col, s.yellow, u), 0.55f * fade * behindH * A), 10);
    };
    {
        uint32_t sd = 0xFA11u;
        int n = static_cast<int>(w * h / (22000.f * k * k));
        n = n < 3 ? 3 : (n > 14 ? 14 : n);
        for (int i = 0; i < n; i++) {
            float per = 7.f + 6.f * rand01(sd), ph = rand01(sd), th0 = rand01(sd) * kTau;
            float r0 = R * (8.f + 5.f * rand01(sd));
            float size = (0.8f + 0.9f * rand01(sd)) * k * (tiny ? 0.8f : 1.f);
            fall(fract(time / per + ph), r0, th0, size, s.star, 1.f);
        }
        // the comet
        uint32_t cs = mixBits(static_cast<uint32_t>(std::floor(time / cyc)) * 0x51EDu + 7u) | 1u;
        float th0 = rand01(cs) * kTau;
        fall(cc / eatAt, R * 12.f, th0, 2.2f * k, mixC(C4{0.6f, 0.8f, 1.f, 1.f}, s.star, 0.3f), 2.6f);
    }

    // ---- 10) lens flare: a soft streak of light (huge when the comet is eaten) -----------
    {
        float L = R * (2.2f + 6.f * flash);
        float al = (0.06f + 0.35f * flash) * A;
        ImVec2 d(s.cr, s.sr);  // along the disk
        ImVec2 c0(C.x - d.x * L, C.y - d.y * L), c1(C.x + d.x * L, C.y + d.y * L);
        softLine(dl, uv, c0, c1, R * (0.09f + 0.08f * flash), withA(mixC(s.yellow, kWhite, 0.4f), al * 0.6f));
        if (flash > 0.02f) {
            softLine(dl, uv, ImVec2(C.x - d.x * L * 0.6f, C.y - d.y * L * 0.6f), ImVec2(C.x + d.x * L * 0.6f, C.y + d.y * L * 0.6f),
                     R * 0.03f, withA(kWhite, 0.22f * flash * A));
            softDot(dl, uv, ImVec2(C.x + R * 1.9f, C.y - R * 0.9f), R * 0.22f, 1.f, withA(C4{0.6f, 0.8f, 1.f, 1.f}, 0.3f * flash * A), 12);
            softDot(dl, uv, ImVec2(C.x - R * 2.6f, C.y + R * 1.1f), R * 0.32f, 1.f, withA(s.yellow, 0.25f * flash * A), 12);
        }
    }

    // ---- 11) dust floating close to you (moves the most with the mouse) ----------------
    if (!tiny) {
        uint32_t sd = 0xD057u;
        for (int i = 0; i < 6; i++) {
            float u = rand01(sd), v = rand01(sd), sz = rand01(sd);
            float x = a.x + fract(u + time * 0.012f) * w - lx * 30.f * k;
            float y = a.y + fract(v + time * 0.006f) * h - ly * 22.f * k;
            softDot(dl, uv, ImVec2(x, y), (6.f + 10.f * sz) * k, 1.f, withA(s.star, 0.04f * A), 14);
        }
        // a soft shade on the left so the setting names stay easy to read
        C4 shade = c4(t.panel, 0.55f * A), none = c4(t.panel, 0.f);
        quad4(dl, uv, a, ImVec2(a.x + w * 0.5f, b.y), shade, none, none, shade);
    }
}

void miniHole(ImDrawList* dl, ImVec2 c, float r, ThemeColors const& t, float time, float alpha) {
    if (alpha <= 0.003f || r <= 0.5f) return;
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    Scene s = makeColors(t);
    s.C = c;
    s.R = r;
    s.q = 0.3f;
    s.rin = 1.2f * r;
    s.rout = 2.6f * r;
    s.time = time * 1.6f;  // small things spin faster
    s.A = clamp01(alpha);
    s.flash = 0.f;
    softDot(dl, uv, c, 3.2f * r, 0.7f, withA(mixC(s.disk, s.hot, 0.3f), 0.4f * s.A), 18);
    auto dcol = [&](float rr, float th) { return diskColor(s, rr, th); };
    ringMesh(dl, uv, c, s.rin, s.rout, 3, kTau * 0.5f, kTau, 20, s.q, dcol);
    dl->AddCircleFilled(c, r, pack(C4{0.f, 0.f, 0.f, s.A}), 24);
    ringMesh(dl, uv, c, r * 0.97f, r * 1.35f, 2, 0.f, kTau, 24, 1.f, [&](float rr, float ph) -> C4 {
        float prof = rr < 0.3f ? smooth(0.f, 0.3f, rr) : 1.f - smooth(0.3f, 1.f, rr);
        return withA(mixC(s.hot, kWhite, 0.5f), clamp01(prof * (1.f + 0.4f * std::cos(ph)) * 0.95f) * s.A);
    });
    ringMesh(dl, uv, c, s.rin, s.rout, 3, 0.f, kTau * 0.5f, 20, s.q, dcol);
}

void blackHoleTab(ImDrawList* dl, ImVec2 a, ImVec2 b, ThemeColors const& t, float k, float time, float lit, float hover,
                  uint32_t seed, float rounding) {
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    Scene s = makeColors(t);
    float L = clamp01(lit), H = clamp01(hover);
    float w = b.x - a.x, h = b.y - a.y;
    // deep space inside the button, warmer when picked
    C4 base = mixC(c4(t.tab), c4(t.tabActive), L);
    dl->AddRectFilled(a, b, pack(base), rounding);
    dl->PushClipRect(a, b, true);
    // light from the black hole shining in from the page side
    softDot(dl, uv, ImVec2(b.x + h * 0.2f, (a.y + b.y) * 0.5f), w * (0.55f + 0.25f * L), 0.6f,
            withA(mixC(s.disk, s.hot, 0.3f), (0.12f + 0.3f * L + 0.12f * H) * (0.85f + 0.15f * std::sin(time * 2.f + static_cast<float>(seed)))), 18);
    // a little nebula
    softDot(dl, uv, ImVec2(a.x + w * 0.3f, a.y + h * 0.35f), w * 0.35f, 0.5f, c4(t.outline, 0.1f + 0.08f * L), 14);
    // stars; when you hover they streak like going to warp speed
    uint32_t sd = 0x57A2u + seed * 977u;
    ImVec2 focus(a.x + h * 0.55f, (a.y + b.y) * 0.5f);
    for (int i = 0; i < 9; i++) {
        float x = a.x + rand01(sd) * w, y = a.y + rand01(sd) * h, sz = rand01(sd);
        float tw = 0.5f + 0.5f * std::sin(time * (1.5f + 2.f * sz) + static_cast<float>(i * 3 + static_cast<int>(seed)));
        C4 col = withA(mixC(s.star, s.hot, sz > 0.8f ? 0.5f : 0.f), (0.35f + 0.5f * tw) * (0.7f + 0.3f * L));
        ImVec2 p(x, y);
        if (H > 0.02f) {
            // streak away from the icon, moving outwards
            float dx = x - focus.x, dy = y - focus.y;
            float d = std::sqrt(dx * dx + dy * dy) + 1e-3f;
            float run = fract(time * 1.3f + sz);
            ImVec2 head(x + dx / d * run * 14.f * k * H, y + dy / d * run * 14.f * k * H);
            ImVec2 tail(head.x - dx / d * 10.f * k * H, head.y - dy / d * 10.f * k * H);
            softLine(dl, uv, tail, head, (0.5f + 0.6f * sz) * k, withA(col, col.a * H), false);
        }
        softDot(dl, uv, p, (0.8f + 1.4f * sz) * k * 1.6f, 1.f, withA(col, col.a * (1.f - 0.6f * H)), 6);
    }
    dl->PopClipRect();
    // a light running round the edge of the button
    float per = 2.f * (w + h);
    float run = fract(time * (0.18f + 0.12f * L) + static_cast<float>(seed) * 0.137f);
    for (int j = 0; j < 6; j++) {
        float d = fract(run - static_cast<float>(j) * 0.012f) * per;
        ImVec2 p;
        if (d < w) p = ImVec2(a.x + d, a.y);
        else if (d < w + h) p = ImVec2(b.x, a.y + (d - w));
        else if (d < 2.f * w + h) p = ImVec2(b.x - (d - w - h), b.y);
        else p = ImVec2(a.x, b.y - (d - 2.f * w - h));
        float f = 1.f - static_cast<float>(j) / 6.f;
        softDot(dl, uv, p, (3.f + 4.f * f) * k, 1.f, withA(mixC(s.hot, kWhite, 0.3f * f), (0.25f + 0.45f * L) * f * f), 10);
    }
}

void blackHoleInflow(ImDrawList* dl, ImVec2 a, ImVec2 b, ImVec2 target, ThemeColors const& t, float k, float time) {
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    Scene s = makeColors(t);
    uint32_t sd = 0x1F10u;
    for (int i = 0; i < 10; i++) {
        float sy = rand01(sd), sp = rand01(sd), sz = rand01(sd);
        float u = fract(time * (0.45f + 0.35f * sp) + static_cast<float>(i) * 0.1f);
        ImVec2 start(a.x + (b.x - a.x) * 0.45f, a.y + (b.y - a.y) * (0.15f + 0.7f * sy));
        float e = u * u;  // speeds up as it gets closer
        float swirlAmt = std::sin(e * 5.f + static_cast<float>(i)) * 4.f * k * (1.f - e);  // a little wiggle on the way in
        ImVec2 p(lerpf(start.x, target.x, e), lerpf(start.y, target.y, e) + swirlAmt);
        ImVec2 q(lerpf(start.x, target.x, e * 0.85f), lerpf(start.y, target.y, e * 0.85f));
        float al = smooth(0.f, 0.15f, u) * (1.f - smooth(0.85f, 1.f, u)) * (0.4f + 0.5f * sz);
        C4 col = withA(mixC(s.star, s.hot, e), al);
        softLine(dl, uv, q, p, (0.6f + 0.8f * sz) * k, col, false);
        softDot(dl, uv, p, (1.6f + 1.6f * sz) * k, 1.f, col, 8);
    }
}

}  // namespace ui
