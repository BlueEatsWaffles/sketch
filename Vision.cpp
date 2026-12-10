#include "Vision.hpp"
#include "Beat.hpp"
#include "Clips.hpp"
#include "Config.hpp"
#include "FrameGaps.hpp"
#include "Unlock.hpp"
#include "Visuals.hpp"
#include "Util.hpp"
#include "VisionShaders.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/CCDrawNode.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace vision {
namespace {

// p0: line radius, low, high, alpha   p1: hue in lines, color wash, hatching, grain
struct Style {
    float p0[4];
    float p1[4];
    float ink[3];
    float crayon;
    float mode = 0.f;  // 0 notebook, 1 Static, 2 Metallic, 3 Hell, 4 Ray, 5 Chalkboard, 6 Neon, 7 Watercolor,
                       // 8 Pixel, 9 Manga, 10 Glitch, 11 Underwater, 12 Matrix, 13 Dimension Rift
};
constexpr int kStyleCount = 16;
constexpr int kRiftStyle = 15;  // Dimension Rift: only with a code (unlock::rift)
constexpr Style kStyles[kStyleCount] = {
    // Pencil: soft gray lines, colored-pencil colors
    {{1.2f, 0.06f, 0.22f, 0.88f}, {0.45f, 0.78f, 0.55f, 0.45f}, {48 / 255.f, 48 / 255.f, 56 / 255.f}, 0.f},
    // Pen: clean dark ink, light colors, more hatching
    {{1.0f, 0.07f, 0.20f, 0.95f}, {0.22f, 0.60f, 0.70f, 0.08f}, {24 / 255.f, 26 / 255.f, 40 / 255.f}, 0.f},
    // Crayon: thick waxy lines, bright streaky colors
    {{2.0f, 0.05f, 0.20f, 0.90f}, {0.90f, 1.15f, 0.35f, 0.75f}, {60 / 255.f, 50 / 255.f, 50 / 255.f}, 1.f},
    // Static: an old black-and-white TV, fuzz and all
    {{1.1f, 0.06f, 0.22f, 0.95f}, {0.0f, 0.0f, 0.25f, 0.30f}, {235 / 255.f, 235 / 255.f, 235 / 255.f}, 0.f, 1.f},
    // Metallic: shapes stamped into brushed steel
    {{1.2f, 0.06f, 0.22f, 0.85f}, {0.20f, 0.55f, 0.40f, 0.20f}, {30 / 255.f, 32 / 255.f, 38 / 255.f}, 0.f, 2.f},
    // Hell: charred ground, lines glowing like hot coals, embers
    {{1.4f, 0.05f, 0.20f, 1.00f}, {0.0f, 0.90f, 0.50f, 0.20f}, {255 / 255.f, 110 / 255.f, 30 / 255.f}, 0.f, 3.f},
    // Ray: the real picture with RTX-style light: rays, soft shadows, reflections, bounce light, glow (heavy!)
    {{1.8f, 0.06f, 0.22f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {30 / 255.f, 30 / 255.f, 30 / 255.f}, 0.f, 4.f},
    // Chalkboard: colored chalk on a green board in a wooden frame
    {{1.4f, 0.06f, 0.22f, 0.95f}, {0.0f, 0.0f, 0.50f, 0.40f}, {240 / 255.f, 240 / 255.f, 235 / 255.f}, 0.f, 5.f},
    // Neon: glowing tubes in the level's own colors, on black
    {{1.2f, 0.06f, 0.22f, 1.00f}, {0.0f, 0.0f, 0.0f, 0.0f}, {235 / 255.f, 230 / 255.f, 255 / 255.f}, 0.f, 6.f},
    // Watercolor: wet paint bleeding on white art paper
    {{1.2f, 0.06f, 0.22f, 0.80f}, {0.30f, 0.0f, 0.0f, 0.30f}, {90 / 255.f, 90 / 255.f, 100 / 255.f}, 0.f, 7.f},
    // Pixel: chunky retro pixels in the level's colors
    {{6.0f, 0.08f, 0.25f, 1.00f}, {0.0f, 0.0f, 0.0f, 0.0f}, {20 / 255.f, 20 / 255.f, 20 / 255.f}, 0.f, 8.f},
    // Manga: black and white, halftone dots, speed lines when you click, panel border
    {{1.3f, 0.06f, 0.20f, 1.00f}, {0.0f, 0.0f, 0.45f, 0.0f}, {15 / 255.f, 15 / 255.f, 18 / 255.f}, 0.f, 9.f},
    // Glitch: a broken screen, all the time
    {{1.0f, 0.06f, 0.22f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {30 / 255.f, 30 / 255.f, 30 / 255.f}, 0.f, 10.f},
    // Underwater: tropical water, light ripples, wavy screen
    {{1.0f, 0.06f, 0.22f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {20 / 255.f, 60 / 255.f, 70 / 255.f}, 0.f, 11.f},
    // Matrix: the level made of falling green code
    {{4.0f, 0.11f, 0.32f, 1.00f}, {0.0f, 0.0f, 0.0f, 0.0f}, {60 / 255.f, 255 / 255.f, 110 / 255.f}, 0.f, 12.f},
    // Dimension Rift: the level shatters over a glowing void (special: code only)
    {{1.0f, 0.06f, 0.22f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {220 / 255.f, 120 / 255.f, 255 / 255.f}, 0.f, 13.f},
};

enum StatsU { S_TEX, S_PX, S_BLOCK, S_OVER, S_HASOVER };
enum BlurU { B_TEX, B_DIR };
enum SketchU {
    K_TEX, K_STATS, K_RES, K_K, K_SEED, K_P0, K_P1, K_INK, K_CRAYON, K_OVER, K_HASOVER,
    K_ERASE, K_ERASER, K_STAR, K_STAR2, K_POOF, K_POOFCOL, K_MODE, K_TIME, K_CLICK, K_BEAT, K_COUNT
};

enum FillU { F_COL };
enum FgBlurU { FB_TEX, FB_DIR };
enum FgU { G_TEX, G_STATS, G_OVER, G_MASK, G_HASOVER, G_SIG, G_W };

struct Prog {
    GLuint id = 0;
    GLint u[K_COUNT] = {};
};

// one set of pictures per place we draw to (the screen, and videos / screenshots),
// so switching between them every frame doesn't remake textures all the time
struct Surf {
    GLuint scene = 0, stat[2] = {0, 0}, fbo[2] = {0, 0};
    GLuint over = 0, ofbo = 0;  // the player(s) drawn alone (for the outline)
    GLuint lite = 0, lfbo = 0;  // Light mode: the sketch drawn smaller, then stretched (much less work)
    GLuint mask[2] = {0, 0}, mfbo[2] = {0, 0};  // Frame Gaps: band / path shapes, and a spare for blurring them
    int w = 0, h = 0, sw = 0, sh = 0, lw = 0, lh = 0, mw = 0, mh = 0;
};

struct State {
    bool tried = false;
    bool broken = false;
    std::string err;
    Prog stats, blur, sketch;
    Prog fill, fgBlur, fg;  // Frame Gaps
    bool fgOk = false;
    Surf screen, capture;
    bool drawingOverlay = false;  // true while we draw hit borders on top ourselves
};
State g;

// time that follows the game's frames (so videos get the right timing too)
double g_clock = 0.0;

// eraser + chalk dust on death, star sticker on win, and players we hid when they died
struct Fx {
    bool death = false;
    CCPoint deathAt;  // where the player died (world points)
    ccColor3B deathColor = {128, 128, 128};
    double deathTime = 0;
    bool win = false;
    double winTime = 0;
    PlayLayer* level = nullptr;  // the level the hidden players belong to
    std::vector<PlayerObject*> hidden;
    // the last click (Manga speed lines follow the player who jumped)
    PlayerObject* clicker = nullptr;
    PlayLayer* clickLevel = nullptr;
    double clickTime = -100.0;
};
Fx fx;

float ease(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

GLuint compileShader(GLenum type, char const* src, std::string& err) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
        err = std::string("shader didn't compile: ") + log;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool makeProgram(Prog& p, char const* frag, std::initializer_list<char const*> uniforms) {
    GLuint vs = compileShader(GL_VERTEX_SHADER, shaders::kVert, g.err);
    if (!vs) return false;
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, frag, g.err);
    if (!fs) {
        glDeleteShader(vs);
        return false;
    }
    p.id = glCreateProgram();
    glAttachShader(p.id, vs);
    glAttachShader(p.id, fs);
    glBindAttribLocation(p.id, 0, "a_position");  // same slots cocos uses
    glBindAttribLocation(p.id, 2, "a_texCoord");
    glLinkProgram(p.id);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetProgramInfoLog(p.id, sizeof(log) - 1, nullptr, log);
        g.err = std::string("shader didn't link: ") + log;
        glDeleteProgram(p.id);
        p.id = 0;
        return false;
    }
    int i = 0;
    for (auto name : uniforms) p.u[i++] = glGetUniformLocation(p.id, name);
    return true;
}

void setup() {
    g.tried = true;
    if (!glCreateShader || !glGenFramebuffers || !glBindFramebuffer) {
        g.broken = true;
        g.err = "your graphics driver is missing shader support";
        return;
    }
    GLint prog = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    bool ok = makeProgram(g.stats, shaders::kStats, {"u_tex", "u_px", "u_block", "u_over", "u_hasOver"}) &&
              makeProgram(g.blur, shaders::kBlur, {"u_tex", "u_dir"}) &&
              makeProgram(g.sketch, shaders::kSketch,
                          {"u_tex", "u_stats", "u_res", "u_k", "u_seed", "u_p0", "u_p1", "u_ink", "u_crayon", "u_over",
                           "u_hasOver", "u_erase", "u_eraser", "u_star", "u_star2", "u_poof", "u_poofCol", "u_mode", "u_time", "u_click",
                           "u_beat"});
    // Frame Gaps has its own: if those fail, only Frame Gaps is off (Sketch Vision still works)
    if (ok) {
        std::string keep = g.err;
        g.fgOk = makeProgram(g.fill, shaders::kFgFill, {"u_col"}) && makeProgram(g.fgBlur, shaders::kFgBlur, {"u_tex", "u_dir"}) &&
                 makeProgram(g.fg, shaders::kFrameGap, {"u_tex", "u_stats", "u_over", "u_mask", "u_hasOver", "u_sig", "u_w"});
        if (!g.fgOk) log::error("Frame Gaps: {}", g.err);
        g.err = keep;
    }
    glUseProgram(static_cast<GLuint>(prog));
    if (!ok) {
        g.broken = true;
        log::error("Sketch Vision: {}", g.err);
        return;
    }
    log::info("Sketch Vision ready");
}

GLuint makeTex(int w, int h) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

void freeSurf(Surf& S) {
    if (S.scene) glDeleteTextures(1, &S.scene);
    if (S.stat[0]) glDeleteTextures(2, S.stat);
    if (S.over) glDeleteTextures(1, &S.over);
    if (S.fbo[0]) glDeleteFramebuffers(2, S.fbo);
    if (S.ofbo) glDeleteFramebuffers(1, &S.ofbo);
    if (S.lite) glDeleteTextures(1, &S.lite);
    if (S.lfbo) glDeleteFramebuffers(1, &S.lfbo);
    if (S.mask[0]) glDeleteTextures(2, S.mask);
    if (S.mfbo[0]) glDeleteFramebuffers(2, S.mfbo);
    S = Surf{};
}

// (re)make a surface's pictures when its size changes. Texture unit 0 must be active.
bool resize(Surf& S, int w, int h) {
    if (w == S.w && h == S.h && S.scene) return true;
    if (!S.fbo[0]) glGenFramebuffers(2, S.fbo);
    if (!S.ofbo) glGenFramebuffers(1, &S.ofbo);
    if (S.scene) glDeleteTextures(1, &S.scene);
    if (S.stat[0]) glDeleteTextures(2, S.stat);
    if (S.over) glDeleteTextures(1, &S.over);
    float block = 8.f * (h / 1080.f);
    S.w = w;
    S.h = h;
    S.sw = std::max(1, static_cast<int>(std::ceil(w / block)));
    S.sh = std::max(1, static_cast<int>(std::ceil(h / block)));
    S.scene = makeTex(w, h);
    S.stat[0] = makeTex(S.sw, S.sh);
    S.stat[1] = makeTex(S.sw, S.sh);
    S.over = makeTex(w, h);
    for (int i = 0; i < 3; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, i < 2 ? S.fbo[i] : S.ofbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, i < 2 ? S.stat[i] : S.over, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            g.broken = true;
            g.err = "couldn't make a drawing surface";
            log::error("Sketch Vision: {}", g.err);
            return false;
        }
    }
    return true;
}

// a rectangle covering the whole target: x, y, u, v
float const kQuad[16] = {-1.f, -1.f, 0.f, 0.f, 1.f, -1.f, 1.f, 0.f, -1.f, 1.f, 0.f, 1.f, 1.f, 1.f, 1.f, 1.f};

void drawQuad() {
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, kQuad);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 16, kQuad + 2);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

float wiggleSeed() {
    if (cfg().beatDraw) return static_cast<float>(beat::count() % 3u);  // Beat drawing: new lines on every beat
    if (!cfg().visionWiggle) return 0.f;
    return static_cast<float>(static_cast<long long>(g_clock * 12.0) % 3);  // 3 looks, 12 swaps a second
}

// chalk dust, eraser and star: where and how far along they are (pixels of the target)
void effectUniforms(Prog const& p, int w, int h, float k) {
    float erase[4] = {0.f, 0.f, 0.f, 0.f}, eraser[4] = {0.f, 0.f, 0.f, 0.f};
    float star[4] = {0.f, 0.f, 0.f, 0.f}, star2[4] = {0.f, 1.f, 0.f, 0.f};
    float poof[4] = {0.f, 0.f, 0.f, -1.f};
    CCSize win = CCDirector::sharedDirector()->getWinSize();
    if (fx.death && win.width > 0.f && win.height > 0.f) {
        float t = static_cast<float>(g_clock - fx.deathTime);
        if (t >= 0.f && t < 2.0f) {
            float R = 70.f * k;
            float x = fx.deathAt.x / win.width * w;
            float y = fx.deathAt.y / win.height * h;
            // 1. the player poofs into chalk dust
            poof[0] = x;
            poof[1] = y;
            poof[2] = 55.f * k;
            poof[3] = t;
            // 2. then an eraser scrubs the spot (and the dust) away, and lifts off
            float te = t - 0.3f;
            if (te >= 0.f) {
                erase[0] = x;
                erase[1] = y;
                erase[2] = R;
                erase[3] = ease(0.f, 0.45f, te);                         // how far the wipe got
                eraser[3] = te < 1.1f ? 1.f : 1.f - ease(1.1f, 1.6f, te);  // the wiped patch fades at the end
                float ax = std::cos(0.61f), ay = std::sin(0.61f);
                float s = std::sin(te * 6.2831853f * 4.5f) * 0.45f * R;
                float drift = te * 0.3f * R - 0.15f * R;
                eraser[0] = x + ax * s - ay * drift;
                eraser[1] = y + ay * s + ax * drift + std::max(0.f, te - 0.55f) * 600.f * k;
                eraser[2] = te < 0.55f ? 1.f : std::max(0.f, 1.f - (te - 0.55f) / 0.2f);
            }
        }
    }
    if (fx.win) {
        float age = static_cast<float>(g_clock - fx.winTime) - 0.25f;  // a moment after you cross the end
        if (age >= 0.f) {
            star[0] = 0.11f * w;
            star[1] = 0.75f * h;
            star[2] = 0.085f * h;
            star[3] = 1.f;
            star2[0] = -0.14f - 0.3f * std::exp(-8.f * age) * std::cos(10.f * age);  // tilt
            star2[1] = 1.f + std::exp(-9.f * age) * std::cos(14.f * age);           // slap: big -> settles
            star2[2] = std::exp(-5.f * age);                                         // "slap!" lines
        }
    }
    glUniform4f(p.u[K_ERASE], erase[0], erase[1], erase[2], erase[3]);
    glUniform4f(p.u[K_ERASER], eraser[0], eraser[1], eraser[2], eraser[3]);
    glUniform4f(p.u[K_STAR], star[0], star[1], star[2], star[3]);
    glUniform4f(p.u[K_STAR2], star2[0], star2[1], star2[2], star2[3]);
    glUniform4f(p.u[K_POOF], poof[0], poof[1], poof[2], poof[3]);
    glUniform3f(p.u[K_POOFCOL], fx.deathColor.r / 255.f, fx.deathColor.g / 255.f, fx.deathColor.b / 255.f);

    // where the player is right now and how long ago they clicked (only the first moment matters)
    float click[4] = {0.f, 0.f, -1.f, 0.f};
    float since = static_cast<float>(g_clock - fx.clickTime);
    PlayerObject* cp = fx.clicker;
    if (cp && since >= 0.f && since < 0.5f && fx.clickLevel == GameManager::sharedState()->m_playLayer && cp->getParent() &&
        win.width > 0.f && win.height > 0.f) {
        CCNode* par = cp->getParent();
        CCPoint at = par->convertToWorldSpace(cp->getPosition());
        CCRect r = cp->boundingBox();
        CCPoint a = par->convertToWorldSpace(ccp(r.getMinX(), r.getMinY()));
        CCPoint b = par->convertToWorldSpace(ccp(r.getMaxX(), r.getMaxY()));
        float size = std::max(std::fabs(b.x - a.x), std::fabs(b.y - a.y)) / win.height * h;
        click[0] = at.x / win.width * w;
        click[1] = at.y / win.height * h;
        click[2] = since;
        click[3] = std::clamp(size, 20.f * k, 140.f * k);
    }
    glUniform4f(p.u[K_CLICK], click[0], click[1], click[2], click[3]);
}

// Everything we touch gets put back exactly, so cocos2d's GL state cache stays right.
struct Saved {
    GLint prog = 0, active = 0, tex[4] = {}, fbo = 0, vp[4] = {}, abuf = 0, vao = 0;
    GLint attr[3] = {};
    GLboolean blend = 0, scissor = 0, depth = 0, cull = 0;

    void save() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        for (int i = 3; i >= 0; i--) {
            glActiveTexture(GL_TEXTURE0 + i);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex[i]);
        }
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
        glGetIntegerv(GL_VIEWPORT, vp);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &abuf);
        if (glBindVertexArray) glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        for (int i = 0; i < 3; i++) glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &attr[i]);
        blend = glIsEnabled(GL_BLEND);
        scissor = glIsEnabled(GL_SCISSOR_TEST);
        depth = glIsEnabled(GL_DEPTH_TEST);
        cull = glIsEnabled(GL_CULL_FACE);
    }

    static void flag(GLenum cap, GLboolean on) {
        if (on) glEnable(cap);
        else glDisable(cap);
    }

    void restore() {
        if (glBindVertexArray) glBindVertexArray(static_cast<GLuint>(vao));
        for (int i = 0; i < 3; i++) {
            if (attr[i]) glEnableVertexAttribArray(i);
            else glDisableVertexAttribArray(i);
        }
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(abuf));
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(fbo));
        glViewport(vp[0], vp[1], vp[2], vp[3]);
        for (int i = 3; i >= 0; i--) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex[i]));
        }
        glActiveTexture(static_cast<GLenum>(active));
        glUseProgram(static_cast<GLuint>(prog));
        flag(GL_BLEND, blend);
        flag(GL_SCISSOR_TEST, scissor);
        flag(GL_DEPTH_TEST, depth);
        flag(GL_CULL_FACE, cull);
    }
};

