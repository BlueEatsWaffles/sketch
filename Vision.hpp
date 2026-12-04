#pragma once
#include <string>

namespace cocos2d {
class CCDrawNode;
}
class PlayerObject;

// Sketch Vision: draws the whole game as a notebook sketch (pencil lines, colored-pencil
// colors, lined paper). Only changes how the game looks.
namespace vision {

void tick(float dt);           // every frame: moves Sketch Vision's clock (wiggle, eraser, star)
void frame();                  // right before the frame is shown: draws the sketch over it
void capture();                // video maker / screenshot: sketch the picture that was just drawn
void reset();                  // let go of all graphics objects (window is being remade)
bool failed();                 // true = couldn't start on this graphics card
std::string const& error();    // why it couldn't start
bool hideInScene(cocos2d::CCDrawNode* node);  // hit borders etc. skip the sketch (drawn crisp on top)

void onDeath(PlayerObject* player);  // icon -> chalk dust, then an eraser wipes the spot
void onWin();                        // gold star sticker
void onClick(PlayerObject* player);  // you clicked: Manga draws speed lines behind you
void onRestart();                    // respawn / restart: icons come back, effects cleared
void onLevelGone();                  // level opened or closed: just forget everything

}  // namespace vision
