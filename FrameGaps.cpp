#include "FrameGaps.hpp"
#include "Config.hpp"
#include "FrameGapsCore.hpp"
#include "Bot.hpp"
#include "Overlay.hpp"
#include "Paths.hpp"
#include "Predict.hpp"
#include "Util.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <unordered_set>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

using namespace geode::prelude;

namespace framegaps {
namespace {

using fgcore::Kind;
using fgcore::Shape;

// ---------------------------------------------------------------------------
//  The level's objects, sorted left to right (built once per level)
// ---------------------------------------------------------------------------
struct Obj {
    GameObject* o;
    float x;
    int id;
};

// GameObjectType numbers (same in 2.2081 and 2.2091)
enum : int {
    T_Solid = 0, T_Hazard = 2, T_GravUp = 3, T_GravNormal = 4, T_Ship = 5, T_Cube = 6, T_PadYellow = 8, T_PadPink = 9,
    T_PadGravity = 10, T_OrbYellow = 11, T_OrbPink = 12, T_OrbGravity = 13, T_Ball = 16, T_SizeNormal = 17, T_SizeMini = 18,
    T_Ufo = 19, T_Modifier = 20, T_Breakable = 21, T_Dual = 23, T_Solo = 24, T_Slope = 25, T_Wave = 26, T_Robot = 27,
    T_Teleport = 28, T_OrbGreen = 29, T_OrbBlack = 32, T_Spider = 33, T_PadRed = 34, T_OrbRed = 35, T_OrbCustom = 36,
    T_OrbDash = 37, T_OrbDashGrav = 38, T_Swing = 41, T_GravToggle = 42, T_OrbSpider = 43, T_PadSpider = 44,
    T_OrbTeleport = 46, T_AnimHazard = 47,
};

bool speedPortalId(int id, uint8_t& sub) {
    switch (id) {
        case 200: sub = 0; return true;
        case 201: sub = 1; return true;
        case 202: sub = 2; return true;
        case 203: sub = 3; return true;
        case 1334: sub = 4; return true;
        default: return false;
    }
}

bool relevant(GameObject* o) {
    int t = static_cast<int>(o->m_objectType);
    switch (t) {
        case T_Solid: case T_Hazard: case T_GravUp: case T_GravNormal: case T_Ship: case T_Cube: case T_PadYellow:
        case T_PadPink: case T_PadGravity: case T_OrbYellow: case T_OrbPink: case T_OrbGravity: case T_Ball: case T_SizeNormal:
        case T_SizeMini: case T_Ufo: case T_Breakable: case T_Dual: case T_Solo: case T_Slope: case T_Wave: case T_Robot:
        case T_Teleport: case T_OrbGreen: case T_OrbBlack: case T_Spider: case T_PadRed: case T_OrbRed: case T_OrbCustom:
        case T_OrbDash: case T_OrbDashGrav: case T_Swing: case T_GravToggle: case T_OrbSpider: case T_PadSpider:
        case T_OrbTeleport: case T_AnimHazard:
            return true;
        case T_Modifier: {
            uint8_t s;
            return speedPortalId(o->m_objectID, s);
        }
        default:
            return false;
    }
}

// getObjectRect() can change a couple of flags the game uses later; put them back.
struct RectGuard {
    GameObject* o;
    bool dirty, offset;
    explicit RectGuard(GameObject* obj) : o(obj), dirty(obj->m_isObjectRectDirty), offset(obj->m_boxOffsetCalculated) {}
    ~RectGuard() {
        o->m_isObjectRectDirty = dirty;
        o->m_boxOffsetCalculated = offset;
    }
};

CCRect rectOf(GameObject* o) {
    RectGuard g(o);
    return o->getObjectRect();
}

void boxShape(Shape& s, CCRect const& r) {
    s.geo = 0;
    s.x0 = r.getMinX();
    s.x1 = r.getMaxX();
    s.y0 = r.getMinY();
    s.y1 = r.getMaxY();
}

void polyShape(Shape& s, CCPoint const* v, int n) {
    s.geo = 1;
    s.n = static_cast<uint8_t>(n);
    s.x0 = s.y0 = 1e30f;
    s.x1 = s.y1 = -1e30f;
    for (int i = 0; i < n; i++) {
        s.px[i] = v[i].x;
        s.py[i] = v[i].y;
        s.x0 = std::min(s.x0, v[i].x);
        s.x1 = std::max(s.x1, v[i].x);
        s.y0 = std::min(s.y0, v[i].y);
        s.y1 = std::max(s.y1, v[i].y);
    }
}

bool toShape(PlayLayer* pl, GameObject* o, int id, int players, Shape& s) {
    if (!o || o->m_isGroupDisabled || o == pl->m_anticheatSpike) return false;
    int t = static_cast<int>(o->m_objectType);
    s = Shape{};
    s.id = id;
    switch (t) {
        case T_Hazard:
        case T_AnimHazard: {
            s.kind = Kind::Hazard;
            float radius = o->getObjectRadius();
            if (radius > 0.f) {
                CCPoint c = o->getPosition();
                s.geo = 2;
                s.cx = c.x;
                s.cy = c.y;
                s.r = radius;
                s.x0 = c.x - radius;
                s.x1 = c.x + radius;
                s.y0 = c.y - radius;
                s.y1 = c.y + radius;
            } else if (o->m_orientedBox) {
                polyShape(s, o->m_orientedBox->m_corners.data(), 4);
            } else {
                boxShape(s, rectOf(o));
            }
            return true;
        }
        case T_Solid:
        case T_Breakable:
            s.kind = Kind::Solid;
            if (o->m_orientedBox) {
                // turned blocks: their outer box (the physics only does straight boxes)
                polyShape(s, o->m_orientedBox->m_corners.data(), 4);
                s.geo = 0;
            } else {
                boxShape(s, rectOf(o));
            }
            return true;
        case T_Slope: {
            s.kind = Kind::Slope;
            CCRect r = rectOf(o);
            CCPoint tri[3] = {ccp(r.getMinX(), r.getMinY()), ccp(r.getMinX(), r.getMaxY()), ccp(r.getMaxX(), r.getMinY())};
            CCPoint topRight = ccp(r.getMaxX(), r.getMaxY());
            static int const swaps[8][3] = {{-1, 1, -1}, {0, -1, -1}, {-1, -1, -1}, {-1, -1, 2},
                                            {-1, -1, -1}, {0, -1, -1}, {-1, -1, 2}, {-1, 1, -1}};
            int dir = o->m_slopeDirection;
            if (dir >= 0 && dir < 8)
                for (int i = 0; i < 3; i++)
                    if (swaps[dir][i] >= 0) tri[swaps[dir][i]] = topRight;
            polyShape(s, tri, 3);
            return true;
        }
        default:
            break;
    }
    boxShape(s, rectOf(o));
    switch (t) {
        case T_Cube: s.kind = Kind::ModePortal; s.sub = fgcore::Cube; break;
        case T_Ship: s.kind = Kind::ModePortal; s.sub = fgcore::Ship; break;
        case T_Ball: s.kind = Kind::ModePortal; s.sub = fgcore::Ball; break;
        case T_Ufo: s.kind = Kind::ModePortal; s.sub = fgcore::Ufo; break;
        case T_Wave: s.kind = Kind::ModePortal; s.sub = fgcore::Wave; break;
        case T_Robot: s.kind = Kind::ModePortal; s.sub = fgcore::Robot; break;
        case T_Spider: s.kind = Kind::ModePortal; s.sub = fgcore::Spider; break;
        case T_Swing: s.kind = Kind::ModePortal; s.sub = fgcore::Swing; break;
        case T_GravNormal: s.kind = Kind::GravPortal; s.sub = 0; break;
        case T_GravUp: s.kind = Kind::GravPortal; s.sub = 1; break;
        case T_GravToggle: s.kind = Kind::GravPortal; s.sub = 2; break;
        case T_SizeNormal: s.kind = Kind::SizePortal; s.sub = 0; break;
        case T_SizeMini: s.kind = Kind::SizePortal; s.sub = 1; break;
        case T_PadYellow: s.kind = Kind::Pad; s.sub = fgcore::PadYellow; break;
        case T_PadPink: s.kind = Kind::Pad; s.sub = fgcore::PadPink; break;
        case T_PadRed: s.kind = Kind::Pad; s.sub = fgcore::PadRed; break;
        case T_PadGravity: s.kind = Kind::Pad; s.sub = fgcore::PadGravity; break;
        case T_PadSpider: s.kind = Kind::Pad; s.sub = fgcore::PadSpider; break;
        case T_OrbYellow: s.kind = Kind::Orb; s.sub = fgcore::OrbYellow; break;
        case T_OrbPink: s.kind = Kind::Orb; s.sub = fgcore::OrbPink; break;
        case T_OrbRed: s.kind = Kind::Orb; s.sub = fgcore::OrbRed; break;
        case T_OrbGravity: s.kind = Kind::Orb; s.sub = fgcore::OrbGravity; break;
        case T_OrbGreen: s.kind = Kind::Orb; s.sub = fgcore::OrbGreen; break;
        case T_OrbBlack: s.kind = Kind::Orb; s.sub = fgcore::OrbBlack; break;
        case T_OrbSpider: s.kind = Kind::Orb; s.sub = fgcore::OrbSpider; break;
        case T_Teleport: case T_OrbTeleport: case T_OrbDash: case T_OrbDashGrav: case T_OrbCustom: case T_Dual:
            s.kind = Kind::Stop;
            break;
        case T_Solo:
            if (players < 2) return false;  // only does something in dual
            s.kind = Kind::Stop;
            break;
        case T_Modifier:
            if (!speedPortalId(o->m_objectID, s.sub)) return false;
            s.kind = Kind::SpeedPortal;
            break;
        default:
            return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
//  The thinking thread
// ---------------------------------------------------------------------------
// The band, flattened (cheap to copy between threads)
struct FTick {
    float x, hw;
    uint32_t first;  // into spans
    uint8_t n[2];
};
struct Snap {
    int gen = -1;
    int first = 0;  // tick of ticks[0]
    std::vector<FTick> ticks;
    std::vector<fgcore::Span> spans;
    bool ended = false;
    int simTicks = 0;
    uint32_t version = 0;
};

struct StartInfo {
    fgcore::State state;
    int seedTick = -1;  // also start from what the old guess still had at this tick (-1 = no)
    int players = 1;
    float x = 0, dx = 1.3f;
    fgcore::Params prm;
    fgcore::Settings set;
};

// shapes the worker has been given (sorted by x0 as they come)
class LocalWorld : public fgcore::World {
public:
    std::vector<Shape> all;
    float widest = 0.f;
    float covered = -1e30f;
    float coverage() const override { return covered; }
    void add(std::vector<Shape>& in) {
        for (auto& s : in) {
            widest = std::max(widest, s.x1 - s.x0);
            all.push_back(s);
        }
        in.clear();
        std::sort(all.begin(), all.end(), [](Shape const& a, Shape const& b) { return a.x0 < b.x0; });
    }
    void gather(float x0, float x1, std::vector<Shape>& out) override {
        auto it = std::lower_bound(all.begin(), all.end(), x0 - widest - 1.f, [](Shape const& s, float v) { return s.x0 < v; });
        for (; it != all.end() && it->x0 <= x1; ++it)
            if (it->x1 >= x0) out.push_back(*it);
    }
};

class Thinker {
public:

    void ensure() {
        if (m_thread.joinable()) return;
        m_quit = false;
        m_thread = std::thread([this] { loop(); });
    }
    // start over from this state; returns the new generation
    int restart(StartInfo const& si, std::vector<Shape>& shapes, float gatheredTo, int target) {
        std::lock_guard<std::mutex> lk(m_m);
        m_gen++;
        m_genA = m_gen;
        m_start = si;
        m_startReq = true;
        m_stopReq = false;
        m_pending.swap(shapes);
        shapes.clear();
        m_gathered = gatheredTo;
        m_target = target;
        m_cv.notify_all();
        return m_gen;
    }
    void stop() {
        std::lock_guard<std::mutex> lk(m_m);
        m_gen++;
        m_genA = m_gen;
        m_startReq = false;
        m_stopReq = true;
        m_pending.clear();
        m_cv.notify_all();
    }
    void feed(std::vector<Shape>& shapes, float gatheredTo, int target) {
        std::lock_guard<std::mutex> lk(m_m);
        for (auto& s : shapes) m_pending.push_back(s);
        shapes.clear();
        m_gathered = std::max(m_gathered, gatheredTo);
        m_target = std::max(m_target, target);
        m_cv.notify_all();
    }
    // copy the newest band if it changed (true = changed)
    bool read(Snap& out) {
        std::lock_guard<std::mutex> lk(m_m);
        if (m_out.version == out.version && m_out.gen == out.gen) return false;
        out = m_out;
        return true;
    }

private:
    void loop() {
        // thinking is less important than the game itself
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        fgcore::Sim sim;
        LocalWorld world;
        int myGen = -1;
        bool running = false;
        for (;;) {
            int target = 0;
            float lim = 0.f;
            {
                std::unique_lock<std::mutex> lk(m_m);
                m_cv.wait(lk, [&] {
                    if (m_quit || m_startReq || m_stopReq) return true;
                    if (!running || sim.ended()) return false;
                    if (!m_pending.empty()) return true;
                    return sim.ticks() + 12 <= m_target && sim.lastX() + 300.f <= m_gathered;
                });
                if (m_quit) return;
                if (m_stopReq) {
                    m_stopReq = false;
                    running = false;
                    sim.clear();
                    world.all.clear();
                    world.widest = 0.f;
                    world.covered = -1e30f;
                    continue;
                }
                if (m_startReq) {
                    m_startReq = false;
                    myGen = m_gen;
                    world.all.clear();
                    world.widest = 0.f;
                    world.add(m_pending);
                    world.covered = m_gathered;
                    StartInfo si = m_start;
                    lk.unlock();
                    // The real you, plus (when the old guess was only a little off) every state the old
                    // guess still had right here, so the band stays as wide as it really is.
                    std::vector<fgcore::State> firsts{si.state};
                    std::vector<fgcore::State> old;
                    if (running && si.seedTick >= 0 && std::fabs(sim.xAt(si.seedTick) - si.x) < 3.f && sim.aliveAt(si.seedTick, old)) {
                        for (auto& o : old) {
                            for (int p = 0; p < si.players; p++) {
                                o.p[p].floor = si.state.p[p].floor;
                                o.p[p].ceil = si.state.p[p].ceil;
                                if (o.p[p].mode != si.state.p[p].mode) o.p[p].flags |= fgcore::F_DEAD;  // wrong mode: drop it
                            }
                            bool ok = true;
                            for (int p = 0; p < si.players; p++)
                                if (o.p[p].flags & fgcore::F_DEAD) ok = false;
                            if (ok) firsts.push_back(o);
                        }
                    }
                    sim.start(&world, si.prm, si.set, firsts, si.players, si.x, si.dx);
                    running = true;
                    lk.lock();
                }
                if (!m_pending.empty()) world.add(m_pending);
                world.covered = m_gathered;
                target = m_target;
                lim = m_gathered;
            }
            // think a bit (stop early if a new start comes in)
            int did = 0;
            for (int k = 0; k < 8; k++) {
                if (m_genA.load() != myGen) break;
                if (sim.ended() || sim.ticks() > target || sim.lastX() + 300.f > lim) break;
                int n = sim.extend(12);
                did += n;
                if (n <= 0) break;
            }
            if (did > 0 || sim.ticks() <= 1) {
                sim.finish();
                publish(sim, myGen);
            }
        }
    }

    void publish(fgcore::Sim const& sim, int gen) {
        Snap s;
        s.gen = gen;
        int last = sim.bandFirst() + sim.bandCount() - 1;
        s.first = std::max(sim.bandFirst(), last - 4000);
        for (int t = s.first; t <= last; t++) {
            auto b = sim.band(t);
            FTick ft{};
            if (b) {
                ft.x = b->x;
                ft.hw = b->hw;
                ft.first = static_cast<uint32_t>(s.spans.size());
                for (int p = 0; p < 2; p++) {
                    size_t n = std::min<size_t>(b->s[p].size(), 255);
                    ft.n[p] = static_cast<uint8_t>(n);
                    for (size_t i = 0; i < n; i++) s.spans.push_back(b->s[p][i]);
                }
            }
            s.ticks.push_back(ft);
        }
        s.ended = sim.ended();
        s.simTicks = sim.ticks();
        std::lock_guard<std::mutex> lk(m_m);
        if (gen != m_gen) return;  // old news
        s.version = m_out.version + 1;
        m_out = std::move(s);
    }

    std::thread m_thread;
    std::mutex m_m;
    std::condition_variable m_cv;
    bool m_quit = false;
    int m_gen = 0;
    std::atomic<int> m_genA{0};
    bool m_startReq = false, m_stopReq = false;
    StartInfo m_start;
    std::vector<Shape> m_pending;
    float m_gathered = -1e9f;
    int m_target = 0;
    Snap m_out;
};

// Made once and never deleted: the thread just ends with the game (no waiting on it at exit).
Thinker& thinker() {
    static Thinker* t = new Thinker();
    return *t;
}

// ---------------------------------------------------------------------------
//  The game side
// ---------------------------------------------------------------------------
struct Real {
    bool ok = false;
    float x = 0, y = 0, vy = 0, hw = 15, hh = 15;
    int mode = fgcore::Cube;
    bool mini = false, up = false, ground = false, dead = false;
};

struct Tr {
    float x, y, hw, hh;
    bool brk;
};

struct HistTick {
    float x, hw;
    std::vector<fgcore::Span> s[2];
};

// the level's floor / ceiling, learned when you touch them (flying parts)
struct BoundSample {
    float x, y;
    bool ceil;
};

// for the report: what really happened each tick, and what the guess thought one tick earlier
struct TickLog {
    int tick;
    float x, y, vy, hw, hh, predY, predVy;
    uint8_t mode, flags;  // 1 mini, 2 upside down, 4 holding, 8 on ground
    int8_t inside;        // 1 inside the band, 0 outside, -1 not worked out yet
};
struct EventLog {
    int tick;
    float x, y;
    std::string what;
};

bool flyingMode(int m) {
    return m == fgcore::Ship || m == fgcore::Ufo || m == fgcore::Wave || m == fgcore::Swing || m == fgcore::Ball ||
           m == fgcore::Spider;
}

// Kept for the whole level (all attempts)
struct Level {
    PlayLayer* pl = nullptr;
    std::vector<Obj> index, big;
    float maxHalf = 60.f;
    unsigned indexCount = 0;
    std::vector<BoundSample> bounds;
    std::vector<float> modeChanges;  // where your game mode changed
    bool everAnchored = false;
    CCDrawNode* squares = nullptr;
    bool hold[2] = {false, false};
    std::vector<TickLog> log;  // ring
    size_t logAt = 0;
    std::vector<EventLog> events;
    int logTick = 0;
    // the whole level's frame gaps, made from a macro run (sorted by x)
    bool savedLoaded = false;
    std::string key;
    std::vector<HistTick> saved;
    float savedStart = 0.f, savedEnd = 0.f;
    std::string savedFrom;
    float lenGuess = 0.f;  // how long the level is (from the % and where you are)
};
Level lv;

// A run being recorded (every attempt is; only macro runs get used)
struct Recording {
    std::vector<float> xs;
    std::vector<fgcore::State> truth;
    int players = 1;
    std::vector<Shape> shapes;
    std::unordered_set<int> ids;
    float gathered = -1e30f;
    int botDowns = 0, humanDowns = 0;
    bool macro = false;
    bool announced = false;
    std::string source;
    bool broken = false;  // something it can't use changed mid-run
};
Recording rec;
double g_lastPhysical = -100.0;  // last real key / mouse press (any)

// One attempt (reset on every respawn)
struct Attempt {
    float gathered = -1e9f;
    bool anchored = false;
    bool dead = false;
    int gen = -1;
    int tick = 0;        // ticks since the guess started
    int anchorTick = 0;  // realTicks at the last start
    int realTicks = 0;
    int players = 1;
    bool dual = false, twoP = false;
    Real prev[2];
    bool tickHold[2] = {false, false};
    float dx = 0.f;
    std::vector<Tr> trail[2];
    std::vector<HistTick> hist;
    Snap snap, prevSnap;
    bool needAnchor = false;
    int minGap = 15;     // ticks between "it can't explain this" restarts
    int outside = 0;     // ticks in a row you were outside the band
    int stuck[2] = {0, 0};
    int lastBoundCheck = -100;
    float usedFloor[2] = {90.f, 90.f}, usedCeil[2] = {1e9f, 1e9f};
    int lastLearnRestart = 0;
};
Attempt at;

// ---------------------------------------------------------------------------
//  Making a whole level's frame gaps from a macro run (its own thread)
// ---------------------------------------------------------------------------
struct Job {
    std::vector<float> xs;
    std::vector<fgcore::State> truth;
    int players = 1;
    std::vector<Shape> shapes;
    fgcore::Params prm;
    std::string key, from;
    unsigned objects = 0;
};

class Producer {
public:
    void start(Job job) {
        cancel();
        m_cancel = false;
        m_progress = 0.f;
        m_state = 1;
        m_thread = std::thread([this, j = std::move(job)]() mutable { run(std::move(j)); });
    }
    void cancel() {
        m_cancel = true;
        if (m_thread.joinable()) m_thread.join();
        if (m_state == 1) m_state = 0;
    }
    int state() const { return m_state.load(); }  // 0 idle, 1 working, 2 done (result waiting), 3 failed
    float progress() const { return m_progress.load(); }
    // take the finished band (once)
    bool take(std::vector<HistTick>& out, std::string& key, std::string& from) {
        if (m_state != 2) return false;
        if (m_thread.joinable()) m_thread.join();
        out = std::move(m_out);
        key = m_key;
        from = m_from;
        m_state = 0;
        return true;
    }

private:
    void run(Job j) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        std::vector<HistTick> out;
        size_t n = std::min(j.xs.size(), j.truth.size());
        LocalWorld world;
        world.add(j.shapes);
        world.covered = 1e30f;
        fgcore::Settings set;
        set.cap = 1536;
        set.keepTicks = 640;
        float lo = 1e30f, hi = -1e30f;
        for (auto const& t : j.truth)
            for (int p = 0; p < j.players; p++) {
                lo = std::min(lo, t.p[p].y);
                hi = std::max(hi, t.p[p].y);
            }
        set.killBelow = std::min(lo, 90.f) - 400.f;
        set.killAbove = hi + 600.f;
        fgcore::Sim sim;
        sim.follow(&j.xs, &j.truth, 2.5f);
        float dx = n > 1 ? j.xs[1] - j.xs[0] : 1.3f;
        sim.start(&world, j.prm, set, j.truth[0], j.players, j.xs[0], dx);
        while (sim.ticks() < static_cast<int>(n) && !m_cancel) {
            int want = std::min(32, static_cast<int>(n) - sim.ticks());
            if (sim.extend(want) <= 0) break;
            if (sim.ticks() % 256 < 32) sim.finish();
            m_progress = static_cast<float>(sim.ticks()) / static_cast<float>(n);
        }
        if (m_cancel) {
            m_state = 0;
            return;
        }
        sim.finish();
        for (size_t t = 0; t < n; t++) {
            auto b = sim.band(static_cast<int>(t));
            HistTick h;
            h.x = j.xs[t];
            h.hw = b ? b->hw : 15.f;
            for (int p = 0; p < j.players; p++) {
                if (b) h.s[p] = b->s[p];
                // the macro got through here, so it's always part of the gap
                fgcore::P const& tp = j.truth[t].p[p];
                float hh = j.prm.halfH(tp.mode, tp.flags & fgcore::F_MINI);
                fgcore::Span me{tp.y - hh, tp.y + hh};
                bool merged = false;
                for (auto& sp : h.s[p])
                    if (me.lo <= sp.hi + 1.5f && sp.lo <= me.hi + 1.5f) {
                        sp.lo = std::min(sp.lo, me.lo);
                        sp.hi = std::max(sp.hi, me.hi);
                        merged = true;
                    }
                if (!merged) h.s[p].push_back(me);
                std::sort(h.s[p].begin(), h.s[p].end(), [](fgcore::Span const& a, fgcore::Span const& c) { return a.lo < c.lo; });
            }
            out.push_back(std::move(h));
        }
        m_out = std::move(out);
        m_key = j.key;
        m_from = j.from;
        m_state = 2;
    }

    std::thread m_thread;
    std::atomic<bool> m_cancel{false};
    std::atomic<int> m_state{0};
    std::atomic<float> m_progress{0.f};
    std::vector<HistTick> m_out;
    std::string m_key, m_from;
};

Producer& producer() {
    static Producer* p = new Producer();
    return *p;
}

// physics learned by watching you (saved, so it's right from the start next time)
fgcore::Params g_prm;
fgcore::Learner g_learn;
int g_learnTicks = 0;
bool g_prmLoaded = false;
bool g_prmDirty = false;

std::filesystem::path physicsFile() { return paths::save() / "frame gaps physics.bin"; }
constexpr uint32_t kPhysMagic = 0x46475031u;  // "FGP1"

void loadPhysics() {
    if (g_prmLoaded) return;
    g_prmLoaded = true;
    std::ifstream f(physicsFile(), std::ios::binary);
    if (!f) return;
    uint32_t magic = 0, size = 0;
    f.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    f.read(reinterpret_cast<char*>(&size), sizeof(size));
    if (!f || magic != kPhysMagic || size != sizeof(fgcore::Params)) return;
    fgcore::Params p;
    f.read(reinterpret_cast<char*>(&p), sizeof(p));
    if (f) g_prm = p;
}

void savePhysics() {
    if (!g_prmDirty) return;
    std::error_code ec;
    std::filesystem::create_directories(paths::save(), ec);
    std::ofstream f(physicsFile(), std::ios::binary | std::ios::trunc);
    if (!f) return;
    uint32_t magic = kPhysMagic, size = sizeof(fgcore::Params);
    f.write(reinterpret_cast<char const*>(&magic), sizeof(magic));
    f.write(reinterpret_cast<char const*>(&size), sizeof(size));
    f.write(reinterpret_cast<char const*>(&g_prm), sizeof(g_prm));
    g_prmDirty = false;
}

// ---- the whole level's frame gaps, saved per level --------------------------
constexpr uint32_t kBandMagic = 0x46474231u;  // "FGB1"

std::string levelKey(PlayLayer* pl) {
    if (!pl || !pl->m_level) return "";
    int id = pl->m_level->m_levelID.value();
    if (id > 0) return std::to_string(id);
    // a level that isn't online: its name and size
    std::string name = pl->m_level->m_levelName;
    uint32_t h = 2166136261u;
    for (char c : name) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    unsigned objs = pl->m_objects ? pl->m_objects->count() : 0u;
    char b[64];
    std::snprintf(b, sizeof(b), "local %08x %u", h, objs);
    return b;
}

std::filesystem::path bandFile(std::string const& key) { return paths::save() / "frame gaps" / (key + ".fgb"); }

void setSavedRange() {
    lv.savedStart = lv.saved.empty() ? 0.f : lv.saved.front().x;
    lv.savedEnd = lv.saved.empty() ? 0.f : lv.saved.back().x;
}

bool writeBand(std::string const& key, std::vector<HistTick> const& band, std::string const& from) {
    std::error_code ec;
    std::filesystem::create_directories(paths::save() / "frame gaps", ec);
    std::ofstream f(bandFile(key), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    auto put = [&](auto v) { f.write(reinterpret_cast<char const*>(&v), sizeof(v)); };
    put(kBandMagic);
    put(static_cast<uint32_t>(from.size()));
    f.write(from.data(), static_cast<std::streamsize>(from.size()));
    put(static_cast<uint32_t>(band.size()));
    for (auto const& h : band) {
        put(h.x);
        put(h.hw);
        for (int p = 0; p < 2; p++) {
            put(static_cast<uint16_t>(h.s[p].size()));
            for (auto const& sp : h.s[p]) {
                put(sp.lo);
                put(sp.hi);
            }
        }
    }
    return static_cast<bool>(f);
}

bool readBand(std::string const& key, std::vector<HistTick>& band, std::string& from) {
    std::ifstream f(bandFile(key), std::ios::binary);
    if (!f) return false;
    auto get = [&](auto& v) { f.read(reinterpret_cast<char*>(&v), sizeof(v)); return static_cast<bool>(f); };
    uint32_t magic = 0, len = 0, n = 0;
    if (!get(magic) || magic != kBandMagic || !get(len) || len > 1000) return false;
    from.resize(len);
    f.read(from.data(), static_cast<std::streamsize>(len));
    if (!get(n) || n > 2000000) return false;
    band.clear();
    band.reserve(n);
    for (uint32_t i = 0; i < n; i++) {
        HistTick h;
        if (!get(h.x) || !get(h.hw)) return false;
        for (int p = 0; p < 2; p++) {
            uint16_t c = 0;
            if (!get(c) || c > 512) return false;
            h.s[p].resize(c);
            for (auto& sp : h.s[p])
                if (!get(sp.lo) || !get(sp.hi)) return false;
        }
        band.push_back(std::move(h));
    }
    return true;
}

// put a new run's band into the saved one (the new one wins where they overlap)
void mergeSaved(std::vector<HistTick>&& fresh) {
    if (fresh.empty()) return;
    float a = fresh.front().x, b = fresh.back().x;
    std::vector<HistTick> keep;
    for (auto& h : lv.saved)
        if (h.x < a - 0.5f || h.x > b + 0.5f) keep.push_back(std::move(h));
    for (auto& h : fresh) keep.push_back(std::move(h));
    std::stable_sort(keep.begin(), keep.end(), [](HistTick const& x, HistTick const& y) { return x.x < y.x; });
    lv.saved = std::move(keep);
    setSavedRange();
}

void event(float x, float y, std::string what) {
    if (lv.events.size() >= 400) lv.events.erase(lv.events.begin(), lv.events.begin() + 100);
    lv.events.push_back({lv.logTick, x, y, std::move(what)});
}

int modeOf(PlayerObject* p) {
    if (p->m_isShip) return fgcore::Ship;
    if (p->m_isBird) return fgcore::Ufo;
    if (p->m_isBall) return fgcore::Ball;
    if (p->m_isDart) return fgcore::Wave;
    if (p->m_isRobot) return fgcore::Robot;
    if (p->m_isSpider) return fgcore::Spider;
    if (p->m_isSwing) return fgcore::Swing;
    return fgcore::Cube;
}

Real readPlayer(PlayerObject* p) {
    Real r;
    if (!p) return r;
    CCRect rc = p->getObjectRect();
    r.x = (rc.getMinX() + rc.getMaxX()) * 0.5f;
    r.y = (rc.getMinY() + rc.getMaxY()) * 0.5f;
    r.hw = (rc.getMaxX() - rc.getMinX()) * 0.5f;
    r.hh = (rc.getMaxY() - rc.getMinY()) * 0.5f;
    r.vy = static_cast<float>(p->m_yVelocity);
    r.mode = modeOf(p);
    r.mini = p->m_vehicleSize < 0.9f;
    r.up = p->m_isUpsideDown;
    r.ground = p->m_isOnGround;
    r.dead = p->m_isDead;
    r.ok = r.hw > 0.5f && r.hh > 0.5f && std::isfinite(r.x) && std::isfinite(r.y) && std::isfinite(r.vy);
    return r;
}

void buildIndex(PlayLayer* pl) {
    lv.index.clear();
    lv.big.clear();
    lv.maxHalf = 60.f;
    lv.indexCount = 0;
    if (!pl->m_objects) return;
    ccArray* all = pl->m_objects->data;
    unsigned n = all ? all->num : 0u;
    lv.indexCount = n;
    lv.index.reserve(n / 3 + 16);
    for (unsigned i = 0; i < n; i++) {
        auto* o = static_cast<GameObject*>(all->arr[i]);
        if (!o || !relevant(o)) continue;
        CCSize cs = o->getContentSize();
        float half = std::max(cs.width * std::fabs(o->getScaleX()), cs.height * std::fabs(o->getScaleY())) * 0.5f;
        Obj ob{o, o->getPositionX(), static_cast<int>(i)};
        if (half > 400.f) lv.big.push_back(ob);
        else {
            lv.maxHalf = std::max(lv.maxHalf, half + 10.f);
            lv.index.push_back(ob);
        }
    }
    std::sort(lv.index.begin(), lv.index.end(), [](Obj const& a, Obj const& b) { return a.x < b.x; });
}

void gatherShapes(PlayLayer* pl, float x0, float x1, std::vector<Shape>& out) {
    Shape s;
    auto take = [&](Obj const& ob) {
        if (toShape(pl, ob.o, ob.id, at.players, s) && s.x1 >= x0 && s.x0 <= x1) out.push_back(s);
    };
    auto it = std::lower_bound(lv.index.begin(), lv.index.end(), x0 - lv.maxHalf, [](Obj const& a, float v) { return a.x < v; });
    for (; it != lv.index.end() && it->x <= x1 + lv.maxHalf; ++it) take(*it);
    for (auto const& ob : lv.big) take(ob);
}

// is there a block / slope / spike touching this box?
bool somethingIn(PlayLayer* pl, float x0, float y0, float x1, float y1) {
    std::vector<Shape> found;
    gatherShapes(pl, x0, x1, found);
    for (auto const& s : found) {
        if (s.kind != Kind::Solid && s.kind != Kind::Slope && s.kind != Kind::Hazard) continue;
        if (s.x1 >= x0 && s.x0 <= x1 && s.y1 >= y0 && s.y0 <= y1) return true;
    }
    return false;
}

// what part of the level is on screen (level units)
bool viewRect(PlayLayer* pl, float& x0, float& y0, float& x1, float& y1) {
    if (!pl->m_objectLayer) return false;
    CCSize win = CCDirector::sharedDirector()->getWinSize();
    CCAffineTransform t = pl->m_objectLayer->nodeToWorldTransform();
    float det = t.a * t.d - t.b * t.c;
    if (std::fabs(det) < 1e-6f || win.width < 1.f) return false;
    x0 = y0 = 1e30f;
    x1 = y1 = -1e30f;
    for (int i = 0; i < 4; i++) {
        float wx = (i & 1) ? win.width : 0.f, wy = (i & 2) ? win.height : 0.f;
        float lx = (t.d * (wx - t.tx) - t.c * (wy - t.ty)) / det;
        float ly = (-t.b * (wx - t.tx) + t.a * (wy - t.ty)) / det;
        x0 = std::min(x0, lx);
        x1 = std::max(x1, lx);
        y0 = std::min(y0, ly);
        y1 = std::max(y1, ly);
    }
    return true;
}

// the part of the level between two game mode changes you've been through
void sectionOf(float x, float& s0, float& s1) {
    s0 = -1e30f;
    s1 = 1e30f;
    for (float m : lv.modeChanges) {
        if (m <= x + 2.f && m > s0) s0 = m;
        if (m > x + 2.f && m < s1) s1 = m;
    }
}

bool learnedBound(float x, bool ceil, float& y) {
    float s0, s1;
    sectionOf(x, s0, s1);
    std::vector<float> v;
    for (auto const& b : lv.bounds)
        if (b.ceil == ceil && b.x >= s0 - 2.f && b.x < s1) v.push_back(b.y);
    if (v.empty()) return false;
    std::nth_element(v.begin(), v.begin() + static_cast<long>(v.size() / 2), v.end());
    y = v[v.size() / 2];
    return true;
}

void boundsFor(PlayLayer* pl, Real const& r, int16_t& floorY, int16_t& ceilY) {
    float fl = 90.f, ce = 30000.f, y = 0.f;
    if (learnedBound(r.x, false, y) && y <= r.y - r.hh + 2.f) fl = y;
    if (flyingMode(r.mode)) {
        float vx0, vy0, vx1, vy1;
        if (learnedBound(r.x, true, y) && y >= r.y + r.hh - 2.f) ce = y;
        else if (viewRect(pl, vx0, vy0, vx1, vy1) && vy1 >= r.y + r.hh + 4.f) ce = vy1;  // not touched yet: the top of the screen
    }
    floorY = static_cast<int16_t>(std::clamp(std::lround(fl), -20000L, 20000L));
    ceilY = static_cast<int16_t>(std::clamp(std::lround(ce), -20000L, 30000L));
}

// You touched the floor or ceiling of a flying part (not a block): remember where it is.
void learnBounds(PlayLayer* pl, int i, Real const& a, Real const& b) {
    if (!flyingMode(b.mode) || !a.ok) return;
    bool still = std::fabs(b.y - a.y) < 0.02f && std::fabs(b.vy) < 0.02f;
    at.stuck[i] = (still && !b.ground) ? at.stuck[i] + 1 : 0;
    bool low = false, high = false;
    if (b.ground) (b.up ? high : low) = true;              // resting on the gravity side
    if (at.stuck[i] >= 3) (b.up ? low : high) = true;     // pressed against the other side
    if (!low && !high) return;
    if (at.realTicks - at.lastBoundCheck < 12) return;
    at.lastBoundCheck = at.realTicks;
    float surf = high ? b.y + b.hh : b.y - b.hh;
    float y0 = high ? surf - 1.f : surf - 4.f, y1 = high ? surf + 4.f : surf + 1.f;
    if (somethingIn(pl, b.x - b.hw, y0, b.x + b.hw, y1)) return;  // a block, not the level's edge
    float old = 0.f;
    bool had = learnedBound(b.x, high, old);
    if (had && std::fabs(old - surf) < 1.f) return;
    lv.bounds.push_back({b.x, surf, high});
    if (lv.bounds.size() > 400) lv.bounds.erase(lv.bounds.begin());
    float used = high ? at.usedCeil[i] : at.usedFloor[i];
    if (std::fabs(used - surf) > 2.f) {
        at.needAnchor = true;
        event(b.x, b.y, high ? "learned ceiling" : "learned floor");
    }
}

fgcore::P toP(PlayLayer* pl, Real const& r) {
    fgcore::P p;
    p.y = r.y;
    p.vy = r.vy;
    p.mode = static_cast<uint8_t>(r.mode);
    p.flags = static_cast<uint8_t>((r.up ? fgcore::F_UPSIDE : 0) | (r.mini ? fgcore::F_MINI : 0) | (r.ground ? fgcore::F_GROUND : 0));
    boundsFor(pl, r, p.floor, p.ceil);
    return p;
}

// how far ahead of x to think: to the right edge of the screen, plus room to check you can survive past it
float lookUnits(PlayLayer* pl, float x) {
    float vx0, vy0, vx1, vy1;
    if (!viewRect(pl, vx0, vy0, vx1, vy1)) return 700.f;
    return std::clamp(vx1 - x, 100.f, 1500.f) + 220.f;
}

void snapToHist(Snap const& s, int upToTick) {
    for (size_t i = 0; i < s.ticks.size(); i++) {
        int t = s.first + static_cast<int>(i);
        if (t >= upToTick) break;
        FTick const& f = s.ticks[i];
        HistTick h;
        h.x = f.x;
        h.hw = f.hw;
        uint32_t k = f.first;
        for (int p = 0; p < 2; p++)
            for (int n = 0; n < f.n[p] && k < s.spans.size(); n++) h.s[p].push_back(s.spans[k++]);
        if (!h.s[0].empty() || !h.s[1].empty()) at.hist.push_back(std::move(h));
    }
    if (at.hist.size() > 6000) at.hist.erase(at.hist.begin(), at.hist.begin() + static_cast<long>(at.hist.size() - 6000));
}

void anchor(PlayLayer* pl, Real const* r, int players, char const* why, bool seed) {
    int seedTick = (seed && at.anchored && at.snap.gen == at.gen) ? at.tick : -1;
    if (at.anchored && at.snap.gen == at.gen) {
        snapToHist(at.snap, at.tick);  // keep the part already passed
        at.prevSnap = at.snap;         // and show the old guess ahead until the new one catches up
    }
    fgcore::State st;
    for (int i = 0; i < players; i++) {
        st.p[i] = toP(pl, r[i]);
        at.usedFloor[i] = st.p[i].floor;
        at.usedCeil[i] = st.p[i].ceil;
    }
    st.held = at.tickHold[0] ? 1 : 0;
    StartInfo si;
    si.state = st;
    si.seedTick = seedTick;
    si.players = players;
    si.x = r[0].x;
    float dx = at.dx;
    if (!(dx > 0.3f && dx < 6.f)) {
        float ps = pl->m_player1 ? pl->m_player1->m_playerSpeed : 0.9f;
        static float const sp[5] = {0.7f, 0.9f, 1.1f, 1.3f, 1.6f};
        int best = 1;
        for (int i = 0; i < 5; i++)
            if (std::fabs(sp[i] - ps) < std::fabs(sp[best] - ps)) best = i;
        dx = g_prm.speeds[best];
    }
    si.dx = dx;
    si.prm = g_prm;
    si.set.cap = 1536;
    si.set.keepTicks = 640;  // more than it looks ahead, so the tick you're at is still there for a restart
    float lowest = r[0].y, highest = r[0].y;
    for (int i = 1; i < players; i++) {
        lowest = std::min(lowest, r[i].y);
        highest = std::max(highest, r[i].y);
    }
    si.set.killBelow = std::min(lowest, 90.f) - 400.f;
    si.set.killAbove = highest + 900.f;
    std::vector<Shape> shapes;
    float to = r[0].x + lookUnits(pl, r[0].x) + 300.f;
    gatherShapes(pl, r[0].x - 80.f, to, shapes);
    int target = static_cast<int>((to - 300.f - r[0].x) / dx) + 30;
    at.gen = thinker().restart(si, shapes, to, target);
    at.anchored = true;
    at.tick = 0;
    at.anchorTick = at.realTicks;
    at.gathered = to;
    at.needAnchor = false;
    at.outside = 0;
    lv.everAnchored = true;
    event(r[0].x, r[0].y, why);
}

bool usable(PlayLayer* pl) {
    return pl && cfg().frameGaps && !pl->m_isPlatformer && pl->m_objectLayer && !predictor::active();
}

void newLevel(PlayLayer* pl) {
    thinker().stop();
    savePhysics();
    lv = Level{};
    at = Attempt{};
    rec = Recording{};
    lv.pl = pl;
}

// mod menus with a macro bot that are installed (just for the name shown)
std::string macroMenus() {
    static struct { char const* id; char const* name; } const menus[] = {
        {"eclipse.eclipse-menu", "Eclipse"}, {"absolllute.megahack", "Mega Hack"}, {"zilko.xdbot", "xdBot"},
        {"tobyadd.gdh", "GDH"}, {"thesillydoggo.qolmod", "QOLMod"}, {"firee.prism", "Prism Menu"},
        {"toastexgd.toastyreplay", "ToastyReplay"}, {"toastexgd.toastyreplay-lite", "ToastyReplay-Lite"},
    };
    std::string out;
    for (auto const& m : menus)
        if (Loader::get()->getLoadedMod(m.id)) out += (out.empty() ? "" : " / ") + std::string(m.name);
    return out.empty() ? "a macro bot" : out;
}

void loadSaved(PlayLayer* pl) {
    lv.savedLoaded = true;
    lv.key = levelKey(pl);
    lv.saved.clear();
    if (lv.key.empty()) return;
    std::string from;
    if (readBand(lv.key, lv.saved, from)) {
        lv.savedFrom = from;
        setSavedRange();
    } else {
        lv.saved.clear();
    }
}

// the run is over (beaten or died): if a macro played it, make the frame gaps from it
void finishRecording(bool won) {
    if (!cfg().fgFromMacro || !rec.macro || rec.broken || rec.truth.size() < 240 || lv.key.empty()) return;
    float endX = rec.xs.back();
    // only if it adds something: covers more than what's saved already
    // (to make it again from scratch, delete the saved gaps in the menu)
    (void)won;
    if (!lv.saved.empty() && endX <= lv.savedEnd + 30.f && rec.xs.front() >= lv.savedStart - 30.f) return;
    Job j;
    j.xs = std::move(rec.xs);
    j.truth = std::move(rec.truth);
    j.players = rec.players;
    j.shapes = std::move(rec.shapes);
    j.prm = g_prm;
    j.key = lv.key;
    j.from = rec.source.empty() ? "a macro" : rec.source;
    producer().start(std::move(j));
    rec = Recording{};
    overlay::toast("Frame Gaps: making this level's gaps from the macro run...", overlay::Good);
}

// ---- drawing helpers ------------------------------------------------------
struct Xf {
    CCAffineTransform t;
    float iw, ih;  // 2 / window size
    void put(std::vector<float>& v, float x, float y) const {
        float wx = t.a * x + t.c * y + t.tx;
        float wy = t.b * x + t.d * y + t.ty;
        v.push_back(wx * iw - 1.f);
        v.push_back(wy * ih - 1.f);
    }
};

float crossZ(float ox, float oy, float ax, float ay, float bx, float by) { return (ax - ox) * (by - oy) - (ay - oy) * (bx - ox); }

// the space swept by a box moving from rectangle A to rectangle B: their convex hull, as triangles
void sweep(Xf const& xf, std::vector<float>& v, float ax0, float ay0, float ax1, float ay1, float bx0, float by0, float bx1, float by1) {
    float px[8] = {ax0, ax1, ax1, ax0, bx0, bx1, bx1, bx0};
    float py[8] = {ay0, ay0, ay1, ay1, by0, by0, by1, by1};
    int idx[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    std::sort(idx, idx + 8, [&](int a, int b) { return px[a] < px[b] || (px[a] == px[b] && py[a] < py[b]); });
    int h[16];
    int k = 0;
    for (int i = 0; i < 8; i++) {
        while (k >= 2 && crossZ(px[h[k - 2]], py[h[k - 2]], px[h[k - 1]], py[h[k - 1]], px[idx[i]], py[idx[i]]) <= 0.f) k--;
        h[k++] = idx[i];
    }
    for (int i = 6, t = k + 1; i >= 0; i--) {
        while (k >= t && crossZ(px[h[k - 2]], py[h[k - 2]], px[h[k - 1]], py[h[k - 1]], px[idx[i]], py[idx[i]]) <= 0.f) k--;
        h[k++] = idx[i];
    }
    k--;  // last point repeats the first
    for (int i = 1; i + 1 < k; i++) {
        xf.put(v, px[h[0]], py[h[0]]);
        xf.put(v, px[h[i]], py[h[i]]);
        xf.put(v, px[h[i + 1]], py[h[i + 1]]);
    }
}

void rect(Xf const& xf, std::vector<float>& v, float x0, float y0, float x1, float y1) {
    xf.put(v, x0, y0);
    xf.put(v, x1, y0);
    xf.put(v, x1, y1);
    xf.put(v, x0, y0);
    xf.put(v, x1, y1);
    xf.put(v, x0, y1);
}

// one tick of band: x, half width, spans of each player
struct TickView {
    float x, hw;
    fgcore::Span const* s[2];
    int n[2];
};

void addSnapTicks(std::vector<TickView>& ticks, Snap const& s, float fromX) {
    for (auto const& f : s.ticks) {
        if (f.x <= fromX) continue;
        if (f.first + f.n[0] + f.n[1] > s.spans.size()) continue;
        ticks.push_back({f.x, f.hw, {s.spans.data() + f.first, s.spans.data() + f.first + f.n[0]}, {f.n[0], f.n[1]}});
    }
}

void drawSquares() {
    auto pl = lv.pl;
    if (!pl || !pl->m_objectLayer) return;
    bool show = wantLook() && cfg().fgSquares;
    if (!lv.squares && show) {
        lv.squares = CCDrawNode::create();
        if (!lv.squares) return;
        lv.squares->setBlendFunc(ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
        pl->m_objectLayer->addChild(lv.squares, 9999);
    }
    if (!lv.squares) return;
    lv.squares->clear();
    lv.squares->setVisible(show);
    if (!show) return;
    ccColor4F fill{88 / 255.f, 154 / 255.f, 219 / 255.f, 0.9f};
    ccColor4F line{171 / 255.f, 90 / 255.f, 104 / 255.f, 1.f};
    for (int i = 0; i < 2; i++) {
        PlayerObject* p = i == 0 ? pl->m_player1 : pl->m_player2;
        if (!p || (i == 1 && !pl->m_gameState.m_isDualMode)) continue;
        Real r = readPlayer(p);
        if (!r.ok) continue;
        CCPoint v[4] = {ccp(r.x - r.hw, r.y - r.hh), ccp(r.x + r.hw, r.y - r.hh), ccp(r.x + r.hw, r.y + r.hh), ccp(r.x - r.hw, r.y + r.hh)};
        lv.squares->drawPolygon(v, 4, fill, 0.6f, line);
    }
}

char const* modeName(int m) {
    static char const* const n[] = {"cube", "ship", "ball", "ufo", "wave", "robot", "spider", "swing"};
    return m >= 0 && m < 8 ? n[m] : "?";
}

}  // namespace

// ---------------------------------------------------------------------------
void onLevelEnter() { newLevel(nullptr); }

void onReset(PlayLayer* pl) {
    if (lv.pl != pl) newLevel(pl);
    thinker().stop();
    at = Attempt{};
    rec = Recording{};
    // objects can be added while playing: make the list again between attempts if it changed
    if (pl && pl->m_objects && pl->m_objects->count() != lv.indexCount) lv.index.clear();
}

void onDeath(PlayLayer* pl, PlayerObject*) {
    if (pl != lv.pl) return;
    at.dead = true;
    for (auto& t : at.trail)
        if (!t.empty()) t.back().brk = true;
    if (at.anchored) event(at.prev[0].x, at.prev[0].y, "died");
    finishRecording(false);
}

void onLevelComplete(PlayLayer* pl) {
    if (pl != lv.pl) return;
    finishRecording(true);
}

void onQuit() {
    newLevel(nullptr);
}

void onButton(PlayLayer* pl, bool down, int button, bool isPlayer1) {
    if (button != 1) return;
    (void)pl;
    lv.hold[isPlayer1 ? 0 : 1] = down;
    if (!down) return;
    // Who pressed it? A real press comes with a key / mouse button really being down (or a key
    // event just before). A macro's press comes from nowhere. Works with any mod menu's bot.
    bool sketchBot = bot::injecting() || bot::state() == bot::State::Play;
    bool physical = util::now() - g_lastPhysical < 0.25;
    if (!physical)
        for (int vk : {static_cast<int>(VK_LBUTTON), static_cast<int>(VK_RBUTTON), static_cast<int>(VK_SPACE), static_cast<int>(VK_UP),
                       static_cast<int>('W'), static_cast<int>(VK_RETURN)})
            if (GetAsyncKeyState(vk) & 0x8001) physical = true;  // down now, or pressed since the last check
    if (sketchBot) {
        rec.botDowns++;
        rec.source = "sketch's bot";
    } else if (physical) {
        rec.humanDowns++;
    } else {
        rec.botDowns++;
    }
    if (!rec.macro && rec.botDowns >= 3 && rec.botDowns > rec.humanDowns * 3) {
        rec.macro = true;
        if (rec.source.empty()) rec.source = macroMenus();
    }
}

void onPhysicalInput() { g_lastPhysical = util::now(); }

void afterTick(PlayLayer* pl) {
    if (!usable(pl)) {
        if (at.anchored) {
            thinker().stop();
            at = Attempt{};
        }
        return;
    }
    if (lv.pl != pl) newLevel(pl);
    if (pl->m_isPaused) return;
    loadPhysics();
    thinker().ensure();
    if (lv.index.empty() && pl->m_objects && pl->m_objects->count() > 0) buildIndex(pl);
    if (!lv.savedLoaded) loadSaved(pl);
    if (at.realTicks % 60 == 0 && pl->m_player1) {
        float pct = pl->getCurrentPercent();
        if (pct > 2.f && pct < 99.5f) lv.lenGuess = pl->m_player1->getPositionX() / (pct / 100.f);
    }

    bool dual = pl->m_gameState.m_isDualMode && pl->m_player2;
    bool twoP = pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode;
    Real now[2];
    now[0] = readPlayer(pl->m_player1);
    if (dual) now[1] = readPlayer(pl->m_player2);
    if (!now[0].ok || now[0].dead || (dual && (!now[1].ok || now[1].dead))) return;
    if (at.dead) return;  // waiting for the respawn
    at.realTicks++;
    lv.logTick++;

    // what you're pressing this tick (dual: both icons follow player 1, unless it's a 2-player level)
    bool h0 = lv.hold[0];
    bool h1 = twoP ? lv.hold[1] : lv.hold[0];
    bool press0 = h0 && !at.tickHold[0];
    bool press1 = h1 && !at.tickHold[1];
    at.tickHold[0] = h0;
    at.tickHold[1] = h1;

    // 1. learn the real physics (and the edges of flying parts)
    int count = dual ? 2 : 1;
    float predY = now[0].y, predVy = now[0].vy;
    for (int i = 0; i < count; i++) {
        Real const& a = at.prev[i];
        Real const& b = now[i];
        if (!a.ok) continue;
        if (a.mode != b.mode && i == 0) {
            bool known = false;
            for (float m : lv.modeChanges)
                if (std::fabs(m - b.x) < 8.f) known = true;
            if (!known) lv.modeChanges.push_back(b.x);
        }
        fgcore::Learner::Obs o{};
        o.y0 = a.y; o.vy0 = a.vy; o.y1 = b.y; o.vy1 = b.vy; o.x0 = a.x; o.x1 = b.x;
        o.mode = b.mode;
        o.mini = b.mini; o.up0 = a.up; o.up = b.up;
        o.hold = i == 0 ? h0 : h1;
        o.press = i == 0 ? press0 : press1;
        o.ground0 = a.ground; o.ground1 = b.ground;
        o.sameMode = a.mode == b.mode && a.mini == b.mini;
        g_learn.observe(o, g_prm);
        g_learn.observeSize(b.mode, b.mini, b.hw, b.hh);
        learnBounds(pl, i, a, b);
        if (i == 0) {
            float d = b.x - a.x;
            if (d > 0.3f && d < 6.f && o.sameMode) at.dx = d;
            // what the physics copy says should have happened this tick (for the report)
            if (o.sameMode) {
                fgcore::P p;
                p.y = a.y;
                p.vy = a.vy;
                p.mode = static_cast<uint8_t>(a.mode);
                p.flags = static_cast<uint8_t>((a.up ? fgcore::F_UPSIDE : 0) | (a.mini ? fgcore::F_MINI : 0) | (a.ground ? fgcore::F_GROUND : 0));
                std::vector<Shape const*> none;
                fgcore::Settings set;
                fgcore::Sim::Ctx c{a.x, b.x, &none, &g_prm, &set};
                fgcore::Sim::step(p, o.hold, o.press, c);
                predY = p.y;
                predVy = p.vy;
            }
        }
    }
    if (++g_learnTicks >= 120) {
        g_learnTicks = 0;
        if (g_learn.apply(g_prm)) {
            g_prmDirty = true;
            if (at.realTicks - at.lastLearnRestart >= 600) at.needAnchor = true;  // not too often
        }
    }

    // 2. your path
    for (int i = 0; i < count; i++) {
        auto& t = at.trail[i];
        bool brk = !at.prev[i].ok || std::fabs(now[i].x - at.prev[i].x) > 40.f || std::fabs(now[i].y - at.prev[i].y) > 40.f;
        if (brk && !t.empty()) t.back().brk = true;
        t.push_back({now[i].x, now[i].y, now[i].hw, now[i].hh, false});
        if (t.size() > 30000) t.erase(t.begin(), t.begin() + 10000);
    }

    // 2b. record the run (used if it turns out a macro is playing)
    int players = (dual && !twoP) ? 2 : 1;
    if (cfg().fgFromMacro) {
        if (rec.truth.empty()) rec.players = players;
        if (players != rec.players) rec.broken = true;  // dual started / ended: can't follow that
        if (!rec.broken && rec.truth.size() < 400000) {
            fgcore::State st;
            for (int i = 0; i < players; i++) st.p[i] = toP(pl, now[i]);
            st.held = h0 ? 1 : 0;
            rec.xs.push_back(now[0].x);
            rec.truth.push_back(st);
            if (rec.gathered < now[0].x + 120.f) {
                // the level as it is when you get close (so moved things are where they'll be)
                std::vector<Shape> got;
                float from = std::max(rec.gathered, now[0].x - 80.f);
                gatherShapes(pl, from, now[0].x + 200.f, got);
                for (auto& sh : got)
                    if (rec.ids.insert(sh.id).second) rec.shapes.push_back(sh);
                rec.gathered = now[0].x + 200.f;
            }
        }
        if (rec.macro && !rec.announced) {
            rec.announced = true;
            overlay::toast(("Frame Gaps: " + rec.source + " is playing a macro - recording it").c_str(), overlay::Good);
        }
    }

    // the saved (macro-made) band covers what's on screen: no need to guess live here
    bool covered = !lv.saved.empty() && now[0].x >= lv.savedStart - 5.f && now[0].x + lookUnits(pl, now[0].x) <= lv.savedEnd + 5.f;
    if (covered) {
        lv.everAnchored = true;
        if (at.anchored) {
            thinker().stop();
            at.anchored = false;
            at.snap = Snap{};
            at.prevSnap = Snap{};
            at.hist.clear();
        }
        at.prev[0] = now[0];
        at.prev[1] = dual ? now[1] : Real{};
        return;
    }

    // 3. keep the guess honest: start over when it really can't explain what happened
    char const* why = nullptr;
    if (!at.anchored) why = "start";
    else if (players != at.players || dual != at.dual) why = "dual changed";
    for (int i = 0; i < count && !why; i++)
        if (at.prev[i].ok && (at.prev[i].mode != now[i].mode || at.prev[i].mini != now[i].mini)) why = "portal";
    int inside = -1;
    bool diverged = false;
    if (!why) {
        at.tick++;
        int since = at.realTicks - at.anchorTick;
        thinker().read(at.snap);
        if (at.snap.gen == at.gen) {
            int idx = at.tick - at.snap.first;
            if (idx >= 0 && idx < static_cast<int>(at.snap.ticks.size())) {
                FTick const& f = at.snap.ticks[static_cast<size_t>(idx)];
                bool in = std::fabs(f.x - now[0].x) < 4.f;
                uint32_t k = f.first;
                for (int p = 0; p < players && in; p++) {
                    bool hit = false;
                    for (int n = 0; n < f.n[p] && k + static_cast<uint32_t>(n) < at.snap.spans.size(); n++) {
                        auto const& sp = at.snap.spans[k + static_cast<uint32_t>(n)];
                        if (now[p].y - now[p].hh >= sp.lo - 4.f && now[p].y + now[p].hh <= sp.hi + 4.f) hit = true;
                    }
                    k += f.n[p];
                    if (!hit) in = false;
                }
                inside = in ? 1 : 0;
                at.outside = in ? 0 : at.outside + 1;
                // a few ticks in a row outside the band: the guess was wrong, start again from you
                if (at.outside >= 6 && since >= at.minGap) {
                    why = "you left the band";
                    diverged = true;
                }
            } else if (at.snap.ended && idx >= static_cast<int>(at.snap.ticks.size()) && since >= at.minGap) {
                why = "it saw no way through, but you got through";
                diverged = true;
            }
        }
        if (!why && at.needAnchor && since >= 15) {
            why = "learned something";
            at.lastLearnRestart = at.realTicks;
        }
    }
    if (why) {
        bool seed = diverged || at.needAnchor;
        int since = at.realTicks - at.anchorTick;
        // starting over all the time (noclip, or physics it doesn't know): wait longer between tries
        if (diverged) at.minGap = since < 60 ? std::min(240, at.minGap * 2) : 15;
        at.players = players;
        at.dual = dual;
        at.twoP = twoP;
        anchor(pl, now, players, why, seed);
    }

    // 4. the report log
    {
        TickLog L{};
        L.tick = lv.logTick;
        L.x = now[0].x; L.y = now[0].y; L.vy = now[0].vy; L.hw = now[0].hw; L.hh = now[0].hh;
        L.predY = predY; L.predVy = predVy;
        L.mode = static_cast<uint8_t>(now[0].mode);
        L.flags = static_cast<uint8_t>((now[0].mini ? 1 : 0) | (now[0].up ? 2 : 0) | (h0 ? 4 : 0) | (now[0].ground ? 8 : 0));
        L.inside = static_cast<int8_t>(inside);
        if (lv.log.size() < 6000) lv.log.push_back(L);
        else lv.log[lv.logAt] = L;
        lv.logAt = (lv.logAt + 1) % 6000;
    }

    // 5. hand the thinker the level ahead
    float ahead = now[0].x + lookUnits(pl, now[0].x);
    std::vector<Shape> fresh;
    if (at.gathered < ahead) {
        float from = at.gathered;
        float to = ahead + 300.f;
        gatherShapes(pl, from, to, fresh);
        at.gathered = to;
    }
    float dx = at.dx > 0.3f ? at.dx : 1.3f;
    int target = at.tick + static_cast<int>((ahead - now[0].x) / dx) + 30;
    thinker().feed(fresh, at.gathered, target);

    at.prev[0] = now[0];
    at.prev[1] = dual ? now[1] : Real{};
}

// a whole-level band finished being made: save it (and show it, if you're in that level)
void takeMade() {
    std::vector<HistTick> made;
    std::string key, from;
    if (!producer().take(made, key, from) || made.empty()) return;
    if (key == lv.key && lv.pl) {
        mergeSaved(std::move(made));
        lv.savedFrom = from;
        writeBand(lv.key, lv.saved, from);
        overlay::toast("Frame Gaps for this level are ready! Turn the macro off and play.", overlay::Good);
        return;
    }
    // made for a level you already left: save it for that one
    std::vector<HistTick> old;
    std::string oldFrom;
    readBand(key, old, oldFrom);
    float a = made.front().x, b = made.back().x;
    std::vector<HistTick> keep;
    for (auto& h : old)
        if (h.x < a - 0.5f || h.x > b + 0.5f) keep.push_back(std::move(h));
    for (auto& h : made) keep.push_back(std::move(h));
    std::stable_sort(keep.begin(), keep.end(), [](HistTick const& x, HistTick const& y) { return x.x < y.x; });
    writeBand(key, keep, from);
}

void frame(float) {
    if (producer().state() == 2) takeMade();
    auto pl = GameManager::sharedState()->m_playLayer;
    if (!usable(pl)) {
        if (lv.squares && pl == lv.pl && lv.squares->getParent()) {
            lv.squares->clear();
            lv.squares->setVisible(false);
        }
        return;
    }
    if (pl != lv.pl) return;
    thinker().read(at.snap);
    drawSquares();
}

bool wantLook() {
    auto pl = GameManager::sharedState()->m_playLayer;
    return usable(pl) && pl == lv.pl && lv.everAnchored;
}

bool maskShapes(std::vector<float>& band, std::vector<float>& path, float& unitPerPoint) {
    band.clear();
    path.clear();
    auto pl = lv.pl;
    if (!wantLook() || !pl->m_objectLayer) return false;
    CCSize win = CCDirector::sharedDirector()->getWinSize();
    if (win.width < 1.f || win.height < 1.f) return false;
    Xf xf{pl->m_objectLayer->nodeToWorldTransform(), 2.f / win.width, 2.f / win.height};
    unitPerPoint = std::sqrt(xf.t.a * xf.t.a + xf.t.b * xf.t.b);
    float vx0, vy0, vx1, vy1;
    if (!viewRect(pl, vx0, vy0, vx1, vy1)) return false;
    vx0 -= 60.f;
    vx1 += 60.f;

    // the band: old parts, then the current guess, then (while the new guess is still catching up) the old guess ahead
    std::vector<TickView> ticks;
    ticks.reserve(at.hist.size() + at.snap.ticks.size() + 64);
    auto view = [](HistTick const& h) {
        return TickView{h.x, h.hw, {h.s[0].data(), h.s[1].data()}, {static_cast<int>(h.s[0].size()), static_cast<int>(h.s[1].size())}};
    };
    // 1. the whole-level band made from a macro (if there is one)
    bool haveSaved = !lv.saved.empty();
    if (haveSaved) {
        auto it = std::lower_bound(lv.saved.begin(), lv.saved.end(), vx0, [](HistTick const& h, float v) { return h.x < v; });
        for (; it != lv.saved.end() && it->x <= vx1 + 20.f; ++it) ticks.push_back(view(*it));
    }
    // 2. the live guess, only where the saved band doesn't reach
    auto outsideSaved = [&](float x) { return !haveSaved || x < lv.savedStart - 1.f || x > lv.savedEnd + 1.f; };
    std::vector<TickView> live;
    for (auto const& h : at.hist)
        if (outsideSaved(h.x)) live.push_back(view(h));
    float lastX = live.empty() ? -1e30f : live.back().x;
    if (at.snap.gen == at.gen) {
        addSnapTicks(live, at.snap, -1e30f);
        if (!live.empty()) lastX = live.back().x;
    }
    if (lastX < vx1 && !at.prevSnap.ticks.empty()) addSnapTicks(live, at.prevSnap, lastX + 0.01f);
    else if (lastX >= vx1) at.prevSnap = Snap{};  // caught up: the old guess isn't needed anymore
    if (haveSaved) {
        std::vector<TickView> cut;
        for (auto const& t : live)
            if (outsideSaved(t.x)) cut.push_back(t);
        live.swap(cut);
    }
    ticks.insert(ticks.end(), live.begin(), live.end());
    std::stable_sort(ticks.begin(), ticks.end(), [](TickView const& a, TickView const& b) { return a.x < b.x; });

    for (size_t i = 0; i < ticks.size(); i++) {
        TickView const& a = ticks[i];
        if (a.x < vx0 || a.x > vx1) continue;
        TickView const* b = (i + 1 < ticks.size() && ticks[i + 1].x > a.x && ticks[i + 1].x - a.x < 20.f) ? &ticks[i + 1] : nullptr;
        for (int p = 0; p < 2; p++) {
            for (int k = 0; k < a.n[p]; k++) {
                fgcore::Span const& sa = a.s[p][k];
                bool joined = false;
                if (b) {
                    for (int m = 0; m < b->n[p]; m++) {
                        fgcore::Span const& sb = b->s[p][m];
                        if (sb.lo <= sa.hi + 1.f && sa.lo <= sb.hi + 1.f) {
                            sweep(xf, band, a.x - a.hw, sa.lo, a.x + a.hw, sa.hi, b->x - b->hw, sb.lo, b->x + b->hw, sb.hi);
                            joined = true;
                        }
                    }
                }
                if (!joined) rect(xf, band, a.x - a.hw, sa.lo, a.x + a.hw, sa.hi);
            }
        }
        if (band.size() > 600000) break;
    }
    // your path (you got through there, so it's part of the frame gap too: it goes in the band as well)
    size_t pathStart = path.size();
    for (int p = 0; p < 2; p++) {
        auto const& t = at.trail[p];
        for (size_t i = 0; i < t.size(); i++) {
            Tr const& a = t[i];
            if (a.x < vx0 || a.x > vx1) continue;
            if (!a.brk && i + 1 < t.size()) {
                Tr const& b = t[i + 1];
                sweep(xf, path, a.x - a.hw, a.y - a.hh, a.x + a.hw, a.y + a.hh, b.x - b.hw, b.y - b.hh, b.x + b.hw, b.y + b.hh);
            } else {
                rect(xf, path, a.x - a.hw, a.y - a.hh, a.x + a.hw, a.y + a.hh);
            }
        }
    }
    band.insert(band.end(), path.begin() + static_cast<long>(pathStart), path.end());
    return true;
}

bool isOverlayNode(CCDrawNode* node) { return node && node == lv.squares; }

void overlayNodes(std::vector<CCNode*>& out) {
    if (lv.squares && wantLook()) out.push_back(lv.squares);
}

bool platformerLevel() {
    auto pl = GameManager::sharedState()->m_playLayer;
    return pl && pl->m_isPlatformer;
}

std::string status() {
    auto pl = GameManager::sharedState()->m_playLayer;
    if (!cfg().frameGaps) return "Off";
    if (!pl) return "Open a level to see it";
    if (pl->m_isPlatformer) return "Platformer levels aren't supported (no fixed path)";
    if (predictor::active()) return "Paused while Pathfinder runs";
    if (!at.anchored) return "Starting...";
    // how often you were inside the band lately
    int in = 0, all = 0;
    for (auto const& L : lv.log)
        if (L.inside >= 0) {
            all++;
            in += L.inside;
        }
    char b[200];
    int ahead = at.snap.gen == at.gen ? at.snap.first + static_cast<int>(at.snap.ticks.size()) - at.tick : 0;
    if (all > 0)
        std::snprintf(b, sizeof(b), "Looking %d ticks ahead. You stayed inside the band %d%% of the time.", std::max(0, ahead),
                      static_cast<int>(100.0 * in / all + 0.5));
    else
        std::snprintf(b, sizeof(b), "Looking %d ticks ahead", std::max(0, ahead));
    return b;
}

bool saveReport(std::string& where) {
    std::error_code ec;
    std::filesystem::create_directories(paths::save(), ec);
    auto path = paths::save() / "frame gaps report.txt";
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    auto pl = GameManager::sharedState()->m_playLayer;
    f << "sketch Frame Gaps report\n";
    f << "level: " << (pl && pl->m_level ? std::string(pl->m_level->m_levelName) : std::string("(none)")) << "\n";
    char b[400];
    // learned physics
    f << "\n[learned physics]\n";
    std::snprintf(b, sizeof(b), "tp %.5f  waveSlope %.4f %.4f  speedScale %.4f\n", g_prm.tpLearned, g_prm.waveSlope[0], g_prm.waveSlope[1], g_prm.speedScale);
    f << b;
    for (int k = 0; k < 128; k++)
        if (g_prm.accel[k] != 0.f) {
            std::snprintf(b, sizeof(b), "accel %s mini=%d up=%d hold=%d falling=%d : %.6f\n", modeName(k & 7), (k >> 3) & 1, (k >> 4) & 1,
                          (k >> 5) & 1, (k >> 6) & 1, g_prm.accel[k]);
            f << b;
        }
    for (int k = 0; k < 32; k++) {
        if (g_prm.capUp[k] != 0.f || g_prm.capDown[k] != 0.f || g_prm.jumpV[k] != 0.f) {
            std::snprintf(b, sizeof(b), "%s mini=%d up=%d : capUp %.4f capDown %.4f jump %.4f\n", modeName(k & 7), (k >> 3) & 1, (k >> 4) & 1,
                          g_prm.capUp[k], g_prm.capDown[k], g_prm.jumpV[k]);
            f << b;
        }
    }
    for (int m = 0; m < 8; m++)
        for (int s = 0; s < 2; s++)
            if (g_prm.half[m][s][0] > 0.f) {
                std::snprintf(b, sizeof(b), "hitbox %s mini=%d : %.2f x %.2f\n", modeName(m), s, g_prm.half[m][s][0] * 2.f, g_prm.half[m][s][1] * 2.f);
                f << b;
            }
    f << "\n[floors / ceilings you touched]\n";
    for (auto const& bd : lv.bounds) {
        std::snprintf(b, sizeof(b), "x %.1f  %s %.2f\n", bd.x, bd.ceil ? "ceiling" : "floor", bd.y);
        f << b;
    }
    f << "\n[mode changes at x]\n";
    for (float m : lv.modeChanges) {
        std::snprintf(b, sizeof(b), "%.1f\n", m);
        f << b;
    }
    f << "\n[restarts and events]\n";
    for (auto const& e : lv.events) {
        std::snprintf(b, sizeof(b), "tick %d  x %.1f  y %.1f  %s\n", e.tick, e.x, e.y, e.what.c_str());
        f << b;
    }
    f << "\n[ticks: tick x y vy w h mode flags(1 mini,2 upside,4 hold,8 ground) inside predY predVy]\n";
    size_t n = lv.log.size();
    for (size_t i = 0; i < n; i++) {
        TickLog const& L = lv.log[(n < 6000 ? i : (lv.logAt + i) % n)];
        std::snprintf(b, sizeof(b), "%d %.3f %.4f %.5f %.2f %.2f %s %d %d %.4f %.5f\n", L.tick, L.x, L.y, L.vy, L.hw * 2.f, L.hh * 2.f, modeName(L.mode),
                      L.flags, L.inside, L.predY, L.predVy);
        f << b;
    }
    where = util::pathStr(path);
    return true;
}

std::string macroStatus() {
    if (!cfg().fgFromMacro) return "";
    char b[220];
    if (producer().state() == 1) {
        std::snprintf(b, sizeof(b), "Making this level's frame gaps from the macro run: %d%%", static_cast<int>(producer().progress() * 100.f));
        return b;
    }
    auto pl = GameManager::sharedState()->m_playLayer;
    if (rec.macro && pl) return "Recording the macro that's playing (" + rec.source + ")";
    if (!lv.saved.empty() && pl) {
        if (lv.lenGuess > 1.f) {
            int a = static_cast<int>(std::clamp(lv.savedStart / lv.lenGuess, 0.f, 1.f) * 100.f);
            int e = static_cast<int>(std::clamp(lv.savedEnd / lv.lenGuess, 0.f, 1.f) * 100.f + 0.5f);
            std::snprintf(b, sizeof(b), "This level's gaps are ready (%d%% - %d%%, made from %s)", a, e, lv.savedFrom.c_str());
        } else {
            std::snprintf(b, sizeof(b), "This level's gaps are ready (made from %s)", lv.savedFrom.c_str());
        }
        return b;
    }
    return "No macro run for this level yet";
}

bool hasSaved() { return !lv.saved.empty(); }

void deleteSaved() {
    if (lv.key.empty()) return;
    std::error_code ec;
    std::filesystem::remove(bandFile(lv.key), ec);
    lv.saved.clear();
    setSavedRange();
}

void forgetPhysics() {
    g_prm = fgcore::Params{};
    g_learn.clear();
    g_prmDirty = true;
    savePhysics();
    if (at.anchored) at.needAnchor = true;
}

void saveLearned() { savePhysics(); }

}  // namespace framegaps
