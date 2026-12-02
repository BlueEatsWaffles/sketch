#pragma once
#include "Config.hpp"

#include <imgui-cocos.hpp>

#include <cstdint>

namespace ui {

// The Black Hole page: space clouds and stars bend around the hole, stars fall in and
// stretch like spaghetti, a torn-apart star streams into the glowing disk (inside spins
// faster than outside, with hot spots racing round), light curls over the top, jets
// shoot out, gravity ripples roll outwards, and every few seconds a comet gets eaten
// with a flash. Moving the mouse tilts the disk and shifts the stars (3D feel).
//   k     = size scale (1 on the menu page, small on the theme cards)
//   time  = seconds (makes it move)
//   alpha = how strong (pattern strength x fade)
//   look  = where the mouse is, -1..1 from the middle (0,0 = still)
void blackHole(ImDrawList* dl, ImVec2 a, ImVec2 b, ThemeColors const& t, float k, float time, float alpha,
               ImVec2 look = ImVec2(0.f, 0.f));

// A tiny black hole (used as a button icon and as the page marker).
void miniHole(ImDrawList* dl, ImVec2 center, float radius, ThemeColors const& t, float time, float alpha = 1.f);

// Black Hole side buttons: deep space inside, stars that streak when you hover,
// light shining in from the page, and a spark running round the edge.
//   lit = 0 normal .. 1 picked, hover = 0..1
void blackHoleTab(ImDrawList* dl, ImVec2 a, ImVec2 b, ThemeColors const& t, float k, float time, float lit, float hover,
                  uint32_t seed, float rounding);

// Sparks pulled out of the picked button into the black hole marker on the page edge.
void blackHoleInflow(ImDrawList* dl, ImVec2 a, ImVec2 b, ImVec2 target, ThemeColors const& t, float k, float time);

}  // namespace ui