// is this node really on screen right now (in the running scene, and it and its parents are visible)?
bool onScreen(CCNode* n) {
    auto root = CCDirector::sharedDirector()->getRunningScene();
    if (!root || !n) return false;
    for (CCNode* p = n; p; p = p->getParent()) {
        if (!p->isVisible()) return false;
        if (p == root) return true;
    }
    return false;
}

// is something on top of the level (pause menu, end screen, a popup)? Then the player isn't drawn on top.
bool levelCovered(CCNode* layer) {
    auto gm = GameManager::sharedState();
    if (gm && gm->m_playLayer && gm->m_playLayer->m_isPaused) return true;
    auto root = CCDirector::sharedDirector()->getRunningScene();
    if (!root || !layer) return true;
    CCNode* top = layer;  // the level's own branch right under the scene
    while (top && top->getParent() != root) top = top->getParent();
    if (!top) return true;
    CCArray* kids = root->getChildren();
    if (!kids) return false;
    bool above = false;
    for (unsigned i = 0; i < kids->count(); i++) {
        auto c = static_cast<CCNode*>(kids->objectAtIndex(i));
        if (c == top) {
            above = true;  // children are kept in drawing order: everything after this is on top
            continue;
        }
        if (above && c && c->isVisible() && typeinfo_cast<CCLayer*>(c)) return true;
    }
    return false;
}

