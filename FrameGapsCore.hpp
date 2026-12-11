#pragma once
// The "brain" of Frame Gaps. Plain C++ (no game code) so it can be tested
// with a pretend level. FrameGaps.cpp connects it to Geometry Dash.
//
// What it works out: every place the player's hitbox can be, tick by tick,
// and still get through alive (the green band).
//  1. Start from the real player (position, speed, mode, gravity, size).
//  2. Every tick, try both "holding" and "not holding". Two states that end
//     up (almost) the same are merged, so it doesn't explode.
//  3. Going back from the end, only states that still have a way to survive
//     are kept. What's left is the frame gap.
// It uses its own copy of the game's physics (cube, ship, ball, UFO, wave,
// robot, spider, swing), with portals, pads and orbs, and it can learn the
// exact numbers by watching the real player (see Params / Learner).
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

namespace fgcore {

enum Mode : uint8_t { Cube = 0, Ship, Ball, Ufo, Wave, Robot, Spider, Swing, ModeCount };

// what a piece of the level does to the player
enum class Kind : uint8_t {
    Hazard,    // touch it = dead
    Solid,     // a block: land on it / hit your head / die hitting its side
    Slope,     // a solid triangle (3 points)
    ModePortal,   // sub = Mode
    GravPortal,   // sub: 0 normal, 1 upside down, 2 toggle
    SizePortal,   // sub: 0 normal, 1 mini
    SpeedPortal,  // sub: 0..4 (0.5x .. 4x)
    Pad,       // sub: PadType
    Orb,       // sub: OrbType
    Stop,      // something it can't predict (teleport, dash orb, dual portal...): the guess ends there
};
enum PadType : uint8_t { PadYellow = 0, PadPink, PadRed, PadGravity, PadSpider };
enum OrbType : uint8_t { OrbYellow = 0, OrbPink, OrbRed, OrbGravity, OrbGreen, OrbBlack, OrbSpider };

struct Shape {
    Kind kind = Kind::Solid;
    uint8_t sub = 0;
    uint8_t geo = 0;   // 0 box, 1 polygon (n points, convex), 2 circle
    uint8_t n = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // bounding box
    float px[4] = {}, py[4] = {};          // polygon
    float cx = 0, cy = 0, r = 0;           // circle
    int id = 0;                            // unique per object
};

// Something that can hand out the level's shapes in a stretch of x.
class World {
public:
    virtual ~World() = default;
    // every shape whose box touches x0..x1 (repeats are fine, `id` tells them apart)
    virtual void gather(float x0, float x1, std::vector<Shape>& out) = 0;
    // shapes are known up to this x (the guess never asks past it)
    virtual float coverage() const { return 1e30f; }
};

// One player's physics state (the x position is the same for everyone, see Sim).
struct P {
    float y = 0, vy = 0;
    int16_t floor = -30000, ceil = 30000;  // the level's floor / ceiling for this player (units)
    uint8_t mode = Cube;
    uint8_t flags = 0;  // F_* below
    uint8_t boost = 0;  // robot: boost ticks left
    uint8_t pad = 0;
    int32_t touch = -1; // the last orb / pad / toggle portal used (not used again while touching it)
};
enum : uint8_t { F_UPSIDE = 1, F_MINI = 2, F_GROUND = 4, F_DEAD = 8 };

struct State {
    P p[2];
    uint8_t held = 0;  // was the button held last tick
};

// The numbers of the physics. Defaults are Geometry Dash's (as known); the
// Learner can replace them with exactly what the real game does.
struct Params {
    float g = 0.958199f;     // gravity
    float tj = 0.225f;       // gravity step per tick (1/240 s, in 60 fps frames, x0.9)
    float tp = 0.225f;       // position step per tick
    float jump = 11.180032f; // cube jump
    float term = 15.f;       // fastest fall (cube, ball, robot, spider)
    float waveSlope[2] = {1.f, 2.f};  // wave: y per x (normal, mini)
    // learned extras (0 = use the formula). Index: see Params::key()
    float accel[256] = {};   // change of vy per tick while flying freely
    float capUp[64] = {}, capDown[64] = {};  // fastest up / down (world, not gravity frame)
    float jumpV[64] = {};    // velocity right after a jump (gravity frame, > 0)
    float half[ModeCount][2][2] = {};  // hitbox half width / height per mode, mini
    float tpLearned = 0.f;
    // x moved per tick at each speed (0.5x, 1x, 2x, 3x, 4x), times speedScale
    float speeds[5] = {251.16f / 240.f, 311.58f / 240.f, 387.42f / 240.f, 468.f / 240.f, 576.f / 240.f};
    float speedScale = 1.f;
    // key for accel: mode, mini, upside, holding, falling
    static int key(int mode, bool mini, bool up, bool hold, bool falling) {
        return (mode & 7) | (mini ? 8 : 0) | (up ? 16 : 0) | (hold ? 32 : 0) | (falling ? 64 : 0);
    }
    static int key2(int mode, bool mini, bool up) { return (mode & 7) | (mini ? 8 : 0) | (up ? 16 : 0); }
    float halfW(int mode, bool mini) const;
    float halfH(int mode, bool mini) const;
};

// Watches the real player and learns the exact physics numbers.
class Learner {
public:
    struct Obs {
        float y0, vy0, y1, vy1, x0, x1;
        int mode;
        bool mini, up0, up, hold, press, ground0, ground1, sameMode;
    };
    void observe(Obs const& o, Params const& now);
    void observeSize(int mode, bool mini, float hw, float hh);
    // write what it learned into p. Returns true if something changed a lot since last time.
    bool apply(Params& p);
    void clear();

private:
    struct Ring {
        float v[24] = {};
        uint8_t n = 0, at = 0;
        void add(float x) { v[at] = x; at = static_cast<uint8_t>((at + 1) % 24); if (n < 24) n++; }
        bool median(float& out) const;
    };
    Ring m_accel[128], m_capUp[32], m_capDown[32], m_jump[32], m_tp, m_slope[2];
    float m_half[ModeCount][2][2] = {};
    uint32_t m_count = 0, m_applied = 0;
    Params m_last;
};

// The band at one tick: where the hitbox can be and still survive.
struct Span {
    float lo, hi;  // world y of the hitbox's bottom / top edge
};
struct BandTick {
    float x = 0;        // hitbox center x
    float hw = 15.f;    // hitbox half width
    std::vector<Span> s[2];  // per player
};

struct Settings {
    int cap = 2048;        // most states kept per tick
    float qy = 0.25f;      // states closer than this (units) are merged (wave: twice this)
    int keepTicks = 360;   // how far behind the newest tick states are kept (older ones are final)
    float killBelow = -1e9f, killAbove = 1e9f;  // outside = out of the level
};

class Sim {
public:
    // start from the real player(s) at tick 0. dx = x moved per tick.
    void start(World* w, Params const& prm, Settings const& s, State const& first, int players, float x, float dx);
    // start from several states at once (the real one plus ones an older guess still had)
    void start(World* w, Params const& prm, Settings const& s, std::vector<State> const& firsts, int players, float x, float dx);
    // the states at this tick that can still get through (false if that tick isn't kept anymore)
    bool aliveAt(int tick, std::vector<State>& out) const;
    // Follow a real run (a macro): xs[t] = x at tick t, truth[t] = the real state then. Whenever the
    // real state isn't among the guessed ones it's added, so the guess can never lose the real path.
    // (The vectors must stay alive while the Sim uses them.)
    void follow(std::vector<float> const* xs, std::vector<State> const* truth, float tol) {
        m_xs = xs;
        m_truth = truth;
        m_truthTol = tol;
    }
    void clear();
    bool running() const { return m_world != nullptr; }
    // add up to n more ticks (returns how many it added; 0 = nothing alive anymore / stopped)
    int extend(int n);
    // work out who survives again and remake the band (cheap; after extend)
    void finish();

