#include "Photo.hpp"
#include "Config.hpp"
#include "Gui.hpp"
#include "Hacks.hpp"
#include "Overlay.hpp"
#include "Paths.hpp"
#include "Png.hpp"
#include "Predict.hpp"
#include "Render.hpp"
#include "Unlock.hpp"
#include "Util.hpp"

#include <Geode/Geode.hpp>
#include <imgui-cocos.hpp>

#include <atomic>
#include <cmath>
#include <ctime>
#include <fstream>
#include <thread>
#include <vector>

using namespace geode::prelude;

namespace photo {

namespace {

constexpr int kRiftStyle = 15;
constexpr float kMaxZoom = 4.f;

struct State {
    bool on = false;
    PlayLayer* pl = nullptr;
    // the level's own size and place before we zoomed (put back when leaving)
    float sx0 = 1.f, sy0 = 1.f;
    CCPoint pos0 = ccp(0.f, 0.f);
    float zoom = 1.f, target = 1.f;
    CCPoint center = ccp(0.f, 0.f);  // the middle of the view, in screen points of the frozen picture
    // things we hid
    bool uiVis = false, barVis = false, pctVis = false, attVis = false;
    bool musicWasPaused = false;
    bool pausedMusic = false;
    // Sketch Vision look while taking photos
    bool visionBefore = false;
    int styleBefore = 0;
    int style = -1;
    int applied = -1;
    bool keep = false;
    bool held[4] = {false, false, false, false};  // left, right, up, down
    bool barHidden = false;
    bool moved = false;
};
State g;
std::atomic<bool> g_saving{false};

CCSize win() { return CCDirector::sharedDirector()->getWinSize(); }

FMOD::ChannelGroup* musicGroup() {
    auto e = FMODAudioEngine::sharedEngine();
    return e ? e->m_globalChannel : nullptr;
}

void applyStyle() {
    auto& c = cfg();
    int st = g.style;
    if (st == kRiftStyle && !unlock::rift()) st = -1;
    if (st == g.applied) return;
    g.applied = st;
    if (st == -2) {
        c.vision = false;
    } else if (st == -1) {
        c.vision = g.visionBefore;
        c.visionStyle = g.styleBefore;
    } else {
        c.vision = true;
        c.visionStyle = util::clamp(st, 0, 15);
    }
}

// zoom in on `center`: the level layer gets bigger and slides so `center` sits in the middle
void applyCamera() {
    if (!g.on || !g.pl) return;
    CCSize w = win();
    float z = util::clamp(g.zoom, 1.f, kMaxZoom);
    // keep the view inside the frozen picture (nothing new comes into view)
    float hw = w.width * 0.5f / z, hh = w.height * 0.5f / z;
    g.center.x = util::clamp(g.center.x, hw, w.width - hw);
    g.center.y = util::clamp(g.center.y, hh, w.height - hh);

    PlayLayer* pl = g.pl;
    pl->setScaleX(g.sx0);
    pl->setScaleY(g.sy0);
    pl->setPosition(g.pos0);
    CCPoint focus = pl->convertToNodeSpace(g.center);  // the level point under the view's middle
    pl->setScaleX(g.sx0 * z);
    pl->setScaleY(g.sy0 * z);
    CCPoint now = pl->convertToWorldSpace(focus);
    pl->setPosition(ccp(g.pos0.x + (w.width * 0.5f - now.x), g.pos0.y + (w.height * 0.5f - now.y)));
}

void hide(CCNode* n, bool& was) {
    was = false;
    if (!n) return;
    was = n->isVisible();
    n->setVisible(false);
}

void unhide(CCNode* n, bool was) {
    if (n && was) n->setVisible(true);
}

void zoomBy(float f) {
    g.target = util::clamp(g.target * f, 1.f, kMaxZoom);
    g.moved = true;
}

}  // namespace

bool active() { return g.on; }

void toggle() {
    if (g.on) {
        leave();
        return;
    }
    PlayLayer* pl = hacks::playLayer();
    if (!pl) {
        overlay::toast("Open a level first, then press the photo key.", overlay::Info);
        return;
    }
    if (predictor::active() || render::active()) {
        overlay::toast("Photo mode can't start while the bot or the video maker is busy.", overlay::Info);
        return;
    }
    if (pl->m_isPaused) {
        overlay::toast("Unpause the level first, then press the photo key.", overlay::Info);
        return;
    }
    auto& c = cfg();
    g = State{};
    g.on = true;
    g.pl = pl;
    g.sx0 = pl->getScaleX();
    g.sy0 = pl->getScaleY();
    g.pos0 = pl->getPosition();
    CCSize w = win();
    g.center = ccp(w.width * 0.5f, w.height * 0.5f);
    hide(pl->m_uiLayer, g.uiVis);
    hide(pl->m_progressBar, g.barVis);
    hide(pl->m_percentageLabel, g.pctVis);
    hide(pl->m_attemptLabel, g.attVis);
    if (auto mg = musicGroup()) {
        bool paused = false;
        if (mg->getPaused(&paused) == FMOD_OK) {
            g.musicWasPaused = paused;
            if (!paused && mg->setPaused(true) == FMOD_OK) g.pausedMusic = true;
        }
    }
    g.visionBefore = c.vision;
    g.styleBefore = c.visionStyle;
    g.style = -1;
    g.applied = -1;
    if (gui::isOpen()) gui::toggle();
    overlay::toast("Photo mode: the level is frozen. Enter saves a photo, Esc leaves.", overlay::Info);
}

void leave() {
    if (!g.on) return;
    PlayLayer* pl = g.pl;
    if (pl && pl == hacks::playLayer()) {
        pl->m_queuedButtons.clear();
        pl->setScaleX(g.sx0);
        pl->setScaleY(g.sy0);
        pl->setPosition(g.pos0);
        unhide(pl->m_uiLayer, g.uiVis);
        unhide(pl->m_progressBar, g.barVis);
        unhide(pl->m_percentageLabel, g.pctVis);
        unhide(pl->m_attemptLabel, g.attVis);
    }
    if (g.pausedMusic)
        if (auto mg = musicGroup()) mg->setPaused(false);
    if (!g.keep) {
        cfg().vision = g.visionBefore;
        cfg().visionStyle = g.styleBefore;
    } else {
        saveConfig();
    }
    g.on = false;
    g.pl = nullptr;
}

void onLevelGone() {
    if (!g.on) return;
    // the level is closing: just put the settings back (the level itself is going away)
    if (g.pausedMusic)
        if (auto mg = musicGroup()) mg->setPaused(false);
    if (!g.keep) {
        cfg().vision = g.visionBefore;
        cfg().visionStyle = g.styleBefore;
    }
    g.on = false;
    g.pl = nullptr;
}

bool key(int k, bool down, bool repeat) {
    if (!g.on) return false;
    auto const& c = cfg();
    // these keep doing their normal job
    if (k == c.menuKey || k == c.clipKey || k == c.screenshotKey || k == c.visionKey) return false;
    int dir = -1;
    switch (k) {
        case 'A': case 0x25: dir = 0; break;  // left
        case 'D': case 0x27: dir = 1; break;  // right
        case 'W': case 0x26: dir = 2; break;  // up
        case 'S': case 0x28: dir = 3; break;  // down
        default: break;
    }
    if (dir >= 0) {
        g.held[dir] = down;
        return true;
    }
    if (!down) return true;
    if (k == c.photoKey && !repeat) {
        leave();
        return true;
    }
    switch (k) {
        case 'Q': case 0xBD: case 0x6D: zoomBy(1.f / 1.2f); break;  // Q, -, numpad -
        case 'E': case 0xBB: case 0x6B: zoomBy(1.2f); break;        // E, =, numpad +
        case 0x0D: if (!repeat) save(); break;                      // Enter
        case 'H': if (!repeat) g.barHidden = !g.barHidden; break;
        case 'R': if (!repeat) resetView(); break;
        case 0x1B: if (!repeat) leave(); break;                     // Esc
        default: break;
    }
    return true;  // the level doesn't get any other keys while frozen
}

void tick(float dt) {
    if (!g.on) return;
    PlayLayer* pl = hacks::playLayer();
    if (!pl || pl != g.pl) {
        onLevelGone();
        return;
    }
    if (dt <= 0.f || dt > 0.5f) dt = 1.f / 60.f;
    pl->m_queuedButtons.clear();  // clicks while frozen (dragging the picture) must not jump later
    // mouse: drag to move, wheel to zoom (only when it's not over a sketch window)
    if (ImGui::GetCurrentContext()) {
        auto& io = ImGui::GetIO();
        if (!io.WantCaptureMouse && io.DisplaySize.x > 0.f) {
            CCSize w = win();
            float k = w.width / io.DisplaySize.x;  // screen pixels -> game points
            if (io.MouseWheel != 0.f) {
                // zoom toward the mouse
                CCPoint m = ccp(io.MousePos.x * k, w.height - io.MousePos.y * k);
                CCPoint under = ccp(g.center.x + (m.x - w.width * 0.5f) / g.zoom, g.center.y + (m.y - w.height * 0.5f) / g.zoom);
                float nz = util::clamp(g.zoom * std::pow(1.15f, io.MouseWheel), 1.f, kMaxZoom);
                g.zoom = g.target = nz;
                g.center = ccp(under.x - (m.x - w.width * 0.5f) / nz, under.y - (m.y - w.height * 0.5f) / nz);
                g.moved = true;
            }
            if (ImGui::IsMouseDragging(0, 2.f)) {
                g.center.x -= io.MouseDelta.x * k / g.zoom;
                g.center.y += io.MouseDelta.y * k / g.zoom;
                g.moved = true;
            }
        }
    }
    float speed = 420.f / g.zoom;
    if (g.held[0]) g.center.x -= speed * dt;
    if (g.held[1]) g.center.x += speed * dt;
    if (g.held[2]) g.center.y += speed * dt;
    if (g.held[3]) g.center.y -= speed * dt;
    g.zoom += (g.target - g.zoom) * util::minv(1.f, dt * 12.f);
    applyCamera();
    applyStyle();
}

void resetView() {
    CCSize w = win();
    g.zoom = g.target = 1.f;
    g.center = ccp(w.width * 0.5f, w.height * 0.5f);
    applyCamera();
}

std::string folder() { return util::pathStr(paths::save() / "photos"); }

void save() {
    if (!g.on) return;
    if (g_saving.load()) {
        overlay::toast("Still saving the last photo...", overlay::Info);
        return;
    }
    static constexpr float kScales[3] = {1.f, 2.f, 4.f};
    float scale = kScales[util::clamp(cfg().photoScale, 0, 2)];
    std::vector<uint8_t> rgb;
    int w = 0, h = 0;
    applyCamera();
    applyStyle();
    if (!render::grabScene(scale, rgb, w, h)) {
        overlay::toast("Couldn't take the photo.", overlay::Bad);
        return;
    }
    std::string name = "level";
    if (g.pl && g.pl->m_level) name = g.pl->m_level->m_levelName.c_str();
    std::time_t tt = std::time(nullptr);
    std::tm tmv = util::localTime(tt);
    char ts[32];
    std::strftime(ts, sizeof(ts), "%Y-%m-%d_%H-%M-%S", &tmv);
    auto dir = paths::save() / "photos";
    auto path = dir / util::u8path(util::safeFileName(name) + "_" + ts + ".png");
    g_saving = true;
    overlay::toast("Saving photo...", overlay::Info);
    std::thread([rgb = std::move(rgb), w, h, dir, path]() {
        auto bytes = png::encodeRgb(rgb.data(), w, h, true);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        bool ok = false;
        {
            std::ofstream o(path, std::ios::binary | std::ios::trunc);
            if (o) {
                o.write(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
                ok = static_cast<bool>(o);
            }
        }
        char b[96];
        if (ok) std::snprintf(b, sizeof(b), "Photo saved (%d x %d)", w, h);
        else std::snprintf(b, sizeof(b), "Couldn't save the photo.");
        overlay::toast(b, ok ? overlay::Good : overlay::Bad);
        g_saving = false;
    }).detach();
}

float* zoomTarget() { return &g.target; }
int* style() { return &g.style; }
bool* keepStyle() { return &g.keep; }
bool barHidden() { return g.barHidden; }
void setBarHidden(bool hidden) { g.barHidden = hidden; }
bool saving() { return g_saving.load(); }

}  // namespace photo
