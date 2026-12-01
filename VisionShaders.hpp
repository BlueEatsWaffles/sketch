#pragma once
// Sketch Vision shaders (GLSL 1.10). Made from vision/glsl/*.glsl - tested with desktop OpenGL.

namespace vision::shaders {

inline constexpr char const* kVert = R"SV(attribute vec2 a_position;
attribute vec2 a_texCoord;
varying vec2 v_uv;
void main() {
    v_uv = a_texCoord;
    gl_Position = vec4(a_position, 0.0, 1.0);
}
)SV";

inline constexpr char const* kStats = R"SV(float sv_hash(vec2 p) {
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

inline constexpr char const* kBlur = R"SV(float sv_hash(vec2 p) {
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

inline constexpr char const* kSketch = R"SV(float sv_hash(vec2 p) {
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

vec3 sv_lift(vec3 c, float dark, float gain) {
    return clamp(mix(c, sqrt(c), dark) * gain, 0.0, 1.0);
}

float sv_l(vec2 p, float dark, float gain) {
    return dot(sv_lift(texture2D(u_tex, p).rgb, dark, gain), vec3(0.299, 0.587, 0.114));
}

void main() {
    float k = u_k;
    vec2 px = v_uv * u_res;

    // 1. wobble: nudge where we read the screen along a smooth noise field
    vec2 cell = px / (70.0 * k) + vec2(u_seed * 17.31, u_seed * 9.73);
    vec2 d = vec2(sv_noise(cell), sv_noise(cell + vec2(31.7, 12.9))) - 0.5;
    vec2 uv = v_uv + d * (5.2 * k) / u_res;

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
    if (u_hasOver > 0.5 && st.a > 0.002) {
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

    gl_FragColor = vec4(col, 1.0);
}
)SV";

}  // namespace vision::shaders