// draw one node (and its children) where it is in the game, using cocos2d's own drawing
void visitAt(CCNode* n) {
    CCNode* parent = n->getParent();
    if (!parent) return;
    CCAffineTransform t = parent->nodeToWorldTransform();
    kmMat4 m = {};
    m.mat[0] = t.a;
    m.mat[1] = t.b;
    m.mat[4] = t.c;
    m.mat[5] = t.d;
    m.mat[10] = 1.f;
    m.mat[12] = t.tx;
    m.mat[13] = t.ty;
    m.mat[15] = 1.f;
    kmGLMatrixMode(KM_GL_MODELVIEW);
    kmGLPushMatrix();
    kmGLMultMatrix(&m);
    n->visit();
    kmGLPopMatrix();
}

std::vector<CCNode*> players() {
    std::vector<CCNode*> out;
    auto gm = GameManager::sharedState();
    auto layer = gm ? gm->m_gameLayer : nullptr;
    if (!layer || levelCovered(layer)) return out;
    for (PlayerObject* p : {layer->m_player1, layer->m_player2})
        if (p && onScreen(p)) out.push_back(p);
    return out;
}

// the player(s) alone into their own picture (to know where to draw the outline)
void drawPlayersAlone(Surf const& S, std::vector<CCNode*> const& list) {
    GLint oldFbo = 0, vp[4] = {};
    GLfloat cc[4] = {};
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, cc);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, S.ofbo);
    glViewport(0, 0, S.w, S.h);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);
    for (CCNode* n : list) visitAt(n);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(oldFbo));
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glClearColor(cc[0], cc[1], cc[2], cc[3]);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

