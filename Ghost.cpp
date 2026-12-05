#include "Ghost.hpp"
#include "Bot.hpp"
#include "Config.hpp"
#include "Hacks.hpp"
#include "Overlay.hpp"
#include "Paths.hpp"
#include "Predict.hpp"
#include "Util.hpp"

#include <Geode/Geode.hpp>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>

using namespace geode::prelude;

namespace ghost {

namespace {

constexpr double kTps = 240.0;                 // physics steps per second in GD 2.2
constexpr size_t kMaxFrames = 240u * 60u * 20u; // 20 minutes is plenty
constexpr uint32_t kMagic = 0x48474B53u;        // "SKGH"
constexpr uint32_t kVersion = 1;

enum Mode : uint8_t { MCube = 0, MShip, MBall, MUfo, MWave, MRobot, MSpider, MSwing };
enum Flag : uint8_t { FMini = 1, FUpside = 2, FHidden = 4 };

struct Frame {
    float x = 0.f, y = 0.f, rot = 0.f;
    uint8_t mode = 0, flags = 0, pad1 = 0, pad2 = 0;
};
static_assert(sizeof(Frame) == 16, "ghost frames are saved as 16 bytes");

struct Run {
    std::vector<Frame> frames;
    bool completed = false;
    bool platformer = false;
    float percent = 0.f;
};

Run g_best;                  // the ghost
bool g_have = false;
std::string g_key;           // this level's file name
PlayLayer* g_pl = nullptr;

// the attempt being recorded
Run g_run;
bool g_recording = false;
bool g_tainted = false;      // a hack or the bot was on
long long g_lastTick = -1;

// the see-through icon
SimplePlayer* g_spr = nullptr;
int g_sprMode = -1;
int g_sprColors = -1;
size_t g_cursor = 0;         // race: how far along the ghost we've looked

std::filesystem::path folder() { return paths::save() / "ghosts"; }
std::filesystem::path fileFor(std::string const& key) { return folder() / util::u8path(key + ".ghost"); }

std::string levelKey(GJGameLevel* lv) {
    int id = lv->m_levelID.value();
    if (id > 0) return "id" + std::to_string(id);
    return "local-" + util::safeFileName(lv->m_levelName.c_str());
}

bool load(std::filesystem::path const& p, Run& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    uint32_t head[3] = {};
    in.read(reinterpret_cast<char*>(head), sizeof(head));
    if (!in || head[0] != kMagic || head[1] != kVersion || head[2] == 0 || head[2] > kMaxFrames) return false;
    uint8_t info[4] = {};
    float pct = 0.f;
    in.read(reinterpret_cast<char*>(info), sizeof(info));
    in.read(reinterpret_cast<char*>(&pct), sizeof(pct));
    if (!in) return false;
    out.frames.resize(head[2]);
    in.read(reinterpret_cast<char*>(out.frames.data()), static_cast<std::streamsize>(out.frames.size() * sizeof(Frame)));
    if (!in) return false;
    out.completed = info[0] != 0;
    out.platformer = info[1] != 0;
    out.percent = util::clamp(pct, 0.f, 100.f);
    return true;
}

void saveAsync(std::string key, Run run) {
    std::thread([key = std::move(key), run = std::move(run)]() {
        std::error_code ec;
        std::filesystem::create_directories(folder(), ec);
        auto path = fileFor(key);
        auto tmp = folder() / util::u8path(key + ".tmp");
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return;
            uint32_t head[3] = {kMagic, kVersion, static_cast<uint32_t>(run.frames.size())};
            uint8_t info[4] = {static_cast<uint8_t>(run.completed ? 1 : 0), static_cast<uint8_t>(run.platformer ? 1 : 0), 0, 0};
            out.write(reinterpret_cast<char const*>(head), sizeof(head));
            out.write(reinterpret_cast<char const*>(info), sizeof(info));
            out.write(reinterpret_cast<char const*>(&run.percent), sizeof(run.percent));
            out.write(reinterpret_cast<char const*>(run.frames.data()), static_cast<std::streamsize>(run.frames.size() * sizeof(Frame)));
            if (!out) return;
        }
        std::filesystem::rename(tmp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            std::filesystem::rename(tmp, path, ec);
        }
    }).detach();
}

uint8_t modeOf(PlayerObject* p) {
    if (p->m_isShip) return MShip;
    if (p->m_isBall) return MBall;
    if (p->m_isBird) return MUfo;
    if (p->m_isDart) return MWave;
    if (p->m_isRobot) return MRobot;
    if (p->m_isSpider) return MSpider;
    if (p->m_isSwing) return MSwing;
    return MCube;
}

IconType iconFor(int mode) {
    switch (mode) {
        case MShip: return IconType::Ship;
        case MBall: return IconType::Ball;
        case MUfo: return IconType::Ufo;
        case MWave: return IconType::Wave;
        case MRobot: return IconType::Robot;
        case MSpider: return IconType::Spider;
        case MSwing: return IconType::Swing;
        default: return IconType::Cube;
    }
}

bool cheatingNow() {
    return hacks::cheating() || bot::state() == bot::State::Play || std::fabs(hacks::speedFactor(true) - 1.f) > 0.001f;
}

void hideSprite() {
    if (g_spr) g_spr->setVisible(false);
}

void applyLook() {
    if (!g_spr) return;
    auto const& c = cfg();
    int colors = c.ghostMyColors ? 1 : 0;
    auto gm = GameManager::get();
    if (colors) {
        g_spr->setColor(gm->colorForIdx(gm->getPlayerColor()));
        g_spr->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
    } else {
        g_spr->setColor(ccColor3B{235, 240, 255});
        g_spr->setSecondColor(ccColor3B{170, 180, 200});
    }
    g_spr->setOpacity(static_cast<GLubyte>(util::clamp(c.ghostAlpha, 0.1f, 1.f) * 255.f));
    g_sprColors = colors;
}

void placeSprite(PlayLayer* pl, Frame const& f) {
    if (!g_spr) {
        if (!pl->m_objectLayer) return;
        auto gm = GameManager::get();
        g_spr = SimplePlayer::create(gm->activeIconForType(IconType::Cube));
        if (!g_spr) return;
        pl->m_objectLayer->addChild(g_spr, 1000);
        g_sprMode = -1;
        g_sprColors = -1;
    }
    if (f.mode != g_sprMode) {
        IconType type = iconFor(f.mode);
        g_spr->updatePlayerFrame(GameManager::get()->activeIconForType(type), type);
        g_sprMode = f.mode;
        applyLook();  // a new frame can reset the colors
    }
    if (g_sprColors != (cfg().ghostMyColors ? 1 : 0)) applyLook();
    g_spr->setOpacity(static_cast<GLubyte>(util::clamp(cfg().ghostAlpha, 0.1f, 1.f) * 255.f));
    float s = (f.flags & FMini) ? 0.6f : 1.f;
    bool flip = (f.flags & FUpside) && f.mode != MCube && f.mode != MBall;
    g_spr->setScaleX(s);
    g_spr->setScaleY(flip ? -s : s);
    g_spr->setRotation(f.rot);
    g_spr->setPosition(ccp(f.x, f.y));
    g_spr->setVisible(!(f.flags & FHidden));
}

void finish(PlayLayer* pl, bool completed) {
    if (!g_recording) return;
    g_recording = false;
    if (g_tainted || cheatingNow() || g_run.frames.size() < 240) return;  // cheats, or under a second
    g_run.completed = completed;
    g_run.platformer = pl->m_isPlatformer;
    g_run.percent = completed ? 100.f : util::clamp(pl->getCurrentPercent(), 0.f, 100.f);

    bool better = false;
    if (!g_have) better = true;
    else if (completed && !g_best.completed) better = true;
    else if (completed && g_best.completed) better = g_run.frames.size() < g_best.frames.size();
    else if (!completed && !g_best.completed && !g_run.platformer) better = g_run.percent > g_best.percent + 0.01f;
    if (!better || g_key.empty()) return;

    g_best = g_run;
    g_have = true;
    saveAsync(g_key, g_best);
    char b[120];
    if (completed)
        std::snprintf(b, sizeof(b), "New ghost saved: your %.2f s win", static_cast<double>(g_best.frames.size()) / kTps);
    else
        std::snprintf(b, sizeof(b), "New ghost saved: %.0f%%", g_best.percent);
    overlay::toast(b, overlay::Good);
}

}  // namespace

