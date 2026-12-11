// Hooks into the engine: time (speedhack), keyboard, screen fades, drawing.
#include "Bot.hpp"
#include "Config.hpp"
#include "Gui.hpp"
#include "Hacks.hpp"
#include "Overlay.hpp"
#include "Predict.hpp"
#include "Render.hpp"
#include "Ui.hpp"
#include "Util.hpp"
#include "Vision.hpp"
#include "Visuals.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CCDrawNode.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/CCTransitionFade.hpp>
#include <Geode/modify/GameManager.hpp>

#include <imgui-cocos.hpp>
#include "Clips.hpp"
#include "Tweaks.hpp"
#include "Beat.hpp"
#include "Photo.hpp"
#include "Practice.hpp"
#include "FrameGaps.hpp"

using namespace geode::prelude;

// ---------------------------------------------------------------------------
//  Time: speedhack, lock delta, video maker, per-frame jobs
// ---------------------------------------------------------------------------
class $modify(SKScheduler, CCScheduler) {
    void update(float dt) {
        auto const& c = cfg();
        float realDt = dt;
        bool inLevel = hacks::playLayer() != nullptr;

        if (render::locksTime()) {
            // FFmpeg (or built-in "not real-time"): every frame moves the game by
            // exactly one video frame, so the video is perfectly smooth.
            dt = 1.f / static_cast<float>(render::fps());
        } else {
            // (not while recording the game's sound: that has to run in real time)
            if (c.lockDelta && inLevel && !render::audioPassActive())
                dt = static_cast<float>(CCDirector::sharedDirector()->getAnimationInterval());
            dt *= hacks::speedFactor(inLevel);
        }

        hacks::engineTick(realDt);
        vision::tick(render::locksTime() ? dt : realDt);  // video time while recording
        CCScheduler::update(dt);
        if (render::active()) render::capture(realDt);
        render::tick(realDt);
        clips::tick();
        tweaks::tick(realDt);
        photo::tick(realDt);
        practice::tick(realDt);
        beat::tick(realDt);
        framegaps::frame(realDt);
    }
};

// ---------------------------------------------------------------------------
//  Keyboard: menu key + hotkeys
// ---------------------------------------------------------------------------
namespace {

bool handleKey(int key, bool down, bool repeat) {
    auto& c = cfg();

    // a keybind box is waiting for a key
    if (ui::g_capturingKey) {
        if (down && !repeat) {
            if (key == 0x1B) {
                // Esc = cancel
            } else if (key == 0x08 || key == 0x2E) {
                *ui::g_capturingKey = -1;  // Backspace / Delete = no key
            } else {
                *ui::g_capturingKey = key;
            }
            ui::g_capturingKey = nullptr;
            saveConfig();
        }
        return true;
    }

    // typing in a text box: let ImGui have the keys
    if (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput) return false;
    // photo mode uses the movement keys itself (and keeps them from the frozen level)
    if (photo::active() && photo::key(key, down, repeat)) return true;
    if (key == c.slowmoKey && !repeat) hacks::setSlowHeld(down);  // hold to slow down
    if (!down) return false;

    if (key == c.menuKey && !repeat) {
        gui::toggle();
        return true;
    }

    if (key == c.clipKey && !repeat) {
        clips::save();
        return true;
    }

    if (key == c.screenshotKey && !repeat) {
        std::string path;
        if (render::screenshot(path)) overlay::toast("Screenshot saved", overlay::Good);
        else overlay::toast("Couldn't take a screenshot", overlay::Bad);
        return true;
    }

    if (key == c.photoKey && !repeat) {
        photo::toggle();
        return true;
    }

    if (key == c.frameGapsKey && !repeat) {
        c.frameGaps = !c.frameGaps;
        overlay::toast(c.frameGaps ? "Frame Gaps ON" : "Frame Gaps OFF");
        return true;
    }

    if (key == c.visionKey && !repeat) {
        c.vision = !c.vision;
        overlay::toast(c.vision ? "Sketch Vision ON" : "Sketch Vision OFF");
        return true;
    }

    auto pl = hacks::playLayer();
    if (!pl) return false;
    if (predictor::active()) return false;  // the Predict bot is busy - no hotkeys

    if (key == c.hitBordersKey && !repeat) {
        c.hitBorders = !c.hitBorders;
        overlay::toast(c.hitBorders ? "Hit borders ON" : "Hit borders OFF");
        return true;
    }

    if (c.frameStepper && key == c.stepKey) {
        hacks::requestStep();  // holding the key keeps stepping (key repeat)
        return true;
    }
    if (repeat) return false;

    if (key == c.stepToggleKey) {
        c.frameStepper = !c.frameStepper;
        overlay::toast(c.frameStepper ? "Frame stepper ON" : "Frame stepper OFF");
        return true;
    }
    if (key == c.noclipKey) {
        c.noclip = !c.noclip;
        overlay::toast(c.noclip ? "Noclip ON" : "Noclip OFF");
        return true;
    }
    if (key == c.speedKey) {
        c.speedhack = !c.speedhack;
        overlay::toast(c.speedhack ? "Speedhack ON" : "Speedhack OFF");
        return true;
    }
    if (key == c.restartKey) {
        pl->resetLevel();
        return true;
    }
    if (key == c.practiceKey) {
        pl->togglePracticeMode(!pl->m_isPracticeMode);
        return true;
    }
    return false;
}

}  // namespace

