#include "Vision.hpp"
#include "Config.hpp"
#include "VisionShaders.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>

using namespace geode::prelude;

namespace vision {
namespace {

// one style for now (Pencil). p0: line radius, low, high, alpha  p1: hue in lines, wash, hatching, grain
struct Style {
    float p0[4];
    float p1[4];
    float ink[3];
};
constexpr Style kPencil = {{1.2f, 0.06f, 0.22f, 0.88f}, {0.45f, 0.78f, 0.55f, 0.45f}, {48 / 255.f, 48 / 255.f, 56 / 255.f}};

struct Prog {
    GLuint id = 0;
    GLint u[10] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
};

struct State {
    bool tried = false;
    bool broken = false;
    std::string err;
    Prog stats, blur, sketch;
    GLuint scene = 0, stat[2] = {0, 0}, fbo[2] = {0, 0};
    int w = 0, h = 0, sw = 0, sh = 0;
};
State g;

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
    bool ok = makeProgram(g.stats, shaders::kStats, {"u_tex", "u_px", "u_block"}) &&
              makeProgram(g.blur, shaders::kBlur, {"u_tex", "u_dir"}) &&
              makeProgram(g.sketch, shaders::kSketch,
                          {"u_tex", "u_stats", "u_res", "u_k", "u_seed", "u_p0", "u_p1", "u_ink"});
    glUseProgram(static_cast<GLuint>(prog));
    if (!ok) {
        g.broken = true;
        log::error("Sketch Vision: {}", g.err);
        return;
    }
    glGenFramebuffers(2, g.fbo);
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
    float k = h / 1080.f;
    float block = 8.f * k;
    g.w = w;
    g.h = h;
    g.sw = std::max(1, static_cast<int>(std::ceil(w / block)));
    g.sh = std::max(1, static_cast<int>(std::ceil(h / block)));
    g.scene = makeTex(w, h);
    g.stat[0] = makeTex(g.sw, g.sh);
    g.stat[1] = makeTex(g.sw, g.sh);
    for (int i = 0; i < 2; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, g.fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.stat[i], 0);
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
    using namespace std::chrono;
    static auto const start = steady_clock::now();
    double t = duration<double>(steady_clock::now() - start).count();
    return static_cast<float>(static_cast<long long>(t * 12.0) % 3);  // 3 looks, 12 swaps a second
}

// Everything we touch gets put back exactly, so cocos2d's GL state cache stays right.
struct Saved {
    GLint prog = 0, active = 0, tex0 = 0, tex1 = 0, fbo = 0, vp[4] = {}, abuf = 0, vao = 0;
    GLint attr[3] = {};
    GLboolean blend = 0, scissor = 0, depth = 0, cull = 0;

    void save() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glActiveTexture(GL_TEXTURE1);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex1);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex0);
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
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex1));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex0));
        glActiveTexture(static_cast<GLenum>(active));
        glUseProgram(static_cast<GLuint>(prog));
        flag(GL_BLEND, blend);
        flag(GL_SCISSOR_TEST, scissor);
        flag(GL_DEPTH_TEST, depth);
        flag(GL_CULL_FACE, cull);
    }
};

}  // namespace

// forget every GL object (the window is about to be remade, e.g. fullscreen toggle)
void reset() {
    if (g.tried && !g.broken) {
        if (g.scene) glDeleteTextures(1, &g.scene);
        if (g.stat[0]) glDeleteTextures(2, g.stat);
        if (g.fbo[0]) glDeleteFramebuffers(2, g.fbo);
        for (Prog* p : {&g.stats, &g.blur, &g.sketch})
            if (p->id) glDeleteProgram(p->id);
    }
    g = State{};
}

bool failed() { return g.broken; }
std::string const& error() { return g.err; }

void frame() {
    if (!cfg().vision || g.broken) return;
    if (!g.tried) {
        setup();
        if (g.broken) return;
    }

    Saved s;
    s.save();
    // the part of the window the game draws into
    int vx = s.vp[0], vy = s.vp[1], w = s.vp[2], h = s.vp[3];
    if (w < 16 || h < 16) return;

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

    if (!resize(w, h)) {
        s.restore();
        return;
    }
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
    Style const& st = kPencil;
    glUniform1i(g.sketch.u[0], 0);
    glUniform1i(g.sketch.u[1], 1);
    glUniform2f(g.sketch.u[2], static_cast<float>(w), static_cast<float>(h));
    glUniform1f(g.sketch.u[3], k);
    glUniform1f(g.sketch.u[4], wiggleSeed());
    glUniform4f(g.sketch.u[5], st.p0[0], st.p0[1], st.p0[2], st.p0[3]);
    glUniform4f(g.sketch.u[6], st.p1[0], st.p1[1], st.p1[2], st.p1[3]);
    glUniform3f(g.sketch.u[7], st.ink[0], st.ink[1], st.ink[2]);
    drawQuad();

    s.restore();
}

}  // namespace vision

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
        CCEGLView::swapBuffers();
    }

    // going fullscreen can remake the window's graphics, so let go of ours first
    void toggleFullScreen(bool fullscreen, bool borderless, bool fix) {
        vision::reset();
        CCEGLView::toggleFullScreen(fullscreen, borderless, fix);
    }
};