// Is the Frame Gaps look drawn this frame? (on, in a level, nothing covering it)
bool fgNow() {
    if (g.broken || (g.tried && !g.fgOk) || !framegaps::wantLook()) return false;
    auto gm = GameManager::sharedState();
    return gm && gm->m_gameLayer && !levelCovered(gm->m_gameLayer);
}

// Frame Gaps: masks of the band and your path, blurred (for smooth edges), then the recolor.
// Called inside process() with its GL state set up; draws over `target`.
void drawFrameGaps(Surf& S, GLint target, int vx, int vy, int w, int h, bool hideIcons) {
    // 1. the two shape pictures (made when the size changes)
    if (S.mw != w || S.mh != h || !S.mask[0]) {
        if (S.mask[0]) glDeleteTextures(2, S.mask);
        if (!S.mfbo[0]) glGenFramebuffers(2, S.mfbo);
        for (int i = 0; i < 2; i++) {
            S.mask[i] = makeTex(w, h);
            glBindFramebuffer(GL_FRAMEBUFFER, S.mfbo[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, S.mask[i], 0);
        }
        S.mw = w;
        S.mh = h;
    }
    static std::vector<float> band, path;
    float upp = 1.f;
    framegaps::maskShapes(band, path, upp);
    if (!cfg().fgPath) path.clear();
    CCSize win = CCDirector::sharedDirector()->getWinSize();
    float unit = upp * (win.height > 1.f ? h / win.height : 1.f);  // screen pixels per game unit

    glBindFramebuffer(GL_FRAMEBUFFER, S.mfbo[0]);
    glViewport(0, 0, w, h);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(g.fill.id);
    glDisableVertexAttribArray(2);
    for (int pass = 0; pass < 2; pass++) {
        auto const& v = pass == 0 ? band : path;
        if (v.size() < 6) continue;
        glColorMask(pass == 0 ? GL_TRUE : GL_FALSE, pass == 1 ? GL_TRUE : GL_FALSE, GL_FALSE, GL_FALSE);  // band -> red, path -> green
        glUniform4f(g.fill.u[F_COL], 1.f, 1.f, 1.f, 1.f);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, v.data());
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size() / 2));
    }
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnableVertexAttribArray(2);

    // 2. blur them (x into the spare, y back)
    float wm = 2.58f * unit, wd = 1.08f * unit, wn = 0.66f * unit;  // edge widths (from the reference pictures)
    float sig = std::max(1.5f, wm * 0.5f + 1.f);
    glUseProgram(g.fgBlur.id);
    glUniform1i(g.fgBlur.u[FB_TEX], 0);
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, S.mfbo[1]);
    glBindTexture(GL_TEXTURE_2D, S.mask[0]);
    glUniform2f(g.fgBlur.u[FB_DIR], sig * 0.5f / w, 0.f);
    drawQuad();
    glBindFramebuffer(GL_FRAMEBUFFER, S.mfbo[0]);
    glBindTexture(GL_TEXTURE_2D, S.mask[1]);
    glUniform2f(g.fgBlur.u[FB_DIR], 0.f, sig * 0.5f / h);
    drawQuad();

    // 3. the look, over the game's frame
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(target));
    glViewport(vx, vy, w, h);
    glUseProgram(g.fg.id);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, S.mask[0]);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, S.over);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, S.stat[0]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, S.scene);
    Prog const& P = g.fg;
    glUniform1i(P.u[G_TEX], 0);
    glUniform1i(P.u[G_STATS], 1);
    glUniform1i(P.u[G_OVER], 2);
    glUniform1i(P.u[G_MASK], 3);
    glUniform1f(P.u[G_HASOVER], hideIcons ? 1.f : 0.f);
    glUniform1f(P.u[G_SIG], sig);
    glUniform3f(P.u[G_W], wm, wd, wn);
    drawQuad();
}

