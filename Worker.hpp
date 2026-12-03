#pragma once
#include <functional>

// ---------------------------------------------------------------------------
//  Worker: runs one long job a little bit every frame, so the game never
//  freezes (Pathfinder can need minutes of thinking on hard parts).
//
//  The job runs on its own stack (a Windows "fiber"), on the game's own
//  thread, so it can still touch the game safely. Each frame the game calls
//  resume(); the job runs until its time is up and then pauses right where it
//  is (inside pace() / breathe()) until the next frame.
// ---------------------------------------------------------------------------
namespace worker {

struct Cancelled {};  // thrown inside the job when it's being stopped (caught by the worker)

bool start(std::function<void()> job);  // queue a job (false if one is already running / no worker)
bool running();                         // the job isn't finished yet
bool failed();                          // the last job ended with an error instead of finishing
void resume(double seconds);            // from the game: let the job run for about this long
void cancel();                          // from the game: stop the job (it unwinds at its next pause point)

// From inside the job:
bool onWorker();
bool late();     // the time for this frame is up
void pace();     // pauses here if the frame's time is well past (call after every heavy thing)
void breathe();  // pauses here if the frame's time is up (call between big steps)

}  // namespace worker
