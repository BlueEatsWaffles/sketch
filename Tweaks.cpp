#include "Tweaks.hpp"
#include "Config.hpp"
#include "Hacks.hpp"
#include "Overlay.hpp"
#include "Paths.hpp"
#include "Render.hpp"
#include "Util.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/utils/web.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <filesystem>
#include <system_error>

using namespace geode::prelude;

// timeBeginPeriod / timeEndPeriod live in winmm.dll; asked for by name so no extra .lib is needed
namespace {
using TimePeriodFn = unsigned (*)(unsigned);  // (64-bit Windows has one calling convention)
TimePeriodFn winmm(char const* name) {
    static HMODULE m = LoadLibraryA("winmm.dll");
    return m ? reinterpret_cast<TimePeriodFn>(GetProcAddress(m, name)) : nullptr;
}
}  // namespace

namespace tweaks {

namespace {

constexpr char const* kCbfId = "syzzi.click_between_frames";

// songs waiting to be deleted (the game may still be holding the file for a moment)
struct Pending {
    std::filesystem::path path;
    float wait = 0.f;
    int tries = 0;
};
std::vector<Pending> g_delete;
bool g_boostOn = false;

bool isOrb(GameObjectType t) {
    switch (t) {
        case GameObjectType::YellowJumpRing:
        case GameObjectType::PinkJumpRing:
        case GameObjectType::GravityRing:
        case GameObjectType::GreenRing:
        case GameObjectType::DropRing:
        case GameObjectType::RedJumpRing:
        case GameObjectType::CustomRing:
        case GameObjectType::DashRing:
        case GameObjectType::GravityDashRing:
        case GameObjectType::SpiderOrb:
            return true;
        default:
            return false;
    }
}

}  // namespace

void tick(float dt) {
    if (cfg().perfBoost != g_boostOn) applyPerformance();
    for (size_t i = 0; i < g_delete.size();) {
        auto& d = g_delete[i];
        d.wait -= dt;
        if (d.wait > 0.f) {
            i++;
            continue;
        }
        std::error_code ec;
        std::filesystem::remove(d.path, ec);
        if (!ec || ++d.tries > 10) {
            g_delete[i] = g_delete.back();
            g_delete.pop_back();
        } else {
            d.wait = 2.f;  // still in use: try again in a bit
            i++;
        }
    }
}

void onLevelStart(PlayLayer* pl) {
    float f = cfg().orbScale;
    if (!pl || std::fabs(f - 1.f) < 0.001f || !pl->m_objects) return;
    for (unsigned i = 0; i < pl->m_objects->count(); i++) {
        auto obj = static_cast<GameObject*>(pl->m_objects->objectAtIndex(i));
        if (obj && isOrb(obj->m_objectType)) obj->setScale(obj->getScale() * f);
    }
}

void onLevelQuit(PlayLayer* pl) {
    if (!cfg().deleteSongs || !pl || !pl->m_level || pl->m_level->m_songID <= 0) return;
    // only GD's own downloaded song file (never a NONG or anything else)
    std::string path = render::songPath(pl);
    if (path.empty()) return;
    auto p = util::u8path(path);
    std::error_code ec;
    auto gd = std::filesystem::weakly_canonical(paths::gdSave(), ec);
    auto parent = std::filesystem::weakly_canonical(p.parent_path(), ec);
    if (ec || parent != gd || p.stem() != std::to_string(pl->m_level->m_songID)) return;
    g_delete.push_back({p, 3.f, 0});
}

void applyPerformance() {
    g_boostOn = cfg().perfBoost;
    // the game gets the computer's attention first, and Windows' timer ticks every 1 ms (smoother frames)
    SetPriorityClass(GetCurrentProcess(), g_boostOn ? ABOVE_NORMAL_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
    static bool timer = false;
    if (g_boostOn && !timer) {
        if (auto fn = winmm("timeBeginPeriod")) fn(1);
        timer = true;
    } else if (!g_boostOn && timer) {
        if (auto fn = winmm("timeEndPeriod")) fn(1);
        timer = false;
    }
}

void freeMemory() {
    CCTextureCache::sharedTextureCache()->removeUnusedTextures();
    CCSpriteFrameCache::sharedSpriteFrameCache()->removeUnusedSpriteFrames();
    overlay::toast("Freed the pictures the game wasn't using.", overlay::Good);
}

bool cbfInstalled() { return Loader::get()->getLoadedMod(kCbfId) != nullptr; }

void openCbfSettings() {
    if (auto mod = Loader::get()->getLoadedMod(kCbfId)) openSettingsPopup(mod);
}

void getCbf() { geode::utils::web::openLinkInBrowser("https://geode-sdk.org/mods/syzzi.click_between_frames"); }

std::string texturePackFolder() { return util::pathStr(paths::save() / "texture packs"); }

std::vector<std::string> texturePacks() {
    std::vector<std::string> out;
    std::error_code ec;
    auto dir = paths::save() / "texture packs";
    std::filesystem::create_directories(dir, ec);
    for (auto const& e : std::filesystem::directory_iterator(dir, ec))
        if (e.is_directory(ec)) out.push_back(util::pathStr(e.path().filename()));
    std::sort(out.begin(), out.end());
    return out;
}

void loadTexturePack() {
    std::string name = cfg().texturePack;
    if (name.empty()) return;
    std::error_code ec;
    auto dir = paths::save() / "texture packs" / util::u8path(name);
    if (!std::filesystem::is_directory(dir, ec)) return;
    // the game looks in the pack first, then in its own Resources folder
    CCTexturePack pack;
    pack.m_id = "blueeatswaffles.sketch.pack";
    pack.m_paths = {util::pathStr(dir) + "\\"};
    CCFileUtils::sharedFileUtils()->addTexturePack(pack);
}

void restartGame() {
    saveConfig();
    geode::utils::game::restart(true);
}

std::vector<PathLevel> const& practicePath() {
    static std::vector<PathLevel> const list = {
        {"The Nightmare", "Easy Demon"},      {"The Lightning Road", "Easy Demon"}, {"Demon Park", "Easy Demon"},
        {"Clubstep", "Easy Demon"},           {"Theory of Everything 2", "Easy Demon"},
        {"Deadlocked", "Medium Demon"},       {"Supersonic", "Medium Demon"},       {"Phobos", "Medium Demon"},
        {"Ultra Violence", "Hard Demon"},     {"Nine Circles", "Hard Demon"},       {"Death Moon", "Hard Demon"},
        {"Windy Landscape", "Insane Demon"},  {"HyperSonic", "Insane Demon"},
        {"Cataclysm", "Extreme Demon"},       {"Bloodbath", "Extreme Demon"},       {"Bloodlust", "Extreme Demon"},
        {"Sonic Wave", "Extreme Demon"},      {"Tartarus", "Extreme Demon"},        {"Acheron", "Extreme Demon"},
    };
    return list;
}

bool openLevelSearch(char const* name) {
    if (hacks::playLayer()) return false;
    auto search = GJSearchObject::create(SearchType::Search, std::string(name));
    CCDirector::sharedDirector()->pushScene(CCTransitionFade::create(0.4f, LevelBrowserLayer::scene(search)));
    return true;
}

}  // namespace tweaks

// ---------------------------------------------------------------------------
//  hooks
// ---------------------------------------------------------------------------

// auto song download: opening a level downloads its song if you don't have it yet
class $modify(SKLevelInfo, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        if (cfg().autoSong && level && level->m_songID > 0) {
            auto mdm = MusicDownloadManager::sharedState();
            if (!mdm->isSongDownloaded(level->m_songID)) {
                mdm->downloadSong(level->m_songID);
                overlay::toast("Downloading this level's song...", overlay::Info);
            }
        }
        return true;
    }
};

// no ghost trail
class $modify(SKPlayerGhost, PlayerObject) {
    void toggleGhostEffect(GhostType type) {
        if (cfg().noGhostTrail) type = GhostType::Disabled;
        PlayerObject::toggleGhostEffect(type);
    }
};

// no particles (in levels): they're skipped when drawing, which also saves work on slower PCs
class $modify(SKParticles, CCParticleSystemQuad) {
    void draw() {
        if (cfg().noParticles && hacks::playLayer()) return;
        CCParticleSystemQuad::draw();
    }
};

$on_mod(Loaded) { tweaks::loadTexturePack(); }
