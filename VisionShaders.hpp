#pragma once
// Sketch Vision shaders (GLSL 1.10). Made from vision/glsl/*.glsl - tested with desktop OpenGL.

namespace vision::shaders {

inline constexpr char const* kVert =
    R"SV(attribute vec2 a_position;
attribute vec2 a_texCoord;
varying vec2 v_uv;
void main() {
    v_uv = a_texCoord;
    gl_Position = vec4(a_position, 0.0, 1.0);
}
)SV";

inline constexpr char const* kStats =
    R"SV(float sv_hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float sv_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = sv_hash(i);
    float b = sv_hash(i + vec2(1.0, 0.0));
    float c = sv_hash(i + vec2(0.0, 1.0));
    float d = sv_hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
// 1 below lo, 0 above hi (lo < hi; GLSL smoothstep with reversed edges is undefined)
float sv_down(float lo, float hi, float x) { return 1.0 - smoothstep(lo, hi, x); }

// rounded box and 5-point star shapes (distance < 0 = inside)
float sv_box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
float sv_star(vec2 p, float r, float rf) {
    vec2 k1 = vec2(0.809016994375, -0.587785252292);
    vec2 k2 = vec2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0 * max(dot(k1, p), 0.0) * k1;
    p -= 2.0 * max(dot(k2, p), 0.0) * k2;
    p.x = abs(p.x);
    p.y -= r;
    vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}
vec2 sv_rot(vec2 p, float a) {
    float c = cos(a);
    float s = sin(a);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}
// Pass 1: one small pixel per block of the screen: how bright, how busy.
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_px;      // one screen pixel in uv
uniform float u_block;  // block size in screen pixels
uniform sampler2D u_over;   // the player(s) alone
uniform float u_hasOver;
void main() {
    float s = 0.0;
    float s2 = 0.0;
    float sq = 0.0;
    float pa = 0.0;
    float q = u_block * 0.25;
    for (int j = 0; j < 4; j++) {
        for (int i = 0; i < 4; i++) {
            vec2 o = (vec2(float(i), float(j)) - 1.5) * q;
            vec3 c = texture2D(u_tex, v_uv + o * u_px).rgb;
            float l = dot(c, vec3(0.299, 0.587, 0.114));
            s += l;
            s2 += l * l;
            sq += sqrt(l);
            pa = max(pa, texture2D(u_over, v_uv + o * u_px).a);
        }
    }
    s /= 16.0;
    s2 /= 16.0;
    sq /= 16.0;
    float sd = sqrt(max(s2 - s * s, 0.0));
    gl_FragColor = vec4(s, clamp(sd * 2.0, 0.0, 1.0), sq, pa * u_hasOver);
}
)SV";

inline constexpr char const* kBlur =
    R"SV(float sv_hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float sv_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = sv_hash(i);
    float b = sv_hash(i + vec2(1.0, 0.0));
    float c = sv_hash(i + vec2(0.0, 1.0));
    float d = sv_hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
// 1 below lo, 0 above hi (lo < hi; GLSL smoothstep with reversed edges is undefined)
float sv_down(float lo, float hi, float x) { return 1.0 - smoothstep(lo, hi, x); }

// rounded box and 5-point star shapes (distance < 0 = inside)
float sv_box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
float sv_star(vec2 p, float r, float rf) {
    vec2 k1 = vec2(0.809016994375, -0.587785252292);
    vec2 k2 = vec2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0 * max(dot(k1, p), 0.0) * k1;
    p -= 2.0 * max(dot(k2, p), 0.0) * k2;
    p.x = abs(p.x);
    p.y -= r;
    vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}
vec2 sv_rot(vec2 p, float a) {
    float c = cos(a);
    float s = sin(a);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}
// Pass 2/3: soft blur of the small stats picture (one direction at a time).
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_dir;     // one small pixel in uv, along x or y
void main() {
    vec4 c = texture2D(u_tex, v_uv) * 0.2270;
    c += (texture2D(u_tex, v_uv + u_dir * 1.3846) + texture2D(u_tex, v_uv - u_dir * 1.3846)) * 0.3162;
    c += (texture2D(u_tex, v_uv + u_dir * 3.2308) + texture2D(u_tex, v_uv - u_dir * 3.2308)) * 0.0703;
    gl_FragColor = c;
}
)SV";

inline constexpr char const* kSketch =
    R"SV(float sv_hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float sv_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = sv_hash(i);
    float b = sv_hash(i + vec2(1.0, 0.0));
    float c = sv_hash(i + vec2(0.0, 1.0));
    float d = sv_hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
// 1 below lo, 0 above hi (lo < hi; GLSL smoothstep with reversed edges is undefined)
float sv_down(float lo, float hi, float x) { return 1.0 - smoothstep(lo, hi, x); }

// rounded box and 5-point star shapes (distance < 0 = inside)
float sv_box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
float sv_star(vec2 p, float r, float rf) {
    vec2 k1 = vec2(0.809016994375, -0.587785252292);
    vec2 k2 = vec2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0 * max(dot(k1, p), 0.0) * k1;
    p -= 2.0 * max(dot(k2, p), 0.0) * k2;
    p.x = abs(p.x);
    p.y -= r;
    vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}
vec2 sv_rot(vec2 p, float a) {
    float c = cos(a);
    float s = sin(a);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}
// Pass 4: draw the screen as a notebook sketch.
varying vec2 v_uv;
uniform sampler2D u_tex;     // the game screen
uniform sampler2D u_stats;   // blurred brightness / busyness
uniform vec2 u_res;          // screen size in pixels
uniform float u_k;           // screen height / 1080
uniform float u_seed;        // changes 12 times a second when lines wiggle
uniform vec4 u_p0;           // line radius, line low, line high, line alpha
uniform vec4 u_p1;           // hue in lines, color wash, hatching, grain
uniform vec3 u_ink;          // line color
uniform float u_crayon;      // 1 = crayon: thick waxy lines, streaky color
uniform sampler2D u_over;    // the player(s) alone, for the outline
uniform float u_hasOver;
uniform vec4 u_erase;        // where you died: x, y (px), size (px), how far the wipe got (0..1)
uniform vec4 u_eraser;       // the eraser: x, y (px), how visible (0..1), how strong the wipe is (0..1)
uniform vec4 u_star;         // gold star sticker: x, y (px), size (px), shown (0/1)
uniform vec4 u_star2;        // star: turn (radians), scale, impact lines (0..1)
uniform vec4 u_poof;         // chalk dust where you died: x, y (px), size (px), time since (s), < 0 = off
uniform vec3 u_poofCol;      // the player's main color (some of the dust)
uniform float u_mode;        // 0 notebook (Pencil, Pen, Crayon), 1 Static, 2 Metallic, 3 Hell, 4 Ray, 5 Chalkboard,
                             // 6 Neon, 7 Watercolor, 8 Pixel, 9 Manga, 10 Glitch, 11 Underwater, 12 Matrix, 13 Dimension Rift
uniform float u_time;        // seconds, for the moving parts of the special looks
uniform vec4 u_click;        // Manga speed lines: player x, y (px), seconds since the last click, player size (px; 0 = none)
uniform float u_beat;        // Beat drawing: 1 right on a beat of the song, fading back to 0

vec3 sv_lift(vec3 c, float dark, float gain) {
    return clamp(mix(c, sqrt(c), dark) * gain, 0.0, 1.0);
}

float sv_l(vec2 p, float dark, float gain) {
    return dot(sv_lift(texture2D(u_tex, p).rgb, dark, gain), vec3(0.299, 0.587, 0.114));
}

