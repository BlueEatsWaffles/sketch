#pragma once
// ---------------------------------------------------------------------------
//  Frame Gaps (v1.51): shows how much room you have to survive.
//   - the level gets washed red
//   - green band = everywhere your hitbox can be and still get through
//     (wide = forgiving, a thin sliver = almost frame perfect)
//   - blue = the path you actually took, blue square = your hitbox (two in dual)
//  The guessing runs on its own thread (FrameGapsCore.hpp is the brain);
//  Sketch Vision's drawing code paints the look (Vision.cpp).
// ---------------------------------------------------------------------------
#include <Geode/Geode.hpp>

#include <string>
#include <vector>

namespace framegaps {

void onLevelEnter();
void onReset(PlayLayer* pl);
void onDeath(PlayLayer* pl, PlayerObject* who);
void onQuit();
void onButton(PlayLayer* pl, bool down, int button, bool isPlayer1);
void onPhysicalInput();          // any real key / controller press (to tell you apart from a macro)
void onLevelComplete(PlayLayer* pl);
void afterTick(PlayLayer* pl);   // every physics tick
void frame(float dt);            // every frame

// Should the Frame Gaps look be drawn right now (on, in a normal level)?
bool wantLook();
// The shapes to fill, as triangles in screen terms (-1..1), and how many
// screen pixels one game unit is (for line widths). False = nothing to draw.
bool maskShapes(std::vector<float>& band, std::vector<float>& path, float& unitPerPoint);
// the hitbox squares (drawn crisp on top, like hit borders)
bool isOverlayNode(cocos2d::CCDrawNode* node);
void overlayNodes(std::vector<cocos2d::CCNode*>& out);

// for the menu
std::string status();
bool platformerLevel();
bool saveReport(std::string& where);  // writes "frame gaps report.txt" (to help fix the physics)
void forgetPhysics();                 // throw away what it learned
void saveLearned();                   // keep what it learned for next time (on exit)
// Macros: when one plays (sketch's bot or any other mod menu's), its run is recorded and the
// whole level's frame gaps are made from it, so they're ready when you play it yourself.
std::string macroStatus();
bool hasSaved();
void deleteSaved();

}  // namespace framegaps
