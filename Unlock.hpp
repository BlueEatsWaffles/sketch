#pragma once
#include <string>

// ---------------------------------------------------------------------------
//  Black Hole theme: free! Join the sketch Discord, get the code, type it in.
// ---------------------------------------------------------------------------
namespace unlock {

bool blackHole();             // unlocked on this computer
bool discordReady();          // false until the Discord invite link is filled in (Unlock.cpp)
void openDiscord();           // opens the sketch Discord server

// Test drive: shows Black Hole for a few seconds, then fades back.
void startPreview(float seconds);
bool previewing();
float previewLeft();

// Checks the code from the Discord. The answer shows up in status*.
void check(std::string code);
int statusLevel();                // 2 good, 1 info, 0 problem, -1 nothing to show
std::string const& statusText();

}  // namespace unlock