void main() {
    float k = u_k;
    vec2 px = v_uv * u_res;
    float M = floor(u_mode + 0.5);
    bool mStatic = M == 1.0;
    bool mMetal = M == 2.0;
    bool mHell = M == 3.0;
    bool mRay = M == 4.0;
    bool mChalk = M == 5.0;
    bool mNeon = M == 6.0;
    bool mWater = M == 7.0;
    bool mPixel = M == 8.0;
    bool mManga = M == 9.0;
    bool mGlitch = M == 10.0;
    bool mSea = M == 11.0;
    bool mMatrix = M == 12.0;
    bool mRift = M == 13.0;
    bool realPic = mRay || mGlitch || mSea || mRift;  // these show the real game picture

    // 1. wobble: nudge where we read the screen along a smooth noise field
    vec2 cell = px / (70.0 * k) + vec2(u_seed * 17.31, u_seed * 9.73);
    vec2 d = vec2(sv_noise(cell), sv_noise(cell + vec2(31.7, 12.9))) - 0.5;
    vec2 uv = v_uv + d * ((5.2 + 6.0 * u_beat) * k) / u_res;  // (beats make the lines jump more)
    float tvFrame = floor(u_time * 24.0);  // Static: the fuzz changes 24 times a second
    if (realPic || mNeon) uv = v_uv;  // the real picture / steady neon tubes: no wobble
    uv = 0.5 + (uv - 0.5) * (1.0 - 0.008 * u_beat);  // Beat drawing: the picture bumps toward you a tiny bit
    float pixSize = 6.0 * k;                 // Pixel: how big one chunky pixel is
    if (mPixel) uv = (floor(px / pixSize) + 0.5) * pixSize / u_res;
    vec2 mCell = vec2(12.0, 16.0) * k;       // Matrix: one letter's spot
    if (mMatrix) uv = (floor(px / mCell) + 0.5) * mCell / u_res;
    if (mSea) {
        // Underwater: everything sways gently
        uv = v_uv + vec2(sin(px.y / (55.0 * k) + u_time * 1.7) * 2.6, sin(px.x / (70.0 * k) + u_time * 1.3) * 1.8) * k / u_res;
    }
    float gf = floor(u_time * 12.0);  // Glitch: what's broken changes 12 times a second
    float gBlock = 0.0;
    float gInvert = 0.0;
    if (mGlitch) {
        float gShift = 0.0;
        float band = floor(px.y / (18.0 * k));
        if (sv_hash(vec2(band, gf)) > 0.9) gShift = (sv_hash(vec2(band, gf + 7.0)) - 0.5) * 90.0 * k;
        vec2 bc = vec2(sv_hash(vec2(gf, 1.3)), sv_hash(vec2(gf, 2.9)));
        vec2 bs = vec2(0.08 + 0.3 * sv_hash(vec2(gf, 4.1)), 0.03 + 0.1 * sv_hash(vec2(gf, 5.7)));
        if (sv_hash(vec2(gf, 6.6)) > 0.5 && abs(v_uv.x - bc.x) < bs.x && abs(v_uv.y - bc.y) < bs.y) {
            gBlock = 1.0;
            gShift += (sv_hash(vec2(gf, 8.8)) - 0.5) * 140.0 * k;
            gInvert = step(0.72, sv_hash(vec2(gf, 9.9)));
        }
        if (sv_hash(vec2(gf, 3.3)) > 0.8) gShift += (sv_hash(vec2(gf, 3.4)) - 0.5) * 10.0 * k;
        uv = v_uv + vec2(gShift / u_res.x, 0.0);
    }
    vec2 crt = v_uv * 2.0 - 1.0;  // Static: where we are on the curved TV glass (-1..1)
    if (mStatic) {
        crt *= 1.0 + vec2(0.035, 0.05) * (crt.yx * crt.yx);
        uv = crt * 0.5 + 0.5 + (uv - v_uv);
        // Static: each row of the picture shakes sideways a tiny bit, and now and then a band tears
        float row = floor(px.y / (4.0 * k));
        float tear = step(0.96, sv_hash(vec2(tvFrame, 7.7)));
        float bandY = sv_hash(vec2(tvFrame, 2.1));
        float inBand = 1.0 - smoothstep(0.0, 0.06, abs(v_uv.y - bandY));
        uv.x += ((sv_hash(vec2(row, tvFrame)) - 0.5) * 2.0 + tear * inBand * 34.0) * k / u_res.x;
    }
    if (mHell) {
        // Hell: heat shimmer rising up the screen
        float hz = sin(px.y / (23.0 * k) - u_time * 7.0) + 0.5 * sin(px.y / (11.0 * k) + px.x / (57.0 * k) - u_time * 4.3);
        uv.x += hz * 1.8 * k / u_res.x;
        uv.y += sin(px.x / (31.0 * k) + u_time * 3.1) * 0.9 * k / u_res.y;
    }

    // 2. how bright / busy this area is; lift dark areas so dim levels still get drawn
    vec4 st = texture2D(u_stats, v_uv);
    float dark = sv_down(0.12, 0.45, st.r);
    float bl = mix(st.r, st.b, dark);
    float gain = 1.0 + (clamp(0.62 / (bl + 0.12), 0.9, 2.4) - 1.0) * dark;
    float busy = st.g;

    // 3. edges (Sobel on the lifted colors)
    vec2 o = (u_p0.x * k) / u_res;
    vec3 c00 = sv_lift(texture2D(u_tex, uv + vec2(-o.x, -o.y)).rgb, dark, gain);
    vec3 c10 = sv_lift(texture2D(u_tex, uv + vec2(0.0, -o.y)).rgb, dark, gain);
    vec3 c20 = sv_lift(texture2D(u_tex, uv + vec2(o.x, -o.y)).rgb, dark, gain);
    vec3 c01 = sv_lift(texture2D(u_tex, uv + vec2(-o.x, 0.0)).rgb, dark, gain);
    vec3 c11 = sv_lift(texture2D(u_tex, uv).rgb, dark, gain);
    vec3 c21 = sv_lift(texture2D(u_tex, uv + vec2(o.x, 0.0)).rgb, dark, gain);
    vec3 c02 = sv_lift(texture2D(u_tex, uv + vec2(-o.x, o.y)).rgb, dark, gain);
    vec3 c12 = sv_lift(texture2D(u_tex, uv + vec2(0.0, o.y)).rgb, dark, gain);
    vec3 c22 = sv_lift(texture2D(u_tex, uv + vec2(o.x, o.y)).rgb, dark, gain);
    vec3 gx = (c20 + 2.0 * c21 + c22) - (c00 + 2.0 * c01 + c02);
    vec3 gy = (c02 + 2.0 * c12 + c22) - (c00 + 2.0 * c10 + c20);
    float edge = sqrt(dot(gx, gx) + dot(gy, gy)) * 0.25;
    // busy spots only keep their strongest lines, so they stay readable
    float lo = u_p0.y + busy * 0.22;
    float hi = u_p0.z + busy * 0.55;
    float line = smoothstep(lo, hi, edge);
    float strong = smoothstep(hi, hi * 2.6, edge);
    if (u_crayon > 0.5) {
        // crayon: also look for edges a bit further out, so lines come out thick and waxy
        vec2 q = o * 2.2;
        float a00 = sv_l(uv + vec2(-q.x, -q.y), dark, gain);
        float a10 = sv_l(uv + vec2(0.0, -q.y), dark, gain);
        float a20 = sv_l(uv + vec2(q.x, -q.y), dark, gain);
        float a01 = sv_l(uv + vec2(-q.x, 0.0), dark, gain);
        float a21 = sv_l(uv + vec2(q.x, 0.0), dark, gain);
        float a02 = sv_l(uv + vec2(-q.x, q.y), dark, gain);
        float a12 = sv_l(uv + vec2(0.0, q.y), dark, gain);
        float a22 = sv_l(uv + vec2(q.x, q.y), dark, gain);
        float ex = (a20 + 2.0 * a21 + a22) - (a00 + 2.0 * a01 + a02);
        float ey = (a02 + 2.0 * a12 + a22) - (a00 + 2.0 * a10 + a20);
        float edge2 = sqrt(ex * ex + ey * ey) * 0.25;
        line = max(line, 0.75 * smoothstep(lo, hi, edge2));
    }

    // 4. light and dark shapes get shading; plain background stays paper
    vec3 cn = c11;
    float lum = dot(cn, vec3(0.299, 0.587, 0.114));
    float bg = clamp(bl * gain, 0.0, 1.0);
    float shade = smoothstep(0.06, 0.45, abs(lum - bg));

    // 5. colored-pencil wash (stronger on detailed things than on flat background)
    vec3 raw = texture2D(u_tex, uv).rgb;
    float mx = max(cn.r, max(cn.g, cn.b));
    float mn = min(cn.r, min(cn.g, cn.b));
    float sat = (mx - mn) / max(mx, 0.001);
    vec3 hue = cn / max(mx, 0.001);
    float mo = max(raw.r, max(raw.g, raw.b));
    // pale colors (bright levels) count too: weight by "is it colored at all", and push pale tints out
    float colored = smoothstep(0.04, 0.10, sat);
    float boost = mix(1.0, clamp(0.42 / max(sat, 0.001), 1.0, 2.6), colored);
    hue = clamp(1.0 - (1.0 - hue) * boost, 0.0, 1.0);
    float wm = u_p1.y * colored * (0.6 + 0.4 * sat) * smoothstep(0.12, 0.45, mx) * (0.45 + 0.55 * smoothstep(0.08, 0.5, mo));
    wm *= 0.62 + 0.38 * smoothstep(0.015, 0.09, busy + line * 0.1);
    if (u_crayon > 0.5) {
        // crayon: diagonal waxy streaks with little gaps of paper, and brighter colors
        vec2 r = vec2(px.x * 0.906 + px.y * 0.423, px.y * 0.906 - px.x * 0.423);
        float n = sv_noise(vec2(r.x / (40.0 * k), r.y / (4.5 * k)));
        float n2 = sv_noise(px / (30.0 * k) + 4.0);
        wm *= 0.35 + 0.65 * smoothstep(0.30, 0.48, n + 0.12 * (n2 - 0.5));
        float avg = (hue.r + hue.g + hue.b) / 3.0;
        hue = clamp((hue - avg) * 1.25 + avg, 0.0, 1.0);
    }
    vec3 wash = 1.0 - clamp(wm, 0.0, 1.1) * (1.0 - hue) * 0.85;

    // 6. paper: cream, tooth grain, blue lines, red margin
    float tooth = sv_noise(px / (3.0 * k)) * 0.6 + sv_noise(px / (9.0 * k) + 7.0) * 0.4;
    vec3 paper = vec3(0.985, 0.975, 0.94) * (0.97 + 0.03 * tooth);
    float sp = 40.0 * k;
    float yTop = u_res.y - px.y;
    float rule = sv_down(0.7 * k, 1.5 * k, abs(mod(yTop, sp) - sp * 0.5));
    paper = mix(paper, vec3(0.62, 0.74, 0.92), 0.35 * rule);
    float marg = sv_down(0.8 * k, 1.6 * k, abs(px.x - 150.0 * k));
    paper = mix(paper, vec3(0.92, 0.55, 0.55), 0.5 * marg);
    if (mStatic) {
        // Static: the dark glass of an old TV
        paper = vec3(0.075, 0.08, 0.085);
    } else if (mMetal) {
        // Metallic: brushed steel with a soft shine sweeping across now and then
        float brush = sv_noise(vec2(px.x / (260.0 * k), px.y / (1.1 * k))) * 0.6 + sv_noise(vec2(px.x / (90.0 * k), px.y / (0.6 * k)) + 3.0) * 0.4;
        vec3 steel = vec3(0.56, 0.585, 0.63) * (0.84 + 0.22 * brush);
)SV"
    R"SV(        float sweep = v_uv.x * 0.8 + v_uv.y * 0.5 - fract(u_time * 0.09) * 3.2 + 0.6;
        steel += vec3(0.20, 0.21, 0.22) * exp(-sweep * sweep * 22.0);
        steel *= 0.90 + 0.16 * v_uv.y;  // a bit brighter at the top, like light from above
        paper = steel;
    } else if (mHell) {
        // Hell: charred ground, glowing cracks, fire rising from below
        float ash = sv_noise(px / (18.0 * k)) * 0.6 + sv_noise(px / (5.0 * k) + 9.0) * 0.4;
        vec3 burnt = mix(vec3(0.03, 0.012, 0.01), vec3(0.11, 0.035, 0.022), ash);
        float cr = abs(sv_noise(px / (65.0 * k) + vec2(0.0, u_time * 0.04)) - 0.5);
        float crack = sv_down(0.0, 0.016, cr) * (0.55 + 0.45 * sv_noise(px / (25.0 * k) + 2.0)) * smoothstep(0.5, 0.72, sv_noise(px / (150.0 * k) + 5.0));
        burnt += vec3(0.85, 0.22, 0.03) * crack * (0.45 + 0.2 * sin(u_time * 2.7 + px.x / (90.0 * k)));
        float flame = sv_noise(vec2(px.x / (55.0 * k), px.y / (38.0 * k) - u_time * 1.7));
        float fh = clamp(v_uv.y + (flame - 0.5) * 0.22, 0.0, 1.0);
        burnt += vec3(0.80, 0.20, 0.02) * sv_down(0.0, 0.30, fh) * 0.45;
        paper = burnt;
    } else if (realPic) {
        paper = texture2D(u_tex, uv).rgb;
    } else if (mChalk) {
        // Chalkboard: a green board with old smudges and eraser swipes
        float smudge = sv_noise(px / (160.0 * k)) * 0.6 + sv_noise(px / (40.0 * k) + 3.0) * 0.4;
        vec3 board = vec3(0.105, 0.205, 0.155) * (0.88 + 0.22 * smudge);
        float swipe = sv_noise(vec2(px.x / (380.0 * k), px.y / (26.0 * k)) + 11.0);
        board += vec3(0.05, 0.06, 0.055) * smoothstep(0.55, 0.85, swipe);
        board += vec3(0.05) * step(0.995, sv_hash(floor(px / (2.0 * k))));
        paper = board;
    } else if (mNeon) {
        paper = vec3(0.012, 0.010, 0.018);
    } else if (mWater) {
        // Watercolor: bumpy white art paper
        float bumps = sv_noise(px / (4.0 * k)) * 0.5 + sv_noise(px / (13.0 * k) + 2.0) * 0.5;
        paper = vec3(0.975, 0.97, 0.955) * (0.94 + 0.06 * bumps);
    } else if (mPixel) {
        paper = texture2D(u_tex, uv).rgb;
    } else if (mManga) {
        paper = vec3(0.975, 0.97, 0.955);
    } else if (mMatrix) {
        paper = vec3(0.0, 0.012, 0.004);
    }
    vec3 col = paper * wash;

    // 7. hatching where shapes are darker or lighter than around them
    float hsp = 9.0 * k;
    float wob = (sv_noise(px / (40.0 * k) + u_seed * 5.0) - 0.5) * 3.0 * k;
    float h1 = sv_down(0.4 * k, 1.4 * k, abs(mod(px.x + px.y + wob, hsp) - hsp * 0.5));
    float h2 = sv_down(0.4 * k, 1.4 * k, abs(mod(px.x - px.y + wob, hsp) - hsp * 0.5));
    float hatch = h1 * smoothstep(0.15, 0.4, shade) + h2 * smoothstep(0.55, 0.85, shade);
    hatch *= (0.6 + 0.4 * tooth) * (0.55 + 0.45 * smoothstep(0.015, 0.09, busy));
    vec3 hcol = u_ink * (1.0 - u_p1.x) + hue * u_p1.x * 0.55;
    float ha = u_p1.z * 0.55 * hatch;
    col = mix(col, hcol, ha);

    // 8. the pencil lines: strong edges darker, paper tooth breaks them up a little
    float la = line * u_p0.w * (1.0 - u_p1.w * 0.6 * (1.0 - tooth)) * (0.72 + 0.28 * strong);
    vec3 lcol = u_ink * (1.0 - u_p1.x) + hue * 0.6 * u_p1.x;
    col = mix(col, lcol, clamp(la, 0.0, 1.0));

    // 8b. the other looks, built from the same lines, shading and colors
    float wideEdge = 0.0;
    if (mStatic || mHell || mChalk || mNeon || mWater) {
        vec2 q = o * 3.0;
        float b00 = sv_l(uv + vec2(-q.x, -q.y), dark, gain);
        float b10 = sv_l(uv + vec2(0.0, -q.y), dark, gain);
        float b20 = sv_l(uv + vec2(q.x, -q.y), dark, gain);
        float b01 = sv_l(uv + vec2(-q.x, 0.0), dark, gain);
        float b21 = sv_l(uv + vec2(q.x, 0.0), dark, gain);
        float b02 = sv_l(uv + vec2(-q.x, q.y), dark, gain);
        float b12 = sv_l(uv + vec2(0.0, q.y), dark, gain);
        float b22 = sv_l(uv + vec2(q.x, q.y), dark, gain);
        float wx = (b20 + 2.0 * b21 + b22) - (b00 + 2.0 * b01 + b02);
        float wy = (b02 + 2.0 * b12 + b22) - (b00 + 2.0 * b10 + b20);
        wideEdge = smoothstep(lo, hi, sqrt(wx * wx + wy * wy) * 0.25);
    }
    if (mStatic) {
        // Static: a black-and-white TV picture with glowing white lines
        float pic = clamp(lum, 0.0, 1.0);
        vec3 tv = paper + vec3(0.58) * pow(pic, 1.1) * (0.6 + 0.4 * clamp(wm + shade, 0.0, 1.0));
        tv = mix(tv, tv * 0.7, ha * 0.5);
        tv += vec3(0.30) * wideEdge;  // the phosphor glows around bright lines
        tv = mix(tv, vec3(0.98), clamp(line * (0.85 + 0.15 * strong), 0.0, 1.0));
        col = tv;
    } else if (mMetal) {
        // Metallic: shapes stamped into the steel (light from the top-left), colors like tinted metal
        vec3 lw = vec3(0.299, 0.587, 0.114);
        vec2 G = vec2(dot(gx, lw), dot(gy, lw));
        float relief = clamp((G.x - G.y) * 0.9, -1.0, 1.0);
        vec2 bo = vec2(-1.0, 1.0) * (9.0 * k) / u_res;
        float bevel = texture2D(u_stats, v_uv + bo).r - texture2D(u_stats, v_uv - bo).r;
        float onThing = 0.25 + 0.75 * smoothstep(0.08, 0.4, shade);  // flat background stays plain steel
        vec3 tint = mix(vec3(1.0), mix(vec3(0.78), hue, 0.6), clamp(wm, 0.0, 1.0) * u_p1.y * onThing);
        vec3 m = paper * tint * (0.80 + 0.32 * lum);
        m += vec3(0.32) * max(relief, 0.0) - vec3(0.30) * max(-relief, 0.0);
        m += vec3(0.55) * bevel;
        m = mix(m, m * 0.62, ha * 0.6);
        m = mix(m, u_ink, clamp(la, 0.0, 1.0) * 0.72);
        m += vec3(0.30) * pow(clamp(lum, 0.0, 1.0), 6.0);
        m += vec3(0.40) * relief * max(relief, 0.0);  // sharp glints where an edge faces the light
        m = (m - 0.5) * 1.08 + 0.5;
        col = clamp(m, 0.0, 1.0);
    } else if (mHell) {
        // Hell: fire colors, scorched hatching and lines that glow like hot coals
        float glow = wideEdge;
        float heat = clamp(lum * 1.1, 0.0, 1.0);
        vec3 fire = mix(vec3(0.28, 0.03, 0.015), vec3(0.95, 0.30, 0.04), smoothstep(0.1, 0.6, heat));
        fire = mix(fire, vec3(1.0, 0.80, 0.35), smoothstep(0.7, 1.0, heat));
        float onThing = 0.3 + 0.7 * smoothstep(0.08, 0.4, shade);  // flat background stays scorched
        vec3 h = mix(paper, fire, clamp(wm * u_p1.y * 0.85 * onThing + shade * 0.35 + smoothstep(0.45, 0.95, lum) * 0.8, 0.0, 1.0));
        h = mix(h, vec3(0.30, 0.025, 0.01), ha * 0.3);
        // the lines burn: hot spots crawl along them
        float burn = 0.7 + 0.3 * sv_noise(px / (16.0 * k) + vec2(0.0, -u_time * 3.2)) + 0.1 * sin(u_time * 11.0 + px.x / (40.0 * k));
        h += vec3(0.75, 0.15, 0.02) * glow * 0.6 * burn;
        float core = clamp(strong * 0.8 + line * 0.35, 0.0, 1.0) * burn;
        vec3 lava = mix(vec3(0.95, 0.26, 0.03), vec3(1.0, 0.90, 0.58), clamp(core, 0.0, 1.0));
        h = mix(h, lava, clamp(line * (0.85 + 0.15 * strong), 0.0, 1.0));
        col = h;
    } else if (mRay) {
        // Ray: the real picture lit by a light up in the sky: soft shadows, light rays, glow
        vec3 lw = vec3(0.299, 0.587, 0.114);
        vec2 L = vec2(0.70 + 0.08 * sin(u_time * 0.21), 0.93 + 0.03 * cos(u_time * 0.17));
        vec3 base = texture2D(u_tex, v_uv).rgb;
        vec2 toL = L - v_uv;
        // soft shadows: walk toward the light and see how much solid stuff is in the way
        // (solid = anything that stands out from the background around it)
        float occl = 0.0;
        for (int i = 1; i <= 20; i++) {
            float f = float(i) / 20.0;
            vec2 sp = v_uv + toL * (f * f * 0.32);
            float sl = dot(texture2D(u_tex, sp).rgb, lw);
            occl += smoothstep(0.06, 0.22, abs(sl - texture2D(u_stats, sp).r)) * (1.0 - f * 0.7);
        }
        occl = clamp(occl / 6.0, 0.0, 1.0);
        float selfSolid = smoothstep(0.06, 0.22, abs(dot(base, lw) - st.r));
        float shadow = occl * (1.0 - selfSolid);
        // light rays: bright things between here and the light shine toward you
        vec3 rays = vec3(0.0);
        float decay = 1.0;
        vec2 rs = toL / 48.0;
        vec2 rp = v_uv + rs * sv_hash(px);  // a random start per pixel hides the steps (fixed, so it doesn't sparkle)
        for (int i = 0; i < 48; i++) {
            rp += rs;
            vec3 rc = texture2D(u_tex, rp).rgb;
            rays += rc * smoothstep(0.5, 0.95, dot(rc, lw)) * decay;
            decay *= 0.955;
        }
        rays *= 0.13 * (1.0 - 0.7 * st.r);  // bright levels already have plenty of light
        rays = rays / (1.0 + rays);
        // which way each edge faces: edges facing the light catch it, the others fall into shade
        vec2 G = vec2(dot(gx, lw), dot(gy, lw));
        vec2 dirL = normalize(toL * u_res + 0.0001);
        float rim = clamp(dot(-G, dirL) * 1.6, -1.0, 1.0) * smoothstep(0.12, 0.45, length(G));  // only real edges
        vec3 lightCol = vec3(1.0, 0.93, 0.80);
        float dist = length((v_uv - L) * vec2(u_res.x / u_res.y, 1.0));
        // RTX: contact shadows (ambient occlusion) and light bouncing off colored things nearby
        float ao = 0.0;
        vec3 gi = vec3(0.0);
        for (int i = 0; i < 8; i++) {
            float ang = float(i) * 0.7853982 + 0.39;
            vec2 dir = vec2(cos(ang), sin(ang)) / u_res;
            vec2 ap = v_uv + dir * (14.0 * k);
            float al = dot(texture2D(u_tex, ap).rgb, lw);
            ao += smoothstep(0.06, 0.22, abs(al - texture2D(u_stats, ap).r));
            vec3 gc = texture2D(u_tex, v_uv + dir * (46.0 * k)).rgb;
            gi += gc * dot(gc, lw);
        }
        ao /= 8.0;
        gi /= 8.0;
        // RTX: reflections. The top of a solid thing is shiny and mirrors what's above it
        vec3 refl = vec3(0.0);
        float rw = 0.0;
        if (selfSolid > 0.7) {
            float found = -1.0;
            for (int i = 1; i <= 12; i++) {
                vec2 upP = v_uv + vec2(0.0, float(i) * 3.0 * k / u_res.y);
                float ul = dot(texture2D(u_tex, upP).rgb, lw);
                float us = smoothstep(0.06, 0.22, abs(ul - texture2D(u_stats, upP).r));
                if (found < 0.0 && us < 0.5) found = float(i);
            }
            if (found > 0.0) {
                float dd = found * 3.0 * k;
                // only a real, sharp top edge is shiny (not a soft change in the background)
                float below = dot(texture2D(u_tex, v_uv + vec2(0.0, (dd - 3.0 * k) / u_res.y)).rgb, lw);
                float above = dot(texture2D(u_tex, v_uv + vec2(0.0, (dd + 3.0 * k) / u_res.y)).rgb, lw);
                refl = texture2D(u_tex, v_uv + vec2(0.0, 2.0 * dd / u_res.y)).rgb;
                rw = (1.0 - found / 13.0) * 0.35 * smoothstep(0.12, 0.3, abs(below - above));
            }
        }
        vec3 c = base * (0.74 + 0.45 * exp(-dist * dist * 1.1)) * (1.0 - 0.5 * shadow) * (1.0 - 0.4 * ao * (1.0 - selfSolid));
        c = mix(c, c * 0.7 + refl * 0.55, rw);  // a glossy layer, the block keeps its color
        c += (base * gi * 0.45 + gi * 0.04) * (1.0 - 0.8 * st.r);  // bright levels don't need more
        c += lightCol * mix(vec3(1.0), base, 0.45) * max(rim, 0.0) * 0.26 - vec3(0.13) * max(-rim, 0.0);
        c += rays * lightCol;
        c += base * pow(st.r, 4.0) * 0.4 * (1.0 - 0.5 * st.r);  // glow around bright things
        c += lightCol * exp(-dist * dist * 55.0) * 0.55;       // the light itself
        c *= 1.12;
        c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);  // movie-like colors (ACES)
        c = mix(vec3(dot(c, lw)), c, 1.18);  // keep the colors rich
        col = clamp(c, 0.0, 1.0);
    } else if (mChalk) {
        // Chalkboard: colored chalk. Chalk is grainy, so strokes have little gaps
        float cg = sv_noise(px / (1.1 * k)) * 0.6 + sv_noise(px / (3.4 * k) + 5.0) * 0.4;
        float grainA = smoothstep(0.28, 0.58, cg);
        vec3 chalk = mix(vec3(0.96, 0.96, 0.93), clamp(hue, 0.0, 1.0), 0.62 * colored);
        chalk = mix(chalk, vec3(1.0), 0.22);
        vec2 sr = vec2(px.x * 0.8 + px.y * 0.6, px.y * 0.8 - px.x * 0.6);
)SV"
    R"SV(        float strokes = smoothstep(0.42, 0.62, sv_noise(vec2(sr.x / (3.0 * k), sr.y / (26.0 * k))));
        float fillA = clamp(wm * 0.55 + shade * 0.3 + smoothstep(0.55, 0.95, lum) * 0.35, 0.0, 1.0) * (0.35 + 0.65 * strokes) * grainA;
        vec3 b = paper;
        b = mix(b, chalk * 0.82, fillA * 0.5);
        b = mix(b, chalk, ha * 0.35 * grainA);
        b += vec3(0.10, 0.11, 0.10) * wideEdge * (0.5 + 0.5 * cg);  // chalk dust around the lines
        b = mix(b, chalk, clamp(line * u_p0.w * (0.7 + 0.3 * strong) * grainA, 0.0, 1.0));
        col = b;
    } else if (mNeon) {
        // Neon: every line is a glowing tube in its own color, on black
        vec2 q = o * 7.0;
        float n00 = sv_l(uv + vec2(-q.x, -q.y), dark, gain);
        float n10 = sv_l(uv + vec2(0.0, -q.y), dark, gain);
        float n20 = sv_l(uv + vec2(q.x, -q.y), dark, gain);
        float n01 = sv_l(uv + vec2(-q.x, 0.0), dark, gain);
        float n21 = sv_l(uv + vec2(q.x, 0.0), dark, gain);
        float n02 = sv_l(uv + vec2(-q.x, q.y), dark, gain);
        float n12 = sv_l(uv + vec2(0.0, q.y), dark, gain);
        float n22 = sv_l(uv + vec2(q.x, q.y), dark, gain);
        float nx = (n20 + 2.0 * n21 + n22) - (n00 + 2.0 * n01 + n02);
        float ny = (n02 + 2.0 * n12 + n22) - (n00 + 2.0 * n10 + n20);
        float glowFar = smoothstep(lo * 0.8, hi, sqrt(nx * nx + ny * ny) * 0.25);
        vec3 tube = mix(vec3(1.0, 0.92, 0.97), clamp(hue, 0.0, 1.0), colored);
        float tav = (tube.r + tube.g + tube.b) / 3.0;
        tube = clamp((tube - tav) * 1.35 + tav, 0.0, 1.0);
        tube /= max(max(tube.r, tube.g), max(tube.b, 0.001));
        vec2 region = floor(px / (140.0 * k));
        float buzz = 0.93 + 0.07 * sin(u_time * 47.0 + sv_hash(region) * 6.28);
        buzz *= 1.0 - 0.6 * step(0.985, sv_hash(region + floor(u_time * 3.0) * 1.7));  // now and then a tube sputters
        vec3 n = paper + raw * 0.03;
        n += tube * glowFar * 0.28 * buzz;
        n += tube * wideEdge * 0.55 * buzz;
        n += mix(tube, vec3(1.0), 0.55 * strong) * line * 1.05 * buzz;
        col = n;
    } else if (mWater) {
        // Watercolor: wet paint that bleeds past the shapes and pools darker at its edges
        vec3 acc = vec3(0.0);
        for (int i = 0; i < 6; i++) {
            float a = float(i) * 1.0472 + sv_noise(px / (30.0 * k)) * 3.0;
            float rr = (5.0 + 9.0 * sv_noise(px / (22.0 * k) + float(i) * 3.7)) * k;
            acc += sv_lift(texture2D(u_tex, uv + vec2(cos(a), sin(a)) * rr / u_res).rgb, dark, gain);
        }
        acc = mix(acc / 6.0, cn, 0.3);
        float amx = max(acc.r, max(acc.g, acc.b));
        float amn = min(acc.r, min(acc.g, acc.b));
        float asat = (amx - amn) / max(amx, 0.001);
        vec3 paint = mix(acc, vec3(1.0), 0.22);
        float pav = (paint.r + paint.g + paint.b) / 3.0;
        paint = clamp((paint - pav) * 1.3 + pav, 0.0, 1.0);
        float dens = max(smoothstep(0.03, 0.2, asat) * (0.55 + 0.45 * smoothstep(0.1, 0.5, amx)), (1.0 - amx) * 0.4);
        dens *= 0.5 + 0.5 * smoothstep(0.02, 0.3, shade + busy);   // big flat areas get a lighter wash
        dens *= 0.85 + 0.3 * sv_noise(px / (2.2 * k));             // pigment granules
        dens *= 0.78 + 0.44 * sv_noise(px / (75.0 * k) + 9.0);     // blooms where it dried unevenly
        dens = clamp(dens * 0.85, 0.0, 1.0);
        vec3 w = mix(paper, paper * paint, dens);
        w *= 1.0 - (0.25 * wideEdge + 0.15 * line) * dens;         // paint pools darker at the edges
        w = mix(w, vec3(0.42, 0.42, 0.46), clamp(la, 0.0, 1.0) * 0.2);  // faint pencil underneath
        col = w;
    } else if (mPixel) {
        // Pixel: chunky pixels in the level's own colors, a few shades each, with retro dark outlines
        vec3 pc = texture2D(u_tex, uv).rgb;
        vec2 cellId = floor(px / pixSize);
        vec2 b1 = mod(cellId, 2.0);
        vec2 b2 = mod(floor(cellId / 2.0), 2.0);
        float bay = (4.0 * mod(2.0 * b1.x + 3.0 * b1.y, 4.0) + mod(2.0 * b2.x + 3.0 * b2.y, 4.0)) / 16.0 - 0.47;
        vec3 pq = floor(sqrt(pc) * 6.0 + 0.5 + bay * 0.9) / 6.0;
        pc = pq * pq;
        float darkerSide = 1.0 - smoothstep(-0.02, 0.04, dot(pc, vec3(0.299, 0.587, 0.114)) - st.r);
        pc = mix(pc, pc * 0.3, clamp(line * 0.75 * darkerSide, 0.0, 1.0));
        vec2 f = fract(px / pixSize);
        pc *= 0.9 + 0.1 * smoothstep(0.0, 0.12, min(min(f.x, f.y), min(1.0 - f.x, 1.0 - f.y)));
        col = clamp(pc, 0.0, 1.0);
    } else if (mManga) {
        // Manga: black ink on white paper, shading as printed dots (screentone)
        float tone = clamp(shade * 0.75 + wm * 0.35, 0.0, 0.9) * mix(0.65, 1.2, 1.0 - lum);
        tone = clamp(tone + ha * 0.25, 0.0, 0.95);
        vec2 hq = vec2(px.x + px.y, px.y - px.x) * 0.7071 / (6.5 * k);
        vec2 hf = fract(hq) - 0.5;
        float r = sqrt(tone / 3.14159);
        float aa = 0.9 / (6.5 * k);
        float ink = (1.0 - smoothstep(r - aa, r + aa, length(hf))) * step(0.04, tone);
        ink = max(ink, clamp(line * (0.92 + 0.08 * strong) * 1.15, 0.0, 1.0));
        if (u_click.w > 0.0 && u_click.z >= 0.0 && u_click.z < 0.4) {
            // speed lines behind you, right after you click
            float R = u_click.w;
            vec2 dc = px - u_click.xy;
            float behind = -dc.x;
            float start = floor((u_time - u_click.z) * 10.0);
            float row = floor(px.y / (3.2 * k));
            float lenR = R * (2.2 + 4.5 * sv_hash(vec2(row, start + 1.0)));
            float on = step(0.5, sv_hash(vec2(row, start)));
            float thin = 1.0 - smoothstep(0.35, 0.6, abs(fract(px.y / (3.2 * k)) - 0.5) * 2.0);
            float band = 1.0 - smoothstep(R * 1.0, R * 1.5, abs(dc.y));
            float along = smoothstep(R * 0.55, R * 0.8, behind) * (1.0 - smoothstep(lenR * 0.75, lenR, behind));
            float fade = 1.0 - smoothstep(0.12, 0.4, u_click.z);
            ink = max(ink, on * thin * band * along * fade);
        }
        col = mix(paper, vec3(0.06, 0.06, 0.07), clamp(ink, 0.0, 1.0));
    } else if (mGlitch) {
        // Glitch: color channels pulled apart, torn rows, a broken block, digital junk
        float split = (2.5 + 7.0 * step(0.75, sv_hash(vec2(gf, 11.1))) + 10.0 * gBlock) * k / u_res.x;
        vec3 g;
        g.r = texture2D(u_tex, uv + vec2(split, 0.0)).r;
        g.g = texture2D(u_tex, uv).g;
        g.b = texture2D(u_tex, uv - vec2(split, 0.0)).b;
        if (gInvert > 0.5) g = 1.0 - g;
        if (gBlock > 0.5) g = floor(g * 4.0 + 0.5) / 4.0;
        vec2 blk = floor(px / (10.0 * k));
        float junk = step(0.998, sv_hash(blk * vec2(1.731, 0.917) + gf * 3.17));
        g = mix(g, vec3(sv_hash(blk + 1.1), sv_hash(blk + 2.2), sv_hash(blk + 3.3)), junk);
        float ln = step(0.996, sv_hash(vec2(floor(px.y / (2.0 * k)) * 0.0731 + gf * 1.913, gf * 0.377 + 3.1)));
        g = mix(g, vec3(0.9, 0.95, 1.0), ln * 0.6);
        g *= 0.95 + 0.05 * mod(floor(px.y / k), 2.0);
        col = clamp(g, 0.0, 1.0);
    } else if (mSea) {
        // Underwater: turquoise water, brighter near the top, wobbly light ripples and sun beams
        vec3 w = texture2D(u_tex, uv).rgb;
        w = w * vec3(0.6, 0.92, 0.98) + vec3(0.02, 0.13, 0.15);
        w = mix(w, vec3(0.08, 0.58, 0.64), 0.10 + 0.08 * (1.0 - v_uv.y));
        w *= 0.82 + 0.28 * v_uv.y;
        vec2 cp = px / (58.0 * k);
        cp += (vec2(sv_noise(cp * 0.35 + u_time * 0.15), sv_noise(cp * 0.35 - u_time * 0.12 + 4.0)) - 0.5) * 1.3;
        vec2 cip = floor(cp);
        vec2 cfp = fract(cp);
        float cf1 = 9.0;
        float cf2 = 9.0;
        for (int j = -1; j <= 1; j++) {
            for (int i = -1; i <= 1; i++) {
                vec2 gq = vec2(float(i), float(j));
                vec2 pt = vec2(sv_hash(cip + gq), sv_hash(cip + gq + 31.7));
                pt = 0.5 + 0.42 * sin(u_time * 0.9 + 6.2831 * pt);
                float dd = length(gq + pt - cfp);
                if (dd < cf1) { cf2 = cf1; cf1 = dd; } else if (dd < cf2) { cf2 = dd; }
            }
        }
        float caust = 1.0 - smoothstep(0.0, 0.2, cf2 - cf1);
        caust *= caust;
        float patches = 0.35 + 0.65 * smoothstep(0.3, 0.7, sv_noise(px / (300.0 * k) + vec2(u_time * 0.04, 0.0)));
        w += vec3(0.5, 0.95, 0.88) * caust * 0.2 * patches * (0.35 + 0.65 * clamp(lum, 0.0, 1.0)) * (0.4 + 0.6 * v_uv.y);
        float beam = sv_noise(vec2((px.x + px.y * 0.35) / (170.0 * k) + u_time * 0.05, 0.5));
        w += vec3(0.45, 0.85, 0.8) * smoothstep(0.55, 0.85, beam) * 0.12 * v_uv.y;
        col = clamp(w, 0.0, 1.0);
    } else if (mMatrix) {
        // Matrix: the level made of green code, with code raining down
        vec2 cid = floor(px / mCell);
        vec2 lc = fract(px / mCell);
        float rows = u_res.y / mCell.y;
        float lvl = clamp(line * 1.05 + shade * 0.22 + wm * 0.08, 0.0, 1.0);
        float speed = 7.0 + 11.0 * sv_hash(vec2(cid.x, 3.1));
        float headRow = mod(u_time * speed + sv_hash(vec2(cid.x, 9.2)) * 200.0, rows + 28.0);
        float fromTop = floor((u_res.y - px.y) / mCell.y);
        float dist = headRow - fromTop;
        float trail = 10.0 + 14.0 * sv_hash(vec2(cid.x, 5.5));
        float rain = (dist >= 0.0 && dist < trail) ? 1.0 - dist / trail : 0.0;
        float head = (dist >= 0.0 && dist < 1.0) ? 1.0 : 0.0;
        float rate = sv_hash(cid + 0.7) > 0.8 ? 6.0 : 0.6;
        float gid = floor(sv_hash(cid) * 50.0 + u_time * rate * (0.5 + sv_hash(cid + 1.9)));
        vec2 gq = vec2((lc.x - 0.12) / 0.76 * 5.0, (lc.y - 0.08) / 0.84 * 7.0);
        vec2 gp = floor(gq);
        float inside = step(0.0, gp.x) * step(gp.x, 4.0) * step(0.0, gp.y) * step(gp.y, 6.0);
        float gxm = sv_hash(vec2(gid, 4.4)) > 0.5 ? min(gp.x, 4.0 - gp.x) : gp.x;
        float bit = step(0.56, sv_hash(vec2(gid * 1.37 + gxm, gp.y * 3.1 + gid)));
        vec2 sub = fract(gq);
        float dotShape = (1.0 - smoothstep(0.38, 0.5, abs(sub.x - 0.5))) * (1.0 - smoothstep(0.38, 0.5, abs(sub.y - 0.5)));
        float glyph = bit * inside * dotShape;
        float bright = clamp(pow(lvl, 1.3) * 1.05 + rain * 0.38, 0.0, 1.0);
        vec3 green = vec3(0.16, 1.0, 0.36);
        vec3 mtx = paper + green * 0.03 * lvl;
        mtx += mix(green, vec3(0.85, 1.0, 0.9), max(head * 0.8, lvl * strong * 0.5)) * glyph * bright;
        col = mtx;
    } else if (mRift) {
        // Dimension Rift: the level breaks into floating shards over a glowing cosmic void.
        // Shards are small near the middle (where it broke) and big toward the edges.
        vec2 cc2 = (px - u_res * 0.5) / u_res.y;
        float rad = length(cc2);
        vec2 rp = cc2 * (4.4 / (0.4 + rad));
        vec2 ip = floor(rp);
        vec2 fp = fract(rp);
        float f1 = 9.0;
        float f2 = 9.0;
        vec2 id1 = vec2(0.0);
        for (int j = -1; j <= 1; j++) {
            for (int i = -1; i <= 1; i++) {
                vec2 gq = vec2(float(i), float(j));
                vec2 pt = vec2(sv_hash(ip + gq), sv_hash(ip + gq + 17.3));
                pt = 0.5 + 0.38 * sin(u_time * 0.35 + 6.2831 * pt);
                float dd = length(gq + pt - fp);
                if (dd < f1) {
                    f2 = f1;
                    f1 = dd;
                    id1 = ip + gq;
                } else if (dd < f2) {
                    f2 = dd;
                }
            }
        }
        float pxPerUnit = u_res.y * (0.4 + rad) * (0.4 + rad) / (4.4 * 0.4);
        float border = (f2 - f1) * 0.5 * pxPerUnit;  // about how far (px) to the nearest crack
        float sh = sv_hash(id1 + 3.7);
        float gone = step(mix(0.5, 0.93, smoothstep(0.04, 0.5, rad)), sh);  // missing shards: a hole into the void, mostly in the middle
        float swirl = atan(cc2.y, cc2.x) + rad * 3.0 - u_time * 0.12;
        vec2 sp2 = vec2(cos(swirl), sin(swirl)) * rad * 3.0;
        float neb = sv_noise(sp2 * 2.2 + 3.0) * 0.6 + sv_noise(sp2 * 5.0 - u_time * 0.05) * 0.4;
)SV"
    R"SV(        vec3 voidCol = mix(vec3(0.02, 0.0, 0.06), vec3(0.42, 0.08, 0.6), smoothstep(0.35, 0.8, neb));
        voidCol = mix(voidCol, vec3(0.1, 0.55, 0.9), smoothstep(0.6, 0.95, sv_noise(sp2 * 3.1 + 7.0)) * 0.6);
        voidCol += vec3(1.0, 0.75, 1.0) * exp(-rad * rad * 18.0) * (0.55 + 0.2 * sin(u_time * 2.0));  // the heart of the rift
        vec2 sc2 = floor(px / (3.0 * k));
        voidCol += vec3(step(0.9965, sv_hash(sc2)) * (0.5 + 0.5 * sin(u_time * 4.0 + sv_hash(sc2 + 2.0) * 30.0)));
        // you can still see the level's outlines through the holes, so nothing is hidden while you play
        voidCol += texture2D(u_tex, v_uv).rgb * 0.14;
        voidCol = mix(voidCol, vec3(0.85, 0.72, 1.0), clamp(line * (0.25 + 0.6 * strong) * (1.0 - 0.6 * smoothstep(0.03, 0.12, busy)), 0.0, 1.0));
        vec2 outward = cc2 / max(rad, 0.001);
        vec2 sOff = (vec2(sv_hash(id1 + 5.1), sv_hash(id1 + 8.3)) - 0.5) * 10.0 * k
                  - outward * (1.0 - smoothstep(0.0, 0.75, rad)) * 26.0 * k  // blasted outward
                  + vec2(sin(u_time * 0.8 + sh * 6.28), cos(u_time * 0.7 + sh * 4.0)) * 3.0 * k;
        vec3 shard = texture2D(u_tex, v_uv + sOff / u_res).rgb * vec3(0.9, 0.85, 1.05) * (0.85 + 0.25 * sh);
        shard *= 0.7 + 0.3 * smoothstep(0.0, 0.5, rad);                       // in the rift's shadow near the middle
        shard += vec3(0.6, 0.3, 0.95) * exp(-rad * rad * 9.0) * 0.28;           // its light spilling onto the shards
        shard += vec3(0.55, 0.3, 0.9) * (1.0 - smoothstep(0.0, 10.0 * k, border)) * 0.35;  // glassy edge light
        vec3 rr = mix(shard, voidCol, gone);
        float pulse = 0.6 + 0.4 * sv_noise(px / (40.0 * k) + vec2(u_time * 1.4, -u_time));
        vec3 energy = mix(vec3(0.95, 0.25, 1.0), vec3(0.25, 0.95, 1.0), sv_noise(px / (180.0 * k) + u_time * 0.2));
        float crackLine = 1.0 - smoothstep(0.8 * k, 2.6 * k, border);
        pulse *= 0.75 + 0.5 * exp(-rad * rad * 6.0);  // more energy near the middle
        rr += energy * exp(-border / (11.0 * k)) * 0.55 * pulse;
        rr = mix(rr, mix(energy, vec3(1.0), 0.5), crackLine * pulse);
        col = clamp(rr, 0.0, 1.0);
    }

    // 9a. chalk dust: the player poofs into a little cloud
    if (u_poof.w >= 0.0 && u_poof.w < 0.95) {
        float t = u_poof.w;
        float R = u_poof.z;
        vec2 q = px - u_poof.xy;
        if (dot(q, q) < 10.0 * R * R) {
            float fade = 1.0 - smoothstep(0.3, 0.9, t);
            float grow = 1.0 - exp(-7.0 * t);
            float cloud = 1.0 - smoothstep(R * 0.42 * (0.6 + grow), R * 0.58 * (0.6 + grow), length(q - vec2(0.0, R * 0.3 * t)));
            for (int i = 0; i < 9; i++) {
                float fi = float(i);
                float ang = fi * 0.6981317 + 0.35 * sin(fi * 3.1);
                float spd = 0.7 + 0.5 * sv_hash(vec2(fi, 4.0));
                vec2 c = vec2(cos(ang), sin(ang)) * R * 1.05 * spd * grow + vec2(0.0, R * 0.35 * t);
                float rr = R * (0.30 + 0.14 * sv_hash(vec2(fi, 9.0))) * (0.7 + 0.9 * grow);
                cloud = max(cloud, 1.0 - smoothstep(rr * 0.75, rr, length(q - c)));
            }
            float powder = cloud * (0.62 + 0.38 * tooth) * (0.85 + 0.15 * sv_noise(px / (5.0 * k))) * fade;
            col = mix(col, vec3(0.99, 0.985, 0.975), powder * 0.88);
            float rim = 1.0 - smoothstep(0.12, 0.38, abs(cloud - 0.5));
            col = mix(col, u_ink * 0.85 + 0.12, rim * fade * 0.6);
            for (int i = 0; i < 14; i++) {
                float fi = float(i);
                float ang = sv_hash(vec2(fi, 1.7)) * 6.2831853;
                float spd = 1.3 + 1.2 * sv_hash(vec2(fi, 2.9));
                vec2 c = vec2(cos(ang), sin(ang)) * R * spd * (1.0 - exp(-5.0 * t)) - vec2(0.0, R * 0.6 * t * t);
                float sr = R * 0.065 * (1.0 - 0.55 * t);
                float sp = 1.0 - smoothstep(sr * 0.55, sr, length(q - c));
                vec3 scol = mix(vec3(0.62, 0.62, 0.66), u_poofCol, step(0.45, sv_hash(vec2(fi, 5.3))));
                col = mix(col, scol, sp * fade);
            }
        }
    }

    // 9b. eraser: wipe the drawing (and the dust) where you died
    if (u_eraser.w > 0.001) {
        float R = u_erase.z;
        vec2 r = sv_rot(px - u_erase.xy, -0.61);
        float d = length(r / vec2(1.35, 0.8)) + (sv_noise(px / (9.0 * k)) - 0.5) * 0.35 * R;
        float reach = R * u_erase.w;
        float m = 1.0 - smoothstep(reach * 0.8, reach * 0.8 + 0.25 * R, d);
        float streak = sv_noise(vec2(r.x / (30.0 * k), r.y / (3.0 * k)));
        vec3 rubbed = paper * (0.985 - 0.06 * streak * smoothstep(0.3, 1.0, d / R));
        col = mix(col, rubbed, m * u_eraser.w * 0.92);
        // a few eraser crumbs around it
        vec2 cell = floor(px / (7.0 * k));
        vec2 cc = (cell + 0.5 + (vec2(sv_hash(cell + 1.3), sv_hash(cell + 7.1)) - 0.5) * 0.6) * 7.0 * k;
        float crumb = (1.0 - smoothstep(0.9 * k, 2.0 * k, length(px - cc))) * step(0.965, sv_hash(cell + 3.7));
        float band = smoothstep(0.75 * R, 0.95 * R, d) * (1.0 - smoothstep(1.15 * R, 1.6 * R, d));
        col = mix(col, vec3(0.86, 0.64, 0.68), crumb * band * u_eraser.w * 0.9);
    }
    if (u_eraser.z > 0.001) {
        float R = u_erase.z;
        vec2 r = sv_rot(px - u_eraser.xy, -0.61);
        vec2 b = vec2(0.62 * R, 0.26 * R);
        float sh = sv_box(r - sv_rot(vec2(5.0 * k, -6.0 * k), -0.61), b, 0.08 * R);
        col = mix(col, col * 0.72, (1.0 - smoothstep(-3.0 * k, 6.0 * k, sh)) * 0.6 * u_eraser.z);
        float db = sv_box(r, b, 0.08 * R);
        vec3 pink = vec3(0.97, 0.62, 0.68) * (0.92 + 0.08 * smoothstep(-b.y, b.y, r.y));
        vec3 sleeve = vec3(0.30, 0.50, 0.84) * (0.9 + 0.1 * smoothstep(-b.y, b.y, r.y));
        float stripe = step(0.20 * R, r.x) * step(r.x, 0.28 * R);
        vec3 er = r.x > 0.02 * R ? mix(sleeve, vec3(0.97, 0.96, 0.93), stripe) : pink;
        float inside = 1.0 - smoothstep(-1.0, 1.0, db);
        col = mix(col, er, inside * u_eraser.z);
        float edge = 1.0 - smoothstep(1.2 * k, 2.6 * k, abs(db));
        float seam = (1.0 - smoothstep(1.0 * k, 2.2 * k, abs(r.x - 0.02 * R))) * inside;
        col = mix(col, u_ink, max(edge, seam) * 0.9 * u_eraser.z);
    }

    // 10. a steady dark outline around the player so you never lose it (the player itself is drawn on top after)
    if (u_hasOver > 0.5 && st.a > 0.002 && (M < 3.5 || mChalk || mNeon || mWater || mManga)) {
        float pin = texture2D(u_over, v_uv).a;
        float ring = 0.0;
        for (int i = 0; i < 8; i++) {
            float ang = float(i) * 0.7853982;
            vec2 dir = vec2(cos(ang), sin(ang)) / u_res;
            ring = max(ring, texture2D(u_over, v_uv + dir * (2.2 * k)).a);
            ring = max(ring, texture2D(u_over, v_uv + dir * (4.2 * k)).a);
        }
        float outline = clamp((ring - pin) * 1.4, 0.0, 1.0);
        col = mix(col, u_ink * 0.55, outline * 0.92);
    }

    // 11. gold star sticker when you beat the level
    if (u_star.w > 0.5) {
        float R = u_star.z;
        float sc = u_star2.y;
        vec2 q = sv_rot(px - u_star.xy, -u_star2.x) / sc;
        vec2 qs = sv_rot(px - u_star.xy - vec2(8.0 * k, -10.0 * k), -u_star2.x) / sc;
        float ds = (sv_star(qs, R, 0.5) - 0.1 * R) * sc;
        col = mix(col, col * 0.62, (1.0 - smoothstep(-4.0 * k, 12.0 * k, ds)) * 0.55);
        float d = (sv_star(q, R, 0.5) - 0.1 * R) * sc;
        float inS = 1.0 - smoothstep(-1.0, 1.0, d);
        float inG = 1.0 - smoothstep(-1.0, 1.0, d + 9.0 * k);
        vec3 gold = mix(vec3(1.0, 0.84, 0.28), vec3(0.93, 0.58, 0.08), clamp(0.5 - q.y / (2.2 * R), 0.0, 1.0));
        gold += vec3(0.35, 0.3, 0.2) * (1.0 - smoothstep(0.0, 0.32 * R, length(q - vec2(-0.25 * R, 0.3 * R))));
        gold *= 0.94 + 0.06 * tooth;
        vec3 stk = mix(vec3(0.99, 0.985, 0.97), gold, inG);
        // a little face
        float eyes = 1.0 - smoothstep(0.055 * R, 0.07 * R, min(length(q - vec2(-0.17 * R, 0.08 * R)), length(q - vec2(0.17 * R, 0.08 * R))));
        float sm = abs(length(q - vec2(0.0, 0.1 * R)) - 0.3 * R);
        float smile = (1.0 - smoothstep(0.025 * R, 0.04 * R, sm)) * step(q.y, -0.08 * R) * step(abs(q.x), 0.2 * R);
        stk = mix(stk, u_ink, max(eyes, smile) * inG);
        stk = mix(stk, vec3(1.0, 0.55, 0.55), (1.0 - smoothstep(0.03 * R, 0.07 * R, min(length(q - vec2(-0.3 * R, -0.05 * R)), length(q - vec2(0.3 * R, -0.05 * R))))) * 0.5 * inG);
        col = mix(col, stk, inS);
        float edge = 1.0 - smoothstep(1.0 * k, 2.4 * k, abs(d));
        col = mix(col, u_ink, edge * 0.85);
        // little "slap!" lines around it
        if (u_star2.z > 0.01) {
            vec2 o2 = px - u_star.xy;
            float dist = length(o2) / (R * sc);
            float ang = atan(o2.y, o2.x) * 1.2732395 + 0.5;
            float ray = 1.0 - smoothstep(0.0, 0.07, abs(fract(ang) - 0.5));
            float inR = smoothstep(1.15, 1.25, dist) * (1.0 - smoothstep(1.55 + 0.4 * (1.0 - u_star2.z), 1.65 + 0.4 * (1.0 - u_star2.z), dist));
            col = mix(col, u_ink, ray * inR * u_star2.z);
        }
    }

    // 12. the finishing touches of the other looks
    if (mStatic) {
        // Static: snowy fuzz, scanlines, a rolling bar, flicker and dark corners
        vec2 gc = vec2(floor(px.x / (2.4 * k)), floor(px.y / (1.3 * k)));
        float n = sv_hash(gc + vec2(tvFrame * 13.7, tvFrame * 3.1));
        float rowN = sv_hash(vec2(gc.y, tvFrame * 7.3));  // snow comes in sideways streaks
        n = mix(n, rowN, 0.35);
        float burst = step(0.94, sv_hash(vec2(tvFrame, 3.3)));
        col += vec3(n - 0.5) * (0.30 + 0.30 * burst);
        col *= 0.70 + 0.30 * sqrt(abs(sin(px.y * 3.14159 / (3.0 * k))));
        float roll = fract(v_uv.y + u_time * 0.11);
        col += vec3(0.08) * exp(-(roll - 0.5) * (roll - 0.5) * 70.0);
        col *= 0.92 + 0.08 * sv_hash(vec2(tvFrame, 9.1));
        vec2 vq = (v_uv - 0.5) * vec2(1.0, 1.25);
        col *= 1.0 - 0.75 * pow(dot(vq, vq) * 2.0, 1.6) * 0.5;
        float gray = dot(col, vec3(0.333));
        col = vec3(gray) * vec3(0.95, 1.0, 1.04);
        // the curved glass ends in a dark plastic frame with round corners
        float glass = sv_box(crt, vec2(1.0, 1.0), 0.12);
        float inGlass = 1.0 - smoothstep(-0.012, 0.004, glass);
        col = mix(vec3(0.045, 0.045, 0.05), col, inGlass);
    } else if (mMetal) {
        // Metallic: a gentle darkening toward the corners
        vec2 vq = v_uv - 0.5;
        col *= 1.0 - 0.35 * dot(vq, vq);
    } else if (mHell) {
        // Hell: embers floating up, a red glow at the edges and a flickering light
        vec2 ep = px / (46.0 * k);
        ep.y -= u_time * 2.3;
        ep.x += sin(ep.y * 0.9 + u_time) * 0.3;
        vec2 ec = floor(ep);
        vec2 ef = fract(ep) - 0.5;
        float eh = sv_hash(ec);
        vec2 eo = (vec2(sv_hash(ec + 1.7), sv_hash(ec + 4.1)) - 0.5) * 0.6;
        float ember = (1.0 - smoothstep(0.035, 0.10, length(ef - eo))) * step(0.80, eh) * (0.55 + 0.45 * sin(u_time * 9.0 + eh * 40.0));
        col += vec3(1.0, 0.55, 0.15) * ember;
        vec2 vq = (v_uv - 0.5) * vec2(1.0, 1.2);
        float vig = clamp(dot(vq, vq) * 1.9, 0.0, 1.0);
        col = mix(col, vec3(0.28, 0.01, 0.0), vig * 0.55);
        col *= 0.93 + 0.07 * sv_noise(vec2(u_time * 6.0, 1.0));
    } else if (mRay) {
        vec2 vq = (v_uv - 0.5) * vec2(1.0, 1.2);
        col *= 1.0 - 0.5 * dot(vq, vq);
    }

    if (mChalk || mManga) {
        vec2 e = min(px, u_res - px);
        float dE = min(e.x, e.y);
        if (mChalk) {
            // a wooden frame around the board
            float fw = 18.0 * k;
            if (dE < fw) {
                vec2 wq = e.x < e.y ? vec2(px.y / (90.0 * k), px.x / (3.0 * k)) : vec2(px.x / (90.0 * k), px.y / (3.0 * k));
                col = vec3(0.47, 0.30, 0.16) * (0.78 + 0.3 * sv_noise(wq)) * (0.78 + 0.22 * smoothstep(0.0, fw, dE));
            } else {
)SV"
    R"SV(                col *= 1.0 - 0.4 * (1.0 - smoothstep(fw, fw + 7.0 * k, dE));  // its shadow on the board
            }
        } else {
            // a comic panel: white gutter, then a thick black border
            float gut = 16.0 * k;
            col = mix(col, vec3(0.975, 0.97, 0.955), 1.0 - smoothstep(gut - 3.5 * k, gut - 2.5 * k, dE));
            col = mix(col, vec3(0.05), 1.0 - smoothstep(2.6 * k, 3.6 * k, abs(dE - gut)));
        }
    } else if (mSea || mRift || mMatrix) {
        vec2 vq = (v_uv - 0.5) * vec2(1.0, 1.2);
        col *= 1.0 - (mRift ? 0.6 : 0.45) * dot(vq, vq);
    }

    col *= 1.0 + 0.07 * u_beat;  // Beat drawing: a small flash on the beat
    gl_FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)SV";