    int ticks() const { return m_base + static_cast<int>(m_layers.size()); }  // ticks simulated so far (+1 = tick 0)
    int base() const { return m_base; }
    bool ended() const { return m_ended; }
    int players() const { return m_players; }
    BandTick const* band(int tick) const;  // nullptr if not there (yet / anymore)
    int bandFirst() const { return m_bandFirst; }
    int bandCount() const { return static_cast<int>(m_band.size()); }
    float xAt(int tick) const;
    float lastX() const { return m_layers.empty() ? 0.f : m_layers.back().x; }
    // is a real player at tick `tick` somewhere the guess thinks is possible?
    bool contains(int tick, int player, float y, float tol) const;
    size_t states(int tick) const;
    Params const& params() const { return m_prm; }

    // one tick of physics for one player (public for tests)
    struct Ctx {
        float x0, x1;  // center x before / after the move
        std::vector<Shape const*> const* around;  // shapes around x1 (not "near": a Windows macro)
        Params const* prm;
        Settings const* set;
    };
    enum class Out { Alive, Dead, Stop };
    static Out step(P& p, bool hold, bool press, Ctx const& c);

private:
    struct Layer {
        float x = 0;
        std::vector<State> st;
        std::vector<int32_t> kid[2];
        std::vector<uint8_t> alive;
    };
    void prepareShapes(float x0, float x1);
    void insert(Layer& L, State const& s, int32_t& outIdx);
    void rehash(Layer& L);
    uint64_t keyOf(State const& s) const;
    float score(State const& s) const;

    World* m_world = nullptr;
    Params m_prm;
    Settings m_set;
    int m_players = 1;
    float m_dx = 1.3f;
    int m_base = 0;                // tick of m_layers[0]
    std::deque<Layer> m_layers;    // ticks m_base .. m_base + size - 1
    bool m_ended = false;
    // shapes
    std::vector<Shape> m_shapes;   // gathered so far (sorted by x0 on add)
    std::vector<int> m_seen;       // ids already gathered (sorted)
    float m_gathered = -1e9f;      // shapes gathered up to this x
    size_t m_next = 0;             // next shape (by x0) to become active
    std::vector<Shape const*> m_active, m_near;
    // merging
    std::vector<uint64_t> m_hk;
    std::vector<int32_t> m_hv;     // -> m_bucket
    std::vector<std::pair<int32_t, int32_t>> m_bucket;  // per merge bucket: least-out, most-out state
    float m_coarse = 1.f;
    // band
    std::vector<BandTick> m_band;  // ticks m_bandFirst ..
    int m_bandFirst = 0;
    int m_doneUpTo = -1;  // newest tick at the last finish()
    std::vector<float> const* m_xs = nullptr;
    std::vector<State> const* m_truth = nullptr;
    float m_truthTol = 2.5f;
public:
    int m_injected = 0;  // how often the real run had to be added (= how often the physics copy was off)
};

}  // namespace fgcore
