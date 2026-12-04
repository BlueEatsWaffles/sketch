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

std::string const& deviceId();   // this PC's id (scrambled), used by codes and accounts

// ---------------------------------------------------------------------------
//  Dimension Rift (a Sketch Vision look): contact only. Open a ticket in #support,
//  get your own 8-digit code, type it in. Each code works for one person only.
// ---------------------------------------------------------------------------
bool rift();                      // unlocked on this computer
bool riftReady();                 // false until the code server's link is filled in (Unlock.cpp)
void redeemRift(std::string code);
bool riftBusy();                  // waiting for the code server
int riftStatusLevel();            // 2 good, 1 info, 0 problem, -1 nothing to show
std::string const& riftStatusText();

}  // namespace unlock