inline constexpr char const* kFgFill =
    R"SV(float sv_hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float sv_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = sv_hash(i);
    float b = sv_hash(i + vec2(1.0, 0.0));
    float c = sv_hash(i + vec2(0.0, 1.0));
    float d = sv_hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
// 1 below lo, 0 above hi (lo < hi; GLSL smoothstep with reversed edges is undefined)
float sv_down(float lo, float hi, float x) { return 1.0 - smoothstep(lo, hi, x); }

// rounded box and 5-point star shapes (distance < 0 = inside)
float sv_box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
float sv_star(vec2 p, float r, float rf) {
    vec2 k1 = vec2(0.809016994375, -0.587785252292);
    vec2 k2 = vec2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0 * max(dot(k1, p), 0.0) * k1;
    p -= 2.0 * max(dot(k2, p), 0.0) * k2;
    p.x = abs(p.x);
    p.y -= r;
    vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}
vec2 sv_rot(vec2 p, float a) {
    float c = cos(a);
    float s = sin(a);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}
// Frame Gaps: fill shapes with one flat color (the band / trail masks).
varying vec2 v_uv;
uniform vec4 u_col;
void main() {
    gl_FragColor = u_col;
}
)SV";

inline constexpr char const* kFgBlur =
    R"SV(float sv_hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float sv_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = sv_hash(i);
    float b = sv_hash(i + vec2(1.0, 0.0));
    float c = sv_hash(i + vec2(0.0, 1.0));
    float d = sv_hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
