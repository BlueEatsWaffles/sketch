#pragma once
#include <string>

// Sketch Vision: draws the whole game as a notebook sketch (pencil lines, colored-pencil
// colors, lined paper). Only changes how the game looks.
namespace vision {

void frame();                  // called right before the frame is shown (draws the sketch over it)
void reset();                  // let go of all graphics objects (window is being remade)
bool failed();                 // true = couldn't start on this graphics card
std::string const& error();    // why it couldn't start

}  // namespace vision
