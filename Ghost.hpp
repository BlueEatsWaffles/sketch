#pragma once
#include <string>

class PlayLayer;

// ---------------------------------------------------------------------------
//  Ghost race: sketch remembers your best run on each level (from the start,
//  normal mode, no cheats). Next time, a see-through copy of your icon plays
//  that run next to you, so you can race it.
// ---------------------------------------------------------------------------
namespace ghost {

void forgetLevel();                // a level is about to open
void ensureLevel(PlayLayer* pl);   // loads this level's best run (once)
void onReset(PlayLayer* pl);       // a new attempt
void afterTick(PlayLayer* pl);     // every physics step: record you, move the ghost
void onDeath(PlayLayer* pl);
void onComplete(PlayLayer* pl);
void onQuit(PlayLayer* pl);

bool has();                 // this level has a ghost
float bestPercent();        // how far the ghost got
bool bestCompleted();       // the ghost beat the level
float bestSeconds();        // how long the ghost's run was
std::string raceText();     // "0.42 s ahead of your ghost" ("" = nothing to show)
void clear();               // delete this level's ghost

}  // namespace ghost