// 1 below lo, 0 above hi (lo < hi; GLSL smoothstep with reversed edges is undefined)
float sv_down(float lo, float hi, float x) { return 1.0 - smoothstep(lo, hi, x); }

// rounded box and 5-point star shapes (distance < 0 = inside)
float sv_box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
float sv_star(vec2 p, float r, float rf) {
    vec2 k1 = vec2(0.809016994375, -0.587785252292);
    vec2 k2 = vec2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0 * max(dot(k1, p), 0.0) * k1;
    p -= 2.0 * max(dot(k2, p), 0.0) * k2;
    p.x = abs(p.x);
    p.y -= r;
    vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}
vec2 sv_rot(vec2 p, float a) {
    float c = cos(a);
    float s = sin(a);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}
// Frame Gaps: soft blur of the band / trail masks (one direction at a time).
// The blur turns the hard edges into a smooth ramp, so the outlines come out smooth.
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_dir;     // half a "sigma" step in uv, along x or y
void main() {
    vec4 c = texture2D(u_tex, v_uv);
    float wsum = 1.0;
    for (int i = 1; i <= 6; i++) {
        float fi = float(i);
        float w = exp(-0.125 * fi * fi);
        c += (texture2D(u_tex, v_uv + u_dir * fi) + texture2D(u_tex, v_uv - u_dir * fi)) * w;
        wsum += 2.0 * w;
    }
    gl_FragColor = c / wsum;
}
)SV";

