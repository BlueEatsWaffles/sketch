#include "Vision.hpp"
#include "Config.hpp"
#include "Render.hpp"
#include "Visuals.hpp"
#include "VisionShaders.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/CCDrawNode.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <algorithm>
#include <chrono>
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
};
constexpr Style kStyles[3] = {
    // Pencil: soft gray lines, colored-pencil colors
    {{1.2f, 0.06f, 0.22f, 0.88f}, {0.45f, 0.78f, 0.55f, 0.45f}, {48 / 255.f, 48 / 255.f, 56 / 255.f}, 0.f},
    // Pen: clean dark ink, light colors, more hatching
    {{1.0f, 0.07f, 0.20f, 0.95f}, {0.22f, 0.60f, 0.70f, 0.08f}, {24 / 255.f, 26 / 255.f, 40 / 255.f}, 0.f},
    // Crayon: thick waxy lines, bright streaky colors
    {{2.0f, 0.05f, 0.20f, 0.90f}, {0.90f, 1.15f, 0.35f, 0.75f}, {60 / 255.f, 50 / 255.f, 50 / 255.f}, 1.f},
};

struct Prog {
    GLuint id = 0;
    GLint u[16] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
};

struct State {
    bool tried = false;
    bool broken = false;
    std::string err;
    Prog stats, blur, sketch;
    GLuint scene = 0, stat[2] = {0, 0}, fbo[2] = {0, 0};
    GLuint over = 0, ofbo = 0;   // the player(s) drawn alone (for the outline)
    bool drawingOverlay = false; // true while we draw hit borders on top ourselves

    int w = 0, h = 0, sw = 0, sh = 0;
};
State g;

// eraser on death / star sticker on win (kept apart from the GL stuff, so a window remake doesn't lose them)
struct Fx {
    bool death = false;
    CCPoint deathAt;        // where the player died (world points)
    double deathTime = 0;
    bool win = false;
    double winTime = 0;
};
Fx fx;

double nowSec() {
    using namespace std::chrono;
    static auto const start = steady_clock::now();
    return duration<double>(steady_clock::now() - start).count();
}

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
                           "u_hasOver", "u_erase", "u_eraser", "u_star", "u_star2"});
    glUseProgram(static_cast<GLuint>(prog));
    if (!ok) {
        g.broken = true;
        log::error("Sketch Vision: {}", g.err);
        return;
    }
    glGenFramebuffers(2, g.fbo);
    glGenFramebuffers(1, &g.ofbo);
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

// (re)make the textures when the window size changes. Texture unit 0 must be active.
bool resize(int w, int h) {
    if (w == g.w && h == g.h && g.scene) return true;
    if (g.scene) glDeleteTextures(1, &g.scene);
    if (g.stat[0]) glDeleteTextures(2, g.stat);
    if (g.over) glDeleteTextures(1, &g.over);
    float k = h / 1080.f;
    float block = 8.f * k;
    g.w = w;
    g.h = h;
    g.sw = std::max(1, static_cast<int>(std::ceil(w / block)));
    g.sh = std::max(1, static_cast<int>(std::ceil(h / block)));
    g.scene = makeTex(w, h);
    g.stat[0] = makeTex(g.sw, g.sh);
    g.stat[1] = makeTex(g.sw, g.sh);
    g.over = makeTex(w, h);
    for (int i = 0; i < 3; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, i < 2 ? g.fbo[i] : g.ofbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, i < 2 ? g.stat[i] : g.over, 0);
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
    if (!cfg().visionWiggle) return 0.f;
    return static_cast<float>(static_cast<long long>(nowSec() * 12.0) % 3);  // 3 looks, 12 swaps a second
}