class $modify(SKKeyboard, CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool isKeyDown, bool isKeyRepeat, double timestamp) {
        if (isKeyDown && !isKeyRepeat) framegaps::onPhysicalInput();  // a real key (or controller) press
        if (handleKey(static_cast<int>(key), isKeyDown, isKeyRepeat)) return true;
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, isKeyDown, isKeyRepeat, timestamp);
    }
};

// ---------------------------------------------------------------------------
//  No screen fade
// ---------------------------------------------------------------------------
class $modify(SKFade, CCTransitionFade) {
    static CCTransitionFade* create(float duration, CCScene* scene) {
        if (cfg().noTransition) duration = 0.f;
        return CCTransitionFade::create(duration, scene);
    }
};

// ---------------------------------------------------------------------------
//  Custom hitbox colors: recolor the game's hitbox drawing
// ---------------------------------------------------------------------------
class $modify(SKDrawNode, CCDrawNode) {
    bool drawPolygon(CCPoint* verts, unsigned int count, ccColor4F const& fill, float width,
                     ccColor4F const& border, BorderAlignment alignment) {
        if (cfg().hbCustom && visuals::isDebugNode(this)) {
            auto const& c = cfg();
            ccColor4F col = visuals::recolor(border);
            ccColor4F f = col;
            f.a = c.hbFill ? c.hbFillAlpha * col.a : 0.f;
            return CCDrawNode::drawPolygon(verts, count, f, c.borderWidth, col, alignment);
        }
        return CCDrawNode::drawPolygon(verts, count, fill, width, border, alignment);
    }

    bool drawCircle(CCPoint const& pos, float radius, ccColor4F const& fill, float width, ccColor4F const& border,
                    unsigned int segments) {
        if (cfg().hbCustom && visuals::isDebugNode(this)) {
            auto const& c = cfg();
            ccColor4F col = visuals::recolor(border);
            ccColor4F f = col;
            f.a = c.hbFill ? c.hbFillAlpha * col.a : 0.f;
            return CCDrawNode::drawCircle(pos, radius, f, c.borderWidth, col, segments);
        }
        return CCDrawNode::drawCircle(pos, radius, fill, width, border, segments);
    }
};

// ---------------------------------------------------------------------------
//  Unlock all icons & colors
// ---------------------------------------------------------------------------
class $modify(SKGameManager, GameManager) {
    bool isIconUnlocked(int id, IconType type) {
        if (cfg().unlockAll) return true;
        return GameManager::isIconUnlocked(id, type);
    }

    bool isColorUnlocked(int id, UnlockType type) {
        if (cfg().unlockAll) return true;
        return GameManager::isColorUnlocked(id, type);
    }
};