inline constexpr char const* kFrameGap =
    R"SV(float sv_hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float sv_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = sv_hash(i);
    float b = sv_hash(i + vec2(1.0, 0.0));
    float c = sv_hash(i + vec2(0.0, 1.0));
    float d = sv_hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
// 1 below lo, 0 above hi (lo < hi; GLSL smoothstep with reversed edges is undefined)
float sv_down(float lo, float hi, float x) { return 1.0 - smoothstep(lo, hi, x); }

// rounded box and 5-point star shapes (distance < 0 = inside)
float sv_box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
float sv_star(vec2 p, float r, float rf) {
    vec2 k1 = vec2(0.809016994375, -0.587785252292);
    vec2 k2 = vec2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0 * max(dot(k1, p), 0.0) * k1;
    p -= 2.0 * max(dot(k2, p), 0.0) * k2;
    p.x = abs(p.x);
    p.y -= r;
    vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}
vec2 sv_rot(vec2 p, float a) {
    float c = cos(a);
    float s = sin(a);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}
// Frame Gaps look: the level washed red, the frame gap green, your path blue.
varying vec2 v_uv;
uniform sampler2D u_tex;    // the game's frame
uniform sampler2D u_stats;  // small blurred picture: r = how bright around here
uniform sampler2D u_over;   // the player(s) drawn alone (hidden: the blue square stands in)
uniform sampler2D u_mask;   // blurred masks: r = frame gap band, g = your path
uniform float u_hasOver;
uniform float u_sig;        // how much the masks were blurred (pixels)
uniform vec3 u_w;           // light green edge width, dark edge width, path outline width (pixels)