// eraser + star: where and how far along they are (all in pixels of the game's part of the window)
void effectUniforms(Prog const& p, int w, int h, float k) {
    float eraseU[4] = {0.f, 0.f, 0.f, 0.f}, eraserU[4] = {0.f, 0.f, 0.f, 0.f};
    float starU[4] = {0.f, 0.f, 0.f, 0.f}, star2U[4] = {0.f, 1.f, 0.f, 0.f};
    CCSize win = CCDirector::sharedDirector()->getWinSize();
    double now = nowSec();
    if (fx.death && win.width > 0.f && win.height > 0.f) {
        float t = static_cast<float>(now - fx.deathTime);
        if (t >= 0.f && t < 1.6f) {
            float R = 70.f * k;
            float x = fx.deathAt.x / win.width * w;
            float y = fx.deathAt.y / win.height * h;
            eraseU[0] = x;
            eraseU[1] = y;
            eraseU[2] = R;
            eraseU[3] = ease(0.f, 0.45f, t);                        // how far the wipe got
            eraserU[3] = t < 1.1f ? 1.f : 1.f - ease(1.1f, 1.6f, t);  // the wiped patch fades at the end
            // the eraser scrubs back and forth, then lifts away
            float ax = std::cos(0.61f), ay = std::sin(0.61f);
            float s = std::sin(t * 6.2831853f * 4.5f) * 0.45f * R;
            float drift = t * 0.3f * R - 0.15f * R;
            eraserU[0] = x + ax * s - ay * drift;
            eraserU[1] = y + ay * s + ax * drift + std::max(0.f, t - 0.55f) * 600.f * k;
            eraserU[2] = t < 0.55f ? 1.f : std::max(0.f, 1.f - (t - 0.55f) / 0.2f);
        } else {
            fx.death = false;
        }
    }
    if (fx.win) {
        float age = static_cast<float>(now - fx.winTime) - 0.25f;  // a moment after you cross the end
        if (age >= 0.f) {
            starU[0] = 0.11f * w;
            starU[1] = 0.75f * h;
            starU[2] = 0.085f * h;
            starU[3] = 1.f;
            star2U[0] = -0.14f - 0.3f * std::exp(-8.f * age) * std::cos(10.f * age);  // tilt
            star2U[1] = 1.f + std::exp(-9.f * age) * std::cos(14.f * age);           // slap: big -> settles
            star2U[2] = std::exp(-5.f * age);                                         // "slap!" lines
        }
    }
    glUniform4f(p.u[11], eraseU[0], eraseU[1], eraseU[2], eraseU[3]);
    glUniform4f(p.u[12], eraserU[0], eraserU[1], eraserU[2], eraserU[3]);
    glUniform4f(p.u[13], starU[0], starU[1], starU[2], starU[3]);
    glUniform4f(p.u[14], star2U[0], star2U[1], star2U[2], star2U[3]);
}

// Everything we touch gets put back exactly, so cocos2d's GL state cache stays right.
struct Saved {
    GLint prog = 0, active = 0, tex[3] = {}, fbo = 0, vp[4] = {}, abuf = 0, vao = 0;
    GLint attr[3] = {};
    GLboolean blend = 0, scissor = 0, depth = 0, cull = 0;

    void save() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        for (int i = 2; i >= 0; i--) {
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
        for (int i = 2; i >= 0; i--) {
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
    if (!layer) return out;
    for (PlayerObject* p : {layer->m_player1, layer->m_player2})
        if (p && onScreen(p)) out.push_back(p);
    return out;
}

// the player(s) alone into their own picture (to know where to draw the outline)
void drawPlayersAlone(std::vector<CCNode*> const& list, int w, int h) {
    GLint oldFbo = 0, vp[4] = {};
    GLfloat cc[4] = {};
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, cc);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, g.ofbo);
    glViewport(0, 0, w, h);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);
    for (CCNode* n : list) visitAt(n);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(oldFbo));
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glClearColor(cc[0], cc[1], cc[2], cc[3]);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

}  // namespace

bool hideInScene(CCDrawNode* node) {
    return cfg().vision && !g.broken && !g.drawingOverlay && !render::active() && visuals::isOverlayNode(node);
}

// forget every GL object (the window is about to be remade, e.g. fullscreen toggle)
void reset() {
    if (g.tried && !g.broken) {
        if (g.scene) glDeleteTextures(1, &g.scene);
        if (g.stat[0]) glDeleteTextures(2, g.stat);
        if (g.fbo[0]) glDeleteFramebuffers(2, g.fbo);
        if (g.over) glDeleteTextures(1, &g.over);
        if (g.ofbo) glDeleteFramebuffers(1, &g.ofbo);
        for (Prog* p : {&g.stats, &g.blur, &g.sketch})
            if (p->id) glDeleteProgram(p->id);
    }
    g = State{};
}

void onDeath(CCNode* player) {
    if (!cfg().vision || !player || !player->getParent()) return;
    fx.death = true;
    fx.deathAt = player->getParent()->convertToWorldSpace(player->getPosition());
    fx.deathTime = nowSec();
}

void onWin() {
    if (!cfg().vision) return;
    fx.win = true;
    fx.winTime = nowSec();
}

void onLevelReset() { fx = Fx{}; }

bool failed() { return g.broken; }
std::string const& error() { return g.err; }