void forgetLevel() {
    g_spr = nullptr;  // the old icon went away with the old level
    g_pl = nullptr;
    g_recording = false;
}

void ensureLevel(PlayLayer* pl) {
    if (!pl || pl == g_pl) return;
    forgetLevel();
    g_pl = pl;
    g_have = false;
    g_best = Run{};
    g_key.clear();
    if (!pl->m_level) return;
    g_key = levelKey(pl->m_level);
    g_have = load(fileFor(g_key), g_best);
}

void onReset(PlayLayer* pl) {
    ensureLevel(pl);
    if (pl != g_pl) return;
    g_recording = false;
    g_cursor = 0;
    g_lastTick = -1;
    if (predictor::active() || !cfg().ghostOn) return;
    if (pl->m_isPracticeMode) return;  // only runs from the very start
    g_recording = true;
    g_tainted = cheatingNow();
    g_run = Run{};
    g_run.frames.reserve(g_have ? g_best.frames.size() + 240u : 240u * 60u);
}

void afterTick(PlayLayer* pl) {
    if (pl != g_pl) return;
    if (predictor::active()) {
        hideSprite();
        return;
    }
    long long tick = static_cast<long long>(pl->m_gameState.m_currentProgress);
    PlayerObject* p = pl->m_player1;

    // record your run
    if (g_recording) {
        if (pl->m_isPracticeMode || !cfg().ghostOn) g_recording = false;
        else if (cheatingNow()) g_tainted = true;
    }
    if (g_recording && p && !p->m_isDead && tick != g_lastTick) {
        if (tick < g_lastTick || tick < 0 || static_cast<size_t>(tick) >= kMaxFrames) {
            g_recording = false;  // went backwards (or way too long): not a clean run
        } else {
            Frame f;
            f.x = p->getPositionX();
            f.y = p->getPositionY();
            f.rot = p->getRotation();
            f.mode = modeOf(p);
            f.flags = static_cast<uint8_t>((p->m_vehicleSize < 0.99f ? FMini : 0) | (p->m_isUpsideDown ? FUpside : 0) |
                                           (p->isVisible() ? 0 : FHidden));
            auto& fr = g_run.frames;
            size_t at = static_cast<size_t>(tick);
            while (fr.size() < at) fr.push_back(fr.empty() ? f : fr.back());  // fill any skipped steps
            if (fr.size() == at) fr.push_back(f);
            else fr[at] = f;
            g_lastTick = tick;
        }
    }

    // move the ghost
    auto const& c = cfg();
    bool show = c.ghostOn && g_have && !g_best.frames.empty() && (!pl->m_isPracticeMode || c.ghostPractice) && tick >= 0 &&
                static_cast<size_t>(tick) < g_best.frames.size();
    if (!show) {
        hideSprite();
        return;
    }
    placeSprite(pl, g_best.frames[static_cast<size_t>(tick)]);
}