float fg_luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// blurred mask value -> how far inside the shape this pixel is (pixels, < 0 = outside)
float fg_dist(float b) {
    b = clamp(b, 0.002, 0.998);
    return u_sig * log(b / (1.0 - b)) / 1.702;
}
// 0..1: is d inside [a, b] (soft by one pixel)
float fg_band(float d, float a, float b) {
    return smoothstep(a - 0.6, a + 0.6, d) * (1.0 - smoothstep(b - 0.6, b + 0.6, d));
}

void main() {
    vec3 c = texture2D(u_tex, v_uv).rgb;
    float L = fg_luma(c);
    float M = texture2D(u_stats, v_uv).r;
    // the icon (and its ship / UFO) disappears: the blue square marks the player instead
    float pa = texture2D(u_over, v_uv).a * u_hasOver;
    L = mix(L, M, pa);
    float detail = abs(L - M) * (1.0 - pa);

    // red: dark parts dark red, light parts light red
    vec3 redDark = vec3(179.0, 32.0, 45.0) / 255.0;
    vec3 redLight = vec3(216.0, 68.0, 80.0) / 255.0;
    float t = smoothstep(0.10, 0.40, L);
    vec3 col = mix(redDark, redLight, t);
    col = mix(col, vec3(226.0, 80.0, 92.0) / 255.0, smoothstep(0.12, 0.35, L - M) * 0.35);

    // green: the frame gap (details show through a little darker)
    vec3 green = vec3(133.0, 207.0, 137.0) / 255.0;
    vec3 greenDark = vec3(94.0, 168.0, 98.0) / 255.0;
    vec3 gcol = mix(green, greenDark, smoothstep(0.06, 0.26, detail) * 0.7);

    // blue: your path (details barely show)
    vec3 blue = vec3(63.0, 173.0, 239.0) / 255.0;
    vec3 blueDark = vec3(50.0, 150.0, 214.0) / 255.0;
    vec3 bcol = mix(blue, blueDark, smoothstep(0.08, 0.3, detail) * 0.3);

    vec2 m = texture2D(u_mask, v_uv).rg;
    float dg = fg_dist(m.r);
    float db = fg_dist(m.g);

    // frame gap: fill, then a thin dark line outside and a light green line inside its edge
    col = mix(col, gcol, smoothstep(-0.5, 0.5, dg));
    col = mix(col, vec3(24.0, 62.0, 20.0) / 255.0, fg_band(dg, -u_w.y, 0.0) * 0.9);
    col = mix(col, vec3(182.0, 247.0, 186.0) / 255.0, fg_band(dg, 0.0, u_w.x));

    // your path on top, with a navy outline
    col = mix(col, bcol, smoothstep(-0.5, 0.5, db));
    col = mix(col, vec3(0.0, 71.0, 119.0) / 255.0, fg_band(db, -u_w.z, u_w.z) * 0.95);

    gl_FragColor = vec4(col, 1.0);
}
)SV";

}  // namespace vision::shaders
