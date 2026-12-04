#pragma once
#include <string>

// ---------------------------------------------------------------------------
//  Instant replay: sketch quietly records the game in the background (the
//  graphics chip does the work, the video waits on disk, not in memory).
//  Press the clip key and the last 30 s / 1 / 2 / 5 minutes become one video.
//  Real gameplay, real time, game sound + microphone. If a hack is on, the
//  clip gets a "CHEATS ON" stamp burned in.
//
//  Also Light mode: sketch notices a slower PC and turns its heavy stuff down.
// ---------------------------------------------------------------------------
namespace clips {

void frame();          // the game's picture is done (before the menu draws): maybe grab it
void tick();           // every frame: start / stop, saved-clip messages
void save();           // the clip key
bool recording();
std::string status();  // for the menu
std::string folder();  // where clips go
void reset();          // window remade: forget GL things
void onQuit();

void setLight(bool on);  // turns Light mode on/off (and the heavy menu effects off)

}  // namespace clips