// Draw the sketch over whatever is bound right now (the screen, or the video maker's picture).
void process(Surf& S) {
    if (g.broken) return;
    if (!cfg().vision && !framegaps::wantLook()) return;
    if (!g.tried) {
        setup();
        if (g.broken) return;
    }
    bool fg = fgNow();  // Frame Gaps takes over from the sketch while it's showing
    if (!cfg().vision && !fg) return;
    bool fgIcons = fg && cfg().fgSquares;  // the blue square stands in for your icon

    // where we draw: the bound framebuffer and the part of it the game drew into
    GLint target = 0, vp[4] = {};
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
    glGetIntegerv(GL_VIEWPORT, vp);
    int vx = vp[0], vy = vp[1], w = vp[2], h = vp[3];
    if (w < 16 || h < 16) return;
    // Light mode (slower PCs): draw the sketch at 2/3 size on screen, then stretch it (videos stay full size)
    bool lite = !fg && cfg().lightMode && &S == &g.screen && glBlitFramebuffer != nullptr;
    int lw = lite ? util::maxv(16, (w * 2 / 3) & ~1) : w;
    int lh = lite ? util::maxv(16, (h * 2 / 3) & ~1) : h;
    {
        Saved s0;  // making textures binds things; put them back for cocos2d
        s0.save();
        glActiveTexture(GL_TEXTURE0);
        bool ok = resize(S, w, h);
        if (ok && lite && (S.lw != lw || S.lh != lh || !S.lite)) {
            if (S.lite) glDeleteTextures(1, &S.lite);
            if (!S.lfbo) glGenFramebuffers(1, &S.lfbo);
            S.lite = makeTex(lw, lh);
            glBindFramebuffer(GL_FRAMEBUFFER, S.lfbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, S.lite, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) lite = false;
            S.lw = lw;
            S.lh = lh;
        }
        s0.restore();
        if (!ok) return;
    }
    if (!lite) {
        lw = w;
        lh = h;
    }

    // the player(s) alone, drawn by cocos2d itself into our picture
    auto plist = players();
    if (cfg().visionIcon && !fg) plist.clear();  // your icon gets the sketch look too (no outline, not redrawn on top)
    bool hasOver = !plist.empty();
    if (hasOver) drawPlayersAlone(S, plist);

    Saved s;
    s.save();

    if (glBindVertexArray) glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glActiveTexture(GL_TEXTURE0);
    float k = h / 1080.f;

    // 1. copy the finished frame
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(target));
    glBindTexture(GL_TEXTURE_2D, S.scene);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vx, vy, w, h);

    // 2. small picture: how bright / how busy each part of the screen is (+ where the player is)
    glBindFramebuffer(GL_FRAMEBUFFER, S.fbo[0]);
    glViewport(0, 0, S.sw, S.sh);
    glUseProgram(g.stats.id);
    glUniform1i(g.stats.u[S_TEX], 0);
    glUniform2f(g.stats.u[S_PX], 1.f / w, 1.f / h);
    glUniform1f(g.stats.u[S_BLOCK], 8.f * k);
    glUniform1i(g.stats.u[S_OVER], 2);
    glUniform1f(g.stats.u[S_HASOVER], hasOver ? 1.f : 0.f);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, S.over);
    glActiveTexture(GL_TEXTURE0);
    drawQuad();

    // 3. blur it (x then y, twice)
    glUseProgram(g.blur.id);
    glUniform1i(g.blur.u[B_TEX], 0);
    for (int i = 0; i < 2; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, S.fbo[1]);
        glBindTexture(GL_TEXTURE_2D, S.stat[0]);
        glUniform2f(g.blur.u[B_DIR], 1.f / S.sw, 0.f);
        drawQuad();
        glBindFramebuffer(GL_FRAMEBUFFER, S.fbo[0]);
        glBindTexture(GL_TEXTURE_2D, S.stat[1]);
        glUniform2f(g.blur.u[B_DIR], 0.f, 1.f / S.sh);
        drawQuad();
    }

    if (fg) {
        drawFrameGaps(S, target, vx, vy, w, h, fgIcons && hasOver);
        s.restore();
        // on top: your icon (only if the squares are off), then hit borders / hitboxes / markers and the squares
        if (!fgIcons)
            for (CCNode* n : plist) visitAt(n);
        std::vector<CCNode*> marks;
        visuals::overlayNodes(marks);
        framegaps::overlayNodes(marks);
        g.drawingOverlay = true;
        for (CCNode* n : marks)
            if (onScreen(n)) visitAt(n);
        g.drawingOverlay = false;
        return;
    }

    // 4. draw the sketch over the frame (Light mode: into the smaller picture first)
    float lk = lh / 1080.f;
    glBindFramebuffer(GL_FRAMEBUFFER, lite ? S.lfbo : static_cast<GLuint>(target));
    if (lite) glViewport(0, 0, lw, lh);
    else glViewport(vx, vy, w, h);
    glUseProgram(g.sketch.id);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, S.stat[0]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, S.scene);
    int si = std::clamp(cfg().visionStyle, 0, kStyleCount - 1);
    if (si == kRiftStyle && !unlock::rift()) si = 0;  // Dimension Rift needs its code
    Style const& st = kStyles[si];
    Prog const& P = g.sketch;
    glUniform1i(P.u[K_TEX], 0);
    glUniform1i(P.u[K_STATS], 1);
    glUniform2f(P.u[K_RES], static_cast<float>(lw), static_cast<float>(lh));
    glUniform1f(P.u[K_K], lk);
    glUniform1f(P.u[K_SEED], wiggleSeed());
    float bp = cfg().beatDraw ? beat::pulse() : 0.f;  // Beat drawing: thicker, wobblier lines right on a beat
    glUniform4f(P.u[K_P0], st.p0[0] * (1.f + 0.45f * bp), st.p0[1], st.p0[2], st.p0[3]);
    glUniform1f(P.u[K_BEAT], bp);
    glUniform4f(P.u[K_P1], st.p1[0], st.p1[1], st.p1[2], st.p1[3]);
    glUniform3f(P.u[K_INK], st.ink[0], st.ink[1], st.ink[2]);
    glUniform1f(P.u[K_CRAYON], st.crayon);
    glUniform1f(P.u[K_MODE], st.mode);
    glUniform1f(P.u[K_TIME], static_cast<float>(std::fmod(g_clock, 1000.0)));  // kept small so it stays smooth
    glUniform1i(P.u[K_OVER], 2);
    glUniform1f(P.u[K_HASOVER], hasOver ? 1.f : 0.f);
    effectUniforms(P, lw, lh, lk);
    drawQuad();
    if (lite) {
        // stretch the smaller sketch over the whole game picture
        glBindFramebuffer(GL_READ_FRAMEBUFFER, S.lfbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(target));
        glBlitFramebuffer(0, 0, lw, lh, vx, vy, vx + w, vy + h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(target));
    }

    s.restore();

    // on top, drawn normally (crisp, no wiggle): the player(s), then hit borders / hitboxes / markers
    for (CCNode* n : plist) visitAt(n);
    std::vector<CCNode*> marks;
    visuals::overlayNodes(marks);
    g.drawingOverlay = true;
    for (CCNode* n : marks)
        if (onScreen(n)) visitAt(n);
    g.drawingOverlay = false;
}

}  // namespace

