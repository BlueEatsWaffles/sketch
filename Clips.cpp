#include "Clips.hpp"
#include "ClipEnc.hpp"
#include "Config.hpp"
#include "Hacks.hpp"
#include "Overlay.hpp"
#include "Paths.hpp"
#include "Render.hpp"
#include "Util.hpp"

#include <Geode/Geode.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif

#include <cstring>
#include <ctime>
#include <string>

using namespace geode::prelude;

namespace clips {

namespace {

constexpr int kKeep[4] = {30, 60, 120, 300};
constexpr int kHeights[3] = {480, 720, 1080};

// the picture we grab: the screen shrunk to the clip size on the graphics chip, then read back
// a couple of frames later (so the game never waits for it)
struct Gl {
    GLuint tex = 0, fbo = 0, pbo[3] = {0, 0, 0};
    int w = 0, h = 0;
    long long issued[3] = {-1, -1, -1};
    double t[3] = {};
    bool cheat[3] = {};
    int next = 0;
};
Gl g;
long long g_frame = 0;
double g_nextGrab = 0.0;
std::string g_running;     // the settings the recorder was started with
std::string g_err;         // why it isn't recording
bool g_told = false;

// the game's sound: a little listener on FMOD's final mix
FMOD::DSP* g_dsp = nullptr;
FMOD::ChannelGroup* g_master = nullptr;
int g_rate = 48000;
double g_latency = 0.0;

FMOD_RESULT F_CALL soundCallback(FMOD_DSP_STATE*, float* in, float* out, unsigned int length, int inChannels, int* outChannels) {
    int outCh = outChannels ? *outChannels : inChannels;
    for (unsigned int s = 0; s < length; s++)
        for (int ch = 0; ch < outCh; ch++)
            out[s * static_cast<unsigned>(outCh) + static_cast<unsigned>(ch)] =
                ch < inChannels ? in[s * static_cast<unsigned>(inChannels) + static_cast<unsigned>(ch)] : 0.f;
    if (inChannels > 0) clipenc::pushGameSound(in, length, inChannels, g_rate);
    return FMOD_OK;
}

void soundOff() {
    if (g_dsp) {
        if (g_master) g_master->removeDSP(g_dsp);
        g_dsp->release();
    }
    g_dsp = nullptr;
    g_master = nullptr;
}

void soundOn() {
    if (g_dsp) return;
    auto engine = FMODAudioEngine::sharedEngine();
    FMOD::System* sys = engine ? engine->m_system : nullptr;
    if (!sys) return;
    int rate = 0;
    if (sys->getSoftwareFormat(&rate, nullptr, nullptr) == FMOD_OK && rate > 0) g_rate = rate;
    unsigned int len = 0;
    int count = 0;
    g_latency = 0.0;
    if (sys->getDSPBufferSize(&len, &count) == FMOD_OK && g_rate > 0)
        g_latency = static_cast<double>(len) * static_cast<double>(util::maxv(1, count)) / static_cast<double>(g_rate);
    FMOD_DSP_DESCRIPTION desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.pluginsdkversion = FMOD_PLUGIN_SDK_VERSION;
    std::strncpy(desc.name, "sketch instant replay", sizeof(desc.name) - 1);
    desc.version = 0x00010000;
    desc.numinputbuffers = 1;
    desc.numoutputbuffers = 1;
    desc.read = soundCallback;
    FMOD::DSP* dsp = nullptr;
    if (sys->createDSP(&desc, &dsp) != FMOD_OK || !dsp) return;
    FMOD::ChannelGroup* master = nullptr;
    if (sys->getMasterChannelGroup(&master) != FMOD_OK || !master || master->addDSP(FMOD_CHANNELCONTROL_DSP_HEAD, dsp) != FMOD_OK) {
        dsp->release();
        return;
    }
    g_dsp = dsp;
    g_master = master;
}

void freeGl() {
    if (g.pbo[0]) glDeleteBuffers(3, g.pbo);
    if (g.fbo) glDeleteFramebuffers(1, &g.fbo);
    if (g.tex) glDeleteTextures(1, &g.tex);
    g = Gl{};
}

void stopAll() {
    clipenc::stop();
    soundOff();
    if (g.tex || g.fbo || g.pbo[0]) freeGl();
    g_running.clear();
}

bool glReady() {
    return glBlitFramebuffer && glGenBuffers && glBufferData && glMapBuffer && glUnmapBuffer && glDeleteBuffers && glGenFramebuffers &&
           glBindFramebuffer;
}

// GL state we touch, put back exactly (cocos2d keeps its own copy of some of it)
struct Saved {
    GLint readFb = 0, drawFb = 0, pack = 0, align = 4, readBuf = 0, tex = 0, active = 0;
    GLboolean scissor = 0;
    void save() {
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFb);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFb);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
        glGetIntegerv(GL_PACK_ALIGNMENT, &align);
        glGetIntegerv(GL_READ_BUFFER, &readBuf);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
        scissor = glIsEnabled(GL_SCISSOR_TEST);
    }
    void restore() {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(pack));
        glPixelStorei(GL_PACK_ALIGNMENT, align);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFb));
        glReadBuffer(static_cast<GLenum>(readBuf));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFb));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex));
        glActiveTexture(static_cast<GLenum>(active));
        if (scissor) glEnable(GL_SCISSOR_TEST);
    }
};

