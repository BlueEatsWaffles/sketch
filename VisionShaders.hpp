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
// Pass 1: one small pixel per block of the screen: how bright, how busy.
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_px;      // one screen pixel in uv
uniform float u_block;  // block size in screen pixels
void main() {
    float s = 0.0;
    float s2 = 0.0;
    float sq = 0.0;
    float q = u_block * 0.25;
    for (int j = 0; j < 4; j++) {
        for (int i = 0; i < 4; i++) {
            vec2 o = (vec2(float(i), float(j)) - 1.5) * q;
            vec3 c = texture2D(u_tex, v_uv + o * u_px).rgb;
            float l = dot(c, vec3(0.299, 0.587, 0.114));
            s += l;
            s2 += l * l;
            sq += sqrt(l);
        }
    }
    s /= 16.0;
    s2 /= 16.0;
    sq /= 16.0;
    float sd = sqrt(max(s2 - s * s, 0.0));
    gl_FragColor = vec4(s, clamp(sd * 2.0, 0.0, 1.0), sq, 1.0);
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

vec3 sv_lift(vec3 c, float dark, float gain) {
    return clamp(mix(c, sqrt(c), dark) * gain, 0.0, 1.0);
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
    float wm = u_p1.y * sat * smoothstep(0.12, 0.45, mx) * (0.45 + 0.55 * smoothstep(0.08, 0.5, mo));
    wm *= 0.62 + 0.38 * smoothstep(0.015, 0.09, busy + line * 0.1);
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

    gl_FragColor = vec4(col, 1.0);
}
)SV";

}  // namespace vision::shaders
