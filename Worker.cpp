#include "Worker.hpp"

#include <chrono>
#include <exception>

#ifdef _WIN32
#include <Windows.h>
#else
#include <ucontext.h>  // only used to test this on Linux

#include <vector>
#endif

namespace worker {

namespace {

using Clock = std::chrono::steady_clock;

std::function<void()> g_job;
bool g_running = false;
bool g_cancel = false;
bool g_onWorker = false;
bool g_failed = false;
Clock::time_point g_soft{};  // pause at the next good spot after this
Clock::time_point g_hard{};  // pause anywhere after this

void loop();

#ifdef _WIN32
void* g_main = nullptr;
void* g_fiber = nullptr;

void CALLBACK entry(void*) { loop(); }

bool make() {
    if (g_fiber) return true;
    if (!IsThreadAFiber() && !ConvertThreadToFiber(nullptr)) return false;
    // the game's own code runs on this stack too, so give it plenty of room
    g_fiber = CreateFiberEx(64 * 1024, 8 * 1024 * 1024, FIBER_FLAG_FLOAT_SWITCH, entry, nullptr);
    return g_fiber != nullptr;
}

void toWorker() {
    g_main = GetCurrentFiber();
    SwitchToFiber(g_fiber);
}

void toMain() { SwitchToFiber(g_main); }
#else
ucontext_t g_mainCtx;
ucontext_t g_workCtx;
std::vector<char> g_stack;
bool g_made = false;

void entryU() { loop(); }

bool make() {
    if (g_made) return true;
    g_stack.resize(8 * 1024 * 1024);
    if (getcontext(&g_workCtx) != 0) return false;
    g_workCtx.uc_stack.ss_sp = g_stack.data();
    g_workCtx.uc_stack.ss_size = g_stack.size();
    g_workCtx.uc_link = nullptr;
    makecontext(&g_workCtx, entryU, 0);
    g_made = true;
    return true;
}

void toWorker() { swapcontext(&g_mainCtx, &g_workCtx); }
void toMain() { swapcontext(&g_workCtx, &g_mainCtx); }
#endif

// The worker's whole life: run a job, report back, wait for the next one.
void loop() {
    for (;;) {
        if (g_job && !g_cancel) {
            try {
                g_job();
            } catch (Cancelled const&) {
            } catch (std::exception const&) {
                g_failed = true;
            }
        }
        g_job = nullptr;
        g_running = false;
        g_onWorker = false;
        toMain();
    }
}

void pauseHere() {
    g_onWorker = false;
    toMain();
    g_onWorker = true;
    if (g_cancel) throw Cancelled{};
}

}  // namespace

bool start(std::function<void()> job) {
    if (g_running || g_onWorker) return false;
    if (!make()) return false;
    g_job = std::move(job);
    g_running = true;
    g_cancel = false;
    g_failed = false;
    return true;
}

bool running() { return g_running; }
bool failed() { return g_failed; }
bool onWorker() { return g_onWorker; }

void resume(double seconds) {
    if (!g_running || g_onWorker) return;
    auto now = Clock::now();
    auto ms = [](double s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(s)); };
    g_soft = now + ms(seconds);
    g_hard = now + ms(seconds * 1.5 + 0.004);
    g_onWorker = true;
    toWorker();
    g_onWorker = false;
}

void cancel() {
    if (!g_running) return;
    if (g_onWorker) {  // asked from inside the job: it stops at its next pause point
        g_cancel = true;
        return;
    }
    g_cancel = true;
    g_onWorker = true;
    toWorker();  // the job wakes up, sees the cancel and unwinds back here
    g_onWorker = false;
    g_cancel = false;
}

bool late() { return Clock::now() >= g_soft; }

void pace() {
    if (!g_onWorker) return;
    if (g_cancel) throw Cancelled{};
    if (Clock::now() >= g_hard) pauseHere();
}

void breathe() {
    if (!g_onWorker) return;
    if (g_cancel) throw Cancelled{};
    if (Clock::now() >= g_soft) pauseHere();
}

}  // namespace worker