bool makeGl(int w, int h) {
    freeGl();
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1, &g.tex);
    glBindTexture(GL_TEXTURE_2D, g.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffers(1, &g.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.tex, 0);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glGenBuffers(3, g.pbo);
    for (GLuint b : g.pbo) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, b);
        glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<GLsizeiptr>(w) * h * 4, nullptr, GL_STREAM_READ);
    }
    g.w = w;
    g.h = h;
    return ok;
}

// pictures read back a while ago are ready now: hand them to the recorder (oldest first)
void collect(bool all) {
    for (int k = 0; k < 3; k++) {
        int i = (g.next + k) % 3;
        if (g.issued[i] < 0 || (!all && g_frame - g.issued[i] < 2)) continue;
        glBindBuffer(GL_PIXEL_PACK_BUFFER, g.pbo[i]);
        void* p = glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY);
        if (p) {
            clipenc::pushFrame(static_cast<uint8_t const*>(p), g.t[i], g.cheat[i]);
            glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        }
        g.issued[i] = -1;
    }
}

std::string clipName() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &t);
    char buf[64];
    std::strftime(buf, sizeof(buf), "sketch clip %Y-%m-%d %H-%M-%S.mp4", &tm);
    return buf;
}

// a slower PC (4 GB of memory, or a basic Intel graphics chip): turn Light mode on, once
void checkPc() {
    auto& c = cfg();
    if (c.lightChecked) return;
    c.lightChecked = true;
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    double gb = GlobalMemoryStatusEx(&ms) ? static_cast<double>(ms.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0) : 16.0;
    char const* r = reinterpret_cast<char const*>(glGetString(GL_RENDERER));
    std::string gpu = r ? r : "";
    bool basicIntel = gpu.find("Intel") != std::string::npos && gpu.find("Iris") == std::string::npos && gpu.find("Arc") == std::string::npos;
    if (gb < 6.5 || basicIntel) {
        setLight(true);
        overlay::toast("This PC is on the slower side, so sketch turned on Light mode. You can turn it off in Extra.", overlay::Info);
    }
    saveConfig();
}

}  // namespace

std::string folder() { return render::outputDir() + "\\Clips"; }

void setLight(bool on) {
    auto& c = cfg();
    c.lightMode = on;
    if (on) {
        c.lineBoil = false;
        c.doubleLines = false;
        c.pencilShading = false;
        c.doodles = false;
        c.clipRes = util::minv(c.clipRes, 1);
        c.clipFps = 0;
    }
    saveConfig();
}

