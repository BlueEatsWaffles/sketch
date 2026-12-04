#pragma once
#include <cstdint>
#include <string>

// ---------------------------------------------------------------------------
//  Instant replay, the Windows part (no Geode here): keeps the last few minutes
//  of the game as small 10-second video pieces on disk (Windows' own H.264
//  encoder, on the graphics chip if it has one), and glues the newest pieces
//  into one .mp4 when you press the clip key. Game sound + microphone.
// ---------------------------------------------------------------------------
namespace clipenc {

struct Settings {
    std::string folder;        // where the 10-second pieces live (UTF-8)
    int width = 1280, height = 720, fps = 30;
    unsigned bitrate = 4000000;
    int keepSeconds = 120;     // how far back a clip goes
    bool gameSound = true;
    double gameLatency = 0.0;  // the game's sound is mixed this far ahead of when you hear it
    bool mic = false;
    float gameVolume = 1.f, micVolume = 1.f;
};

bool start(Settings const& s, std::string& err);
void stop();
bool running();
std::string lastError();   // something went wrong on the recording thread (empty = fine)
bool micWorking();         // the microphone is being recorded

double now();              // seconds on the recording clock

// A picture of the game: BGRA, bottom row first, exactly width x height.
// cheating = burn a "CHEATS ON" stamp into it, so clips can't hide hacks.
bool wantsFrame();
void pushFrame(uint8_t const* bgra, double time, bool cheating);

// The game's own sound (from FMOD's mixer thread).
void pushGameSound(float const* in, unsigned frames, int channels, int rate);

// Glue the last keepSeconds into one .mp4 (in the background).
void saveClip(std::string const& pathUtf8);
int saveState();           // 0 nothing, 1 saving, 2 saved, 3 failed
std::string saveMessage(); // where it went, or what went wrong
void clearSaveState();

}  // namespace clipenc