void tick(float dt) {
    if (dt > 0.f && dt < 1.f) g_clock += dt;
}

void frame() {
    // dead players stay hidden until they respawn, even if something tries to show them
    if (!fx.hidden.empty() && GameManager::sharedState()->m_playLayer == fx.level)
        for (PlayerObject* p : fx.hidden) p->setVisible(false);
    process(g.screen);
}

void capture() { process(g.capture); }

bool hideInScene(CCDrawNode* node) {
    if (g.broken || g.drawingOverlay || !node) return false;
    bool ours = visuals::isOverlayNode(node) || framegaps::isOverlayNode(node);
    if (!ours) return false;
    if (cfg().vision) return true;
    return fgNow();
}

void onDeath(PlayerObject* player) {
    if (!cfg().vision || !player || !player->getParent()) return;
    fx.death = true;
    fx.deathAt = player->getParent()->convertToWorldSpace(player->getPosition());
    fx.deathColor = player->m_playerColor1;
    fx.deathTime = g_clock;
    // the icon always disappears (whatever death effect, or a mod that turns it off): it became chalk dust
    if (player->isVisible()) {
        player->setVisible(false);
        fx.level = GameManager::sharedState()->m_playLayer;
        if (std::find(fx.hidden.begin(), fx.hidden.end(), player) == fx.hidden.end()) fx.hidden.push_back(player);
    }
}