void frame() {
    g_frame++;
    if (!cfg().lightChecked) checkPc();
    auto const& c = cfg();
    if (!c.clipOn) {
        if (clipenc::running() || g_dsp || g.tex) stopAll();
        g_err.clear();
        g_told = false;
        return;
    }
    if (!glReady()) {
        g_err = "your graphics driver is too old for instant replay";
        return;
    }
    if (render::active()) return;  // the video maker is busy with the screen

    GLint vp[4] = {};
    glGetIntegerv(GL_VIEWPORT, vp);
    int sw = vp[2], sh = vp[3];
    if (sw < 64 || sh < 64) return;
    int res = c.lightMode ? util::minv(c.clipRes, 1) : c.clipRes;
    int fps = (c.lightMode || c.clipFps == 0) ? 30 : 60;
    int th = util::minv(kHeights[res], sh) & ~15;
    int tw = (static_cast<int>(static_cast<double>(th) * sw / sh + 8) / 16) * 16;
    if (tw < 64 || th < 64) return;
    unsigned bitrate = th <= 480 ? 2500000u : th <= 720 ? 4000000u : 8000000u;
    if (fps == 60) bitrate = bitrate * 3 / 2;

    // (re)start the recorder when the settings or the window size change
    char key[200];
    std::snprintf(key, sizeof(key), "%dx%d@%d/%u/%d/%d%d/%.2f/%.2f", tw, th, fps, bitrate, kKeep[c.clipKeep], c.clipGame ? 1 : 0,
                  c.clipMic ? 1 : 0, c.clipGameVol, c.clipMicVol);
    if (g_running != key) {
        stopAll();
        if (c.clipGame) soundOn();
        clipenc::Settings s;
        auto u = (paths::save() / "replay buffer").u8string();
        s.folder.assign(reinterpret_cast<char const*>(u.data()), u.size());
        s.width = tw;
        s.height = th;
        s.fps = fps;
        s.bitrate = bitrate;
        s.keepSeconds = kKeep[c.clipKeep];
        s.gameSound = c.clipGame && g_dsp != nullptr;
        s.gameLatency = g_latency;
        s.mic = c.clipMic;
        s.gameVolume = c.clipGameVol;
        s.micVolume = c.clipMicVol;
        std::string err;
        Saved sv;
        sv.save();
        bool glOk = makeGl(tw, th);
        sv.restore();
        if (!glOk) {
            g_err = "your graphics card can't make the small picture for clips";
            stopAll();
            g_running = key;  // don't retry every frame
            return;
        }
        if (!clipenc::start(s, err)) {
            g_err = err;
            stopAll();
            g_running = key;
            return;
        }
        g_err.clear();
        g_running = key;
        g_nextGrab = 0.0;
    }
    if (!clipenc::running()) return;

    Saved sv;
    sv.save();
    collect(false);
    double t = clipenc::now();
    if (t >= g_nextGrab && clipenc::wantsFrame()) {
        g_nextGrab = (g_nextGrab <= 0.0 || t - g_nextGrab > 0.1) ? t + 1.0 / fps : g_nextGrab + 1.0 / fps;
        int slot = g.next;
        if (g.issued[slot] >= 0) collect(true);  // still waiting? take it now
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g.fbo);
        glBlitFramebuffer(vp[0], vp[1], vp[0] + sw, vp[1] + sh, 0, 0, g.w, g.h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, g.pbo[slot]);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, g.w, g.h, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
        g.issued[slot] = g_frame;
        g.t[slot] = t;
        g.cheat[slot] = hacks::cheating();
        g.next = (slot + 1) % 3;
    }
    sv.restore();
}

void tick() {
    if (!cfg().clipOn) return;
    std::string e = clipenc::lastError();
    if (!e.empty() && !g_told) {
        g_err = e;
        g_told = true;
        overlay::toast("Instant replay stopped: " + e, overlay::Bad);
    }
    int st = clipenc::saveState();
    if (st == 2) {
        overlay::toast("Clip saved! Find it with \"Open clips folder\" in the Render tab.", overlay::Good);
        clipenc::clearSaveState();
    } else if (st == 3) {
        overlay::toast("Couldn't save the clip: " + clipenc::saveMessage(), overlay::Bad);
        clipenc::clearSaveState();
    }
}

void save() {
    auto const& c = cfg();
    if (!c.clipOn) {
        overlay::toast("Instant replay is off. Turn it on in the Render tab.", overlay::Info);
        return;
    }
    if (!clipenc::running()) {
        overlay::toast("Instant replay isn't recording right now. " + status(), overlay::Bad);
        return;
    }
    if (clipenc::saveState() == 1) {
        overlay::toast("Still saving the last clip, one moment...", overlay::Info);
        return;
    }
    clipenc::saveClip(folder() + "\\" + clipName());
    int secs = kKeep[c.clipKeep];
    std::string what = secs < 60 ? std::to_string(secs) + " seconds" : secs == 60 ? "minute" : std::to_string(secs / 60) + " minutes";
    overlay::toast("Saving the last " + what + "...", overlay::Info);
}

bool recording() { return clipenc::running(); }

std::string status() {
    auto const& c = cfg();
    if (!c.clipOn) return "Off.";
    if (!g_err.empty()) return "Not recording: " + g_err + ".";
    if (!clipenc::running()) return "Starting...";
    int secs = kKeep[c.clipKeep];
    std::string what = secs < 60 ? std::to_string(secs) + " seconds" : secs == 60 ? "1 minute" : std::to_string(secs / 60) + " minutes";
    std::string out = "Recording in the background. The clip key saves the last " + what + " (" + std::to_string(g.w) + "x" +
                      std::to_string(g.h) + ").";
    if (c.clipMic) out += clipenc::micWorking() ? " Mic on." : " No mic found.";
    return out;
}

void reset() {
    if (g.tex || g.fbo || g.pbo[0]) freeGl();
    g_running.clear();  // remade on the next frame
}

void onQuit() { stopAll(); }

}  // namespace clips