void frame() {
    if (!cfg().vision || g.broken) return;
    if (!g.tried) {
        setup();
        if (g.broken) return;
    }

    // the part of the window the game draws into
    GLint vp[4] = {};
    glGetIntegerv(GL_VIEWPORT, vp);
    int vx = vp[0], vy = vp[1], w = vp[2], h = vp[3];
    if (w < 16 || h < 16) return;
    {
        Saved s0;  // making textures binds things; put them back for cocos2d
        s0.save();
        glActiveTexture(GL_TEXTURE0);
        bool ok = resize(w, h);
        s0.restore();
        if (!ok) return;
    }

    // the player(s) alone, drawn by cocos2d itself into our picture
    auto plist = players();
    bool hasOver = !plist.empty();
    if (hasOver) drawPlayersAlone(plist, w, h);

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
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, g.scene);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vx, vy, w, h);

    // 2. small picture: how bright / how busy each part of the screen is
    glBindFramebuffer(GL_FRAMEBUFFER, g.fbo[0]);
    glViewport(0, 0, g.sw, g.sh);
    glUseProgram(g.stats.id);
    glUniform1i(g.stats.u[0], 0);
    glUniform2f(g.stats.u[1], 1.f / w, 1.f / h);
    glUniform1f(g.stats.u[2], 8.f * k);
    glUniform1i(g.stats.u[3], 2);
    glUniform1f(g.stats.u[4], hasOver ? 1.f : 0.f);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, g.over);
    glActiveTexture(GL_TEXTURE0);
    drawQuad();

    // 3. blur it (x then y, twice)
    glUseProgram(g.blur.id);
    glUniform1i(g.blur.u[0], 0);
    for (int i = 0; i < 2; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, g.fbo[1]);
        glBindTexture(GL_TEXTURE_2D, g.stat[0]);
        glUniform2f(g.blur.u[1], 1.f / g.sw, 0.f);
        drawQuad();
        glBindFramebuffer(GL_FRAMEBUFFER, g.fbo[0]);
        glBindTexture(GL_TEXTURE_2D, g.stat[1]);
        glUniform2f(g.blur.u[1], 0.f, 1.f / g.sh);
        drawQuad();
    }

    // 4. draw the sketch over the frame
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(vx, vy, w, h);
    glUseProgram(g.sketch.id);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g.stat[0]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g.scene);
    Style const& st = kStyles[std::clamp(cfg().visionStyle, 0, 2)];
    glUniform1i(g.sketch.u[0], 0);
    glUniform1i(g.sketch.u[1], 1);
    glUniform2f(g.sketch.u[2], static_cast<float>(w), static_cast<float>(h));
    glUniform1f(g.sketch.u[3], k);
    glUniform1f(g.sketch.u[4], wiggleSeed());
    glUniform4f(g.sketch.u[5], st.p0[0], st.p0[1], st.p0[2], st.p0[3]);
    glUniform4f(g.sketch.u[6], st.p1[0], st.p1[1], st.p1[2], st.p1[3]);
    glUniform3f(g.sketch.u[7], st.ink[0], st.ink[1], st.ink[2]);
    glUniform1f(g.sketch.u[8], st.crayon);
    glUniform1i(g.sketch.u[9], 2);
    glUniform1f(g.sketch.u[10], hasOver ? 1.f : 0.f);
    effectUniforms(g.sketch, w, h, k);
    drawQuad();

    s.restore();

    // on top, drawn normally (crisp, no wiggle): the player(s), then hit borders / hitboxes / markers
    for (CCNode* n : plist) visitAt(n);
    if (!render::active()) {
        std::vector<CCNode*> marks;
        visuals::overlayNodes(marks);
        g.drawingOverlay = true;
        for (CCNode* n : marks)
            if (onScreen(n)) visitAt(n);
        g.drawingOverlay = false;
    }
}

}  // namespace vision

// Run just before the frame is shown, and before the Sketch menu (ImGui) draws,
// so the menu itself stays normal on top.
// Hit borders, hitboxes and markers skip the sketch and get drawn crisp on top instead.
class $modify(SKVisionDrawNode, CCDrawNode) {
    void draw() {
        if (vision::hideInScene(this)) return;
        CCDrawNode::draw();
    }
};

class $modify(SKVisionView, CCEGLView) {
    static void onModify(auto& self) {
        if (!self.setHookPriorityPre("cocos2d::CCEGLView::swapBuffers", Priority::VeryEarly)) {
            log::warn("Sketch Vision: couldn't set hook order");
        }
    }

    void swapBuffers() {
        vision::frame();
        CCEGLView::swapBuffers();
    }

    // going fullscreen can remake the window's graphics, so let go of ours first
    void toggleFullScreen(bool fullscreen, bool borderless, bool fix) {
        vision::reset();
        CCEGLView::toggleFullScreen(fullscreen, borderless, fix);
    }
};