void onWin() {
    if (!cfg().vision) return;
    fx.win = true;
    fx.winTime = g_clock;
}

void onClick(PlayerObject* player) {
    if (!cfg().vision || !player) return;
    fx.clicker = player;
    fx.clickLevel = GameManager::sharedState()->m_playLayer;
    fx.clickTime = g_clock;
}

void onRestart() {
    // bring back the icons we hid (same level, so they're still alive)
    auto pl = GameManager::sharedState()->m_playLayer;
    if (pl && pl == fx.level)
        for (PlayerObject* p : fx.hidden) p->setVisible(true);
    fx = Fx{};
}

void onLevelGone() { fx = Fx{}; }

// forget every GL object (the window is about to be remade, e.g. fullscreen toggle)
void reset() {
    if (g.tried && !g.broken) {
        freeSurf(g.screen);
        freeSurf(g.capture);
        for (Prog* p : {&g.stats, &g.blur, &g.sketch, &g.fill, &g.fgBlur, &g.fg})
            if (p->id) glDeleteProgram(p->id);
    }
    g = State{};
}

bool failed() { return g.broken; }
std::string const& error() { return g.err; }

}  // namespace vision

// Hit borders, hitboxes and markers skip the sketch and get drawn crisp on top instead.
class $modify(SKVisionDrawNode, CCDrawNode) {
    void draw() {
        if (vision::hideInScene(this)) return;
        CCDrawNode::draw();
    }
};

// Run just before the frame is shown, and before the Sketch menu (ImGui) draws,
// so the menu itself stays normal on top.
class $modify(SKVisionView, CCEGLView) {
    static void onModify(auto& self) {
        if (!self.setHookPriorityPre("cocos2d::CCEGLView::swapBuffers", Priority::VeryEarly)) {
            log::warn("Sketch Vision: couldn't set hook order");
        }
    }

    void swapBuffers() {
        vision::frame();
        clips::frame();  // instant replay grabs the picture here (Sketch Vision yes, the menu no)
        CCEGLView::swapBuffers();
    }

    // going fullscreen can remake the window's graphics, so let go of ours first
    void toggleFullScreen(bool fullscreen, bool borderless, bool fix) {
        vision::reset();
        clips::reset();
        CCEGLView::toggleFullScreen(fullscreen, borderless, fix);
    }
};
