#pragma once
#include <string>
#include <vector>

class PlayLayer;

// ---------------------------------------------------------------------------
//  Little game tweaks (ideas from the sketch Discord):
//  auto song download, delete songs after playing, no ghost trail, no
//  particles, orb size, performance boost, free memory, Click Between Frames,
//  texture packs and the practice path (easy demon -> extreme demon).
// ---------------------------------------------------------------------------
namespace tweaks {

void tick(float dt);                 // every frame
void onLevelStart(PlayLayer* pl);    // the level is built (orb size)
void onLevelQuit(PlayLayer* pl);     // leaving a level (delete its song, if that's on)
void applyPerformance();             // performance boost on/off
void freeMemory();                   // drops pictures the game isn't using right now

// Click Between Frames (another mod): installed? open its settings
bool cbfInstalled();
void openCbfSettings();
void getCbf();

// texture packs: folders in sketch's "texture packs" folder
std::vector<std::string> texturePacks();
std::string texturePackFolder();
void loadTexturePack();              // at startup
void restartGame();

// practice path: famous levels from easy demon to extreme demon
struct PathLevel {
    char const* name;
    char const* tier;
};
std::vector<PathLevel> const& practicePath();
bool openLevelSearch(char const* name);  // false = can't right now (in a level)

}  // namespace tweaks
