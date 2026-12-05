#pragma once

// ---------------------------------------------------------------------------
//  Beat drawing: sketch listens to the game's music (the low "boom" part, like
//  kick drums) and finds the beats. Sketch Vision uses them: the lines redraw
//  and thicken on every beat, then calm down again.
// ---------------------------------------------------------------------------
namespace beat {

void tick(float dt);     // every frame: starts / stops listening, fades the pulse
float pulse();           // 1 right on a beat, fading back to 0
unsigned count();        // how many beats so far (the lines redraw on each one)
bool listening();        // true = hooked into the game's sound

}  // namespace beat