void onDeath(PlayLayer* pl) {
    if (pl == g_pl) finish(pl, false);
}

void onComplete(PlayLayer* pl) {
    if (pl == g_pl) finish(pl, true);
}

void onQuit(PlayLayer* pl) {
    if (pl != g_pl) return;
    g_recording = false;
    g_spr = nullptr;
    g_pl = nullptr;
}

bool has() { return g_have && !g_best.frames.empty(); }
float bestPercent() { return g_have ? g_best.percent : 0.f; }
bool bestCompleted() { return g_have && g_best.completed; }
float bestSeconds() { return g_have ? static_cast<float>(static_cast<double>(g_best.frames.size()) / kTps) : 0.f; }

std::string raceText() {
    auto const& c = cfg();
    PlayLayer* pl = hacks::playLayer();
    if (!c.ghostOn || !c.ghostRace || !has() || !pl || pl != g_pl || pl->m_isPlatformer || g_best.platformer) return {};
    if (pl->m_isPracticeMode || predictor::active()) return {};
    PlayerObject* p = pl->m_player1;
    if (!p || p->m_isDead) return {};
    long long tick = static_cast<long long>(pl->m_gameState.m_currentProgress);
    if (tick < 60) return {};  // not in the first quarter second
    float x = p->getPositionX();
    auto const& f = g_best.frames;
    if (g_cursor > f.size()) g_cursor = 0;
    while (g_cursor > 0 && f[g_cursor - 1].x >= x) g_cursor--;  // (you went back: look back too)
    while (g_cursor < f.size() && f[g_cursor].x < x) g_cursor++;
    char b[96];
    if (g_cursor >= f.size()) {
        if (g_best.completed) return {};
        std::snprintf(b, sizeof(b), "Past your ghost (%.0f%%)!", g_best.percent);
        return b;
    }
    double diff = (static_cast<double>(g_cursor) - static_cast<double>(tick)) / kTps;  // + = you got here first
    if (std::fabs(diff) < 0.005) return "Ghost: tied";
    std::snprintf(b, sizeof(b), "Ghost: %.2f s %s", std::fabs(diff), diff > 0.0 ? "ahead" : "behind");
    return b;
}

void clear() {
    g_have = false;
    g_best = Run{};
    hideSprite();
    if (g_key.empty()) return;
    std::error_code ec;
    std::filesystem::remove(fileFor(g_key), ec);
}

}  // namespace ghost
