#include "FrameGaps.hpp"
#include "Config.hpp"
#include "FrameGapsCore.hpp"
#include "Predict.hpp"
#include "Util.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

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
                    sim.start(&world, si.prm, si.set, si.state, si.players, si.x, si.dx);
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

struct G {
    PlayLayer* pl = nullptr;
    // level objects
    std::vector<Obj> index;
    std::vector<Obj> big;  // very wide objects (always checked)
    float maxHalf = 60.f;
    PlayLayer* indexFor = nullptr;
    unsigned indexCount = 0;
    int indexAt = 0;
    float gathered = -1e9f;
    // the guess
    bool anchored = false;
    bool dead = false;
    int gen = -1;
    int tick = 0;             // ticks since the guess started
    int anchorTick = 0;       // real ticks counter at the last start
    int realTicks = 0;
    int players = 1;
    bool dual = false, twoP = false;
    Real prev[2];
    bool hold[2] = {false, false}, tickHold[2] = {false, false};
    float dx = 0.f;
    std::vector<Tr> trail[2];
    std::vector<HistTick> hist;
    Snap snap;
    bool needAnchor = false;
    int restarts = 0;
    int minGap = 15;          // ticks between "it can't explain this" restarts
    // drawing
    CCDrawNode* squares = nullptr;
    // ground lines: 0 = the line is where the ground layer is, 90 = 90 units above it, -1 = don't know yet
    int groundOff = -1;
};
G g;

// physics learned by watching you (kept while the game is open)
fgcore::Params g_prm;
fgcore::Learner g_learn;
int g_learnTicks = 0;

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
    r.ok = r.hw > 0.5f && r.hh > 0.5f && std::isfinite(r.x) && std::isfinite(r.y);
    return r;
}

void buildIndex(PlayLayer* pl) {
    g.index.clear();
    g.big.clear();
    g.maxHalf = 60.f;
    g.indexFor = pl;
    g.indexCount = 0;
    if (!pl->m_objects) return;
    ccArray* all = pl->m_objects->data;
    unsigned n = all ? all->num : 0u;
    g.indexCount = n;
    g.index.reserve(n / 3 + 16);
    for (unsigned i = 0; i < n; i++) {
        auto* o = static_cast<GameObject*>(all->arr[i]);
        if (!o || !relevant(o)) continue;
        CCSize cs = o->getContentSize();
        float half = std::max(cs.width * std::fabs(o->getScaleX()), cs.height * std::fabs(o->getScaleY())) * 0.5f;
        Obj ob{o, o->getPositionX(), static_cast<int>(i)};
        if (half > 400.f) g.big.push_back(ob);
        else {
            g.maxHalf = std::max(g.maxHalf, half + 10.f);
            g.index.push_back(ob);
        }
    }
    std::sort(g.index.begin(), g.index.end(), [](Obj const& a, Obj const& b) { return a.x < b.x; });
}

void gatherShapes(PlayLayer* pl, float x0, float x1, std::vector<Shape>& out) {
    Shape s;
    auto take = [&](Obj const& ob) {
        if (toShape(pl, ob.o, ob.id, g.players, s) && s.x1 >= x0 && s.x0 <= x1) out.push_back(s);
    };
    auto it = std::lower_bound(g.index.begin(), g.index.end(), x0 - g.maxHalf, [](Obj const& a, float v) { return a.x < v; });
    for (; it != g.index.end() && it->x <= x1 + g.maxHalf; ++it) take(*it);
    for (auto const& ob : g.big) take(ob);
}

// where a ground layer's line is, in level units (nullopt-ish: false if hidden)
bool groundLine(PlayLayer* pl, CCNode* layer, float& y) {
    if (!layer || !layer->isVisible() || !layer->getParent() || !pl->m_objectLayer) return false;
    CCPoint w = layer->getParent()->convertToWorldSpace(layer->getPosition());
    y = pl->m_objectLayer->convertToNodeSpace(w).y;
    return std::isfinite(y);
}

// learn how the ground layers line up with the real floor / ceiling
void calibrateGround(PlayLayer* pl, Real const& r) {
    if (!r.ground) return;
    float raw = 0.f;
    int old = g.groundOff;
    if (!r.up && groundLine(pl, pl->m_groundLayer, raw)) {
        float bottom = r.y - r.hh;
        if (std::fabs(bottom - raw) < 3.f) g.groundOff = 0;
        else if (std::fabs(bottom - (raw + 90.f)) < 3.f) g.groundOff = 90;
    } else if (r.up && groundLine(pl, pl->m_groundLayer2, raw)) {
        float top = r.y + r.hh;
        if (std::fabs(top - raw) < 3.f) g.groundOff = 0;
        else if (std::fabs(top - (raw - 90.f)) < 3.f) g.groundOff = 90;
    }
    if (old != g.groundOff && old != -1) g.needAnchor = true;
}

void boundsFor(PlayLayer* pl, Real const& r, int16_t& floorY, int16_t& ceilY) {
    floorY = 90;
    ceilY = 30000;
    bool walker = r.mode == fgcore::Cube || r.mode == fgcore::Robot;
    float a = 0.f, b = 0.f;
    bool ha = groundLine(pl, pl->m_groundLayer, a);
    bool hb = groundLine(pl, pl->m_groundLayer2, b);
    int off = g.groundOff;
    if (off < 0) off = (ha && hb && b - a > 390.f) ? 90 : 0;  // a guess until it can check
    if (ha) a += static_cast<float>(off);
    if (hb) b -= static_cast<float>(off);
    if (walker && r.y - r.hh >= 88.f) ha = false;  // cube / robot parts: the normal floor
    if (ha && a <= r.y - r.hh + 2.f && a > -2000.f) floorY = static_cast<int16_t>(std::lround(a));
    if (hb && b >= r.y + r.hh - 2.f && b < 20000.f && (!ha || b > a + 40.f)) ceilY = static_cast<int16_t>(std::lround(b));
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

float lookUnits(PlayLayer* pl) {
    CCSize win = CCDirector::sharedDirector()->getWinSize();
    float sc = 1.f;
    if (pl->m_objectLayer) {
        CCAffineTransform t = pl->m_objectLayer->nodeToWorldTransform();
        sc = std::sqrt(t.a * t.a + t.b * t.b);
    }
    if (!(sc > 0.05f)) sc = 1.f;
    return win.width / sc * 1.3f + 150.f;
}

// keep the old band (the part already passed) when the guess starts over
void keepHistory(int upToTick) {
    if (g.snap.gen != g.gen) return;
    for (size_t i = 0; i < g.snap.ticks.size(); i++) {
        int t = g.snap.first + static_cast<int>(i);
        if (t >= upToTick) break;
        FTick const& f = g.snap.ticks[i];
        HistTick h;
        h.x = f.x;
        h.hw = f.hw;
        uint32_t at = f.first;
        for (int p = 0; p < 2; p++)
            for (int k = 0; k < f.n[p] && at < g.snap.spans.size(); k++) h.s[p].push_back(g.snap.spans[at++]);
        if (!h.s[0].empty() || !h.s[1].empty()) g.hist.push_back(std::move(h));
    }
    if (g.hist.size() > 6000) g.hist.erase(g.hist.begin(), g.hist.begin() + static_cast<long>(g.hist.size() - 6000));
}

void anchor(PlayLayer* pl, Real const* r, int players) {
    if (g.anchored) keepHistory(g.tick);
    fgcore::State st;
    for (int i = 0; i < players; i++) st.p[i] = toP(pl, r[i]);
    st.held = g.tickHold[0] ? 1 : 0;
    StartInfo si;
    si.state = st;
    si.players = players;
    si.x = r[0].x;
    // speed: what the player really moved last tick, else the speed table
    float dx = g.dx;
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
    si.set.cap = 2048;
    si.set.keepTicks = 360;
    float lowest = r[0].y, highest = r[0].y;
    for (int i = 1; i < players; i++) {
        lowest = std::min(lowest, r[i].y);
        highest = std::max(highest, r[i].y);
    }
    si.set.killBelow = std::min(lowest, 90.f) - 400.f;
    si.set.killAbove = highest + 900.f;
    // the level from a bit behind to well ahead goes along with the start
    std::vector<Shape> shapes;
    float to = r[0].x + lookUnits(pl) + 300.f;
    gatherShapes(pl, r[0].x - 80.f, to, shapes);
    int target = static_cast<int>((to - 300.f - r[0].x) / dx) + 30;
    g.gen = thinker().restart(si, shapes, to, target);
    g.anchored = true;
    g.tick = 0;
    g.anchorTick = g.realTicks;
    g.gathered = to;
    g.needAnchor = false;
    g.restarts++;
}

void resetAll() {
    thinker().stop();
    PlayLayer* keep = g.pl;
    auto index = std::move(g.index);
    auto big = std::move(g.big);
    float maxHalf = g.maxHalf;
    PlayLayer* indexFor = g.indexFor;
    unsigned indexCount = g.indexCount;
    int groundOff = g.groundOff;
    CCDrawNode* sq = g.squares;
    g = G{};
    g.pl = keep;
    g.index = std::move(index);
    g.big = std::move(big);
    g.maxHalf = maxHalf;
    g.indexFor = indexFor;
    g.indexCount = indexCount;
    g.groundOff = groundOff;
    g.squares = sq;
}

bool usable(PlayLayer* pl) {
    return pl && cfg().frameGaps && !pl->m_isPlatformer && pl->m_objectLayer && !predictor::active();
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

void drawSquares() {
    auto pl = g.pl;
    if (!pl || !pl->m_objectLayer) return;
    bool show = wantLook() && cfg().fgSquares;
    if (!g.squares && show) {
        g.squares = CCDrawNode::create();
        if (!g.squares) return;
        g.squares->setBlendFunc(ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
        pl->m_objectLayer->addChild(g.squares, 9999);
    }
    if (!g.squares) return;
    g.squares->clear();
    g.squares->setVisible(show);
    if (!show) return;
    ccColor4F fill{88 / 255.f, 154 / 255.f, 219 / 255.f, 0.9f};
    ccColor4F line{171 / 255.f, 90 / 255.f, 104 / 255.f, 1.f};
    for (int i = 0; i < 2; i++) {
        PlayerObject* p = i == 0 ? pl->m_player1 : pl->m_player2;
        if (!p || (i == 1 && !pl->m_gameState.m_isDualMode)) continue;
        Real r = readPlayer(p);
        if (!r.ok) continue;
        CCPoint v[4] = {ccp(r.x - r.hw, r.y - r.hh), ccp(r.x + r.hw, r.y - r.hh), ccp(r.x + r.hw, r.y + r.hh), ccp(r.x - r.hw, r.y + r.hh)};
        g.squares->drawPolygon(v, 4, fill, 0.6f, line);
    }
}

}  // namespace

// ---------------------------------------------------------------------------
void onLevelEnter() {
    thinker().stop();
    g = G{};
}

void onReset(PlayLayer* pl) {
    resetAll();
    g.pl = pl;
}

void onDeath(PlayLayer* pl, PlayerObject*) {
    if (pl != g.pl) return;
    g.dead = true;
    for (auto& t : g.trail)
        if (!t.empty()) t.back().brk = true;
}

void onQuit() {
    thinker().stop();
    g = G{};
}

void onButton(PlayLayer* pl, bool down, int button, bool isPlayer1) {
    if (button != 1) return;
    (void)pl;
    g.hold[isPlayer1 ? 0 : 1] = down;
}

void afterTick(PlayLayer* pl) {
    if (!usable(pl)) {
        if (g.anchored) resetAll();
        return;
    }
    if (g.pl != pl) {
        thinker().stop();
        g = G{};
        g.pl = pl;
    }
    if (pl->m_isPaused) return;
    thinker().ensure();
    // the level's object list (made again if objects were added, at most every second)
    if (g.indexFor != pl || (pl->m_objects && pl->m_objects->count() != g.indexCount && g.realTicks - g.indexAt >= 240)) {
        buildIndex(pl);
        g.indexAt = g.realTicks;
    }

    bool dual = pl->m_gameState.m_isDualMode && pl->m_player2;
    bool twoP = pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode;
    Real now[2];
    now[0] = readPlayer(pl->m_player1);
    if (dual) now[1] = readPlayer(pl->m_player2);
    if (!now[0].ok || now[0].dead || (dual && (!now[1].ok || now[1].dead))) return;
    if (g.dead) return;  // waiting for the respawn
    g.realTicks++;

    // what you're pressing this tick (dual: both icons follow player 1, unless it's a 2-player level)
    bool h0 = g.hold[0];
    bool h1 = twoP ? g.hold[1] : g.hold[0];
    bool press0 = h0 && !g.tickHold[0];
    bool press1 = h1 && !g.tickHold[1];
    g.tickHold[0] = h0;
    g.tickHold[1] = h1;

    // 1. learn the real physics
    int count = dual ? 2 : 1;
    for (int i = 0; i < count; i++) {
        Real const& a = g.prev[i];
        Real const& b = now[i];
        if (!a.ok) continue;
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
        calibrateGround(pl, b);
        if (i == 0) {
            float d = b.x - a.x;
            if (d > 0.3f && d < 6.f && o.sameMode) g.dx = d;
        }
    }
    if (++g_learnTicks >= 120) {
        g_learnTicks = 0;
        if (g_learn.apply(g_prm)) g.needAnchor = true;
    }

    // 2. your path
    for (int i = 0; i < count; i++) {
        auto& t = g.trail[i];
        bool brk = !g.prev[i].ok || std::fabs(now[i].x - g.prev[i].x) > 40.f || std::fabs(now[i].y - g.prev[i].y) > 40.f;
        if (brk && !t.empty()) t.back().brk = true;
        t.push_back({now[i].x, now[i].y, now[i].hw, now[i].hh, false});
        if (t.size() > 30000) t.erase(t.begin(), t.begin() + 10000);
    }

    // 3. keep the guess honest: start over when it can't explain what really happened
    int players = (dual && !twoP) ? 2 : 1;
    bool restart = !g.anchored || players != g.players || dual != g.dual;
    for (int i = 0; i < count && !restart; i++)
        if (g.prev[i].ok && (g.prev[i].mode != now[i].mode || g.prev[i].mini != now[i].mini)) restart = true;
    bool diverged = false;
    if (!restart && g.anchored) {
        g.tick++;
        int since = g.realTicks - g.anchorTick;
        thinker().read(g.snap);
        if (g.snap.gen == g.gen) {
            int idx = g.tick - g.snap.first;
            if (idx >= 0 && idx < static_cast<int>(g.snap.ticks.size())) {
                FTick const& f = g.snap.ticks[static_cast<size_t>(idx)];
                bool inside = std::fabs(f.x - now[0].x) < 3.f;
                uint32_t at = f.first;
                for (int p = 0; p < players && inside; p++) {
                    bool hit = false;
                    for (int k = 0; k < f.n[p] && at + static_cast<uint32_t>(k) < g.snap.spans.size(); k++) {
                        auto const& sp = g.snap.spans[at + static_cast<uint32_t>(k)];
                        if (now[p].y - now[p].hh >= sp.lo - 3.f && now[p].y + now[p].hh <= sp.hi + 3.f) hit = true;
                    }
                    at += f.n[p];
                    if (!hit) inside = false;
                }
                if (!inside && since >= g.minGap) restart = diverged = true;
            } else if (g.snap.ended && idx >= static_cast<int>(g.snap.ticks.size()) && since >= g.minGap) {
                restart = diverged = true;  // it thought there was no way through, but you're still alive
            }
        }
        if (g.needAnchor && since >= 120) restart = true;
    }
    if (restart) {
        // starting over all the time (noclip, or physics it doesn't know): wait longer between tries
        int since = g.realTicks - g.anchorTick;
        if (diverged) g.minGap = since < 60 ? std::min(240, g.minGap * 2) : 15;
        g.players = players;
        g.dual = dual;
        g.twoP = twoP;
        anchor(pl, now, players);
    }

    // 4. hand the thinker the level ahead
    float ahead = now[0].x + lookUnits(pl);
    std::vector<Shape> fresh;
    if (g.gathered < ahead) {
        float from = g.gathered;
        float to = ahead + 300.f;
        gatherShapes(pl, from, to, fresh);
        g.gathered = to;
    }
    float dx = g.dx > 0.3f ? g.dx : 1.3f;
    int target = g.tick + static_cast<int>((ahead - now[0].x) / dx) + 30;
    thinker().feed(fresh, g.gathered, target);

    g.prev[0] = now[0];
    g.prev[1] = dual ? now[1] : Real{};
}

void frame(float) {
    auto pl = GameManager::sharedState()->m_playLayer;
    if (!usable(pl)) {
        if (g.squares && pl == g.pl && g.squares->getParent()) {
            g.squares->clear();
            g.squares->setVisible(false);
        }
        return;
    }
    if (pl != g.pl) return;
    thinker().read(g.snap);
    drawSquares();
}

bool wantLook() {
    auto pl = GameManager::sharedState()->m_playLayer;
    return usable(pl) && pl == g.pl;
}

bool maskShapes(std::vector<float>& band, std::vector<float>& path, float& unitPerPoint) {
    band.clear();
    path.clear();
    auto pl = g.pl;
    if (!wantLook() || !pl->m_objectLayer) return false;
    CCSize win = CCDirector::sharedDirector()->getWinSize();
    if (win.width < 1.f || win.height < 1.f) return false;
    Xf xf{pl->m_objectLayer->nodeToWorldTransform(), 2.f / win.width, 2.f / win.height};
    unitPerPoint = std::sqrt(xf.t.a * xf.t.a + xf.t.b * xf.t.b);
    // what part of the level is on screen
    float det = xf.t.a * xf.t.d - xf.t.b * xf.t.c;
    if (std::fabs(det) < 1e-6f) return false;
    float vx0 = 1e30f, vx1 = -1e30f;
    for (int i = 0; i < 4; i++) {
        float wx = (i & 1) ? win.width : 0.f, wy = (i & 2) ? win.height : 0.f;
        float lx = (xf.t.d * (wx - xf.t.tx) - xf.t.c * (wy - xf.t.ty)) / det;
        vx0 = std::min(vx0, lx);
        vx1 = std::max(vx1, lx);
    }
    vx0 -= 60.f;
    vx1 += 60.f;

    // the band: old parts first, then the current guess, as one strip of ticks
    std::vector<TickView> ticks;
    ticks.reserve(g.hist.size() + g.snap.ticks.size());
    for (auto const& h : g.hist)
        ticks.push_back({h.x, h.hw, {h.s[0].data(), h.s[1].data()}, {static_cast<int>(h.s[0].size()), static_cast<int>(h.s[1].size())}});
    if (g.snap.gen == g.gen) {
        for (auto const& f : g.snap.ticks) {
            if (f.first + f.n[0] + f.n[1] > g.snap.spans.size()) continue;
            ticks.push_back({f.x, f.hw, {g.snap.spans.data() + f.first, g.snap.spans.data() + f.first + f.n[0]}, {f.n[0], f.n[1]}});
        }
    }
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
    // your path
    for (int p = 0; p < 2; p++) {
        auto const& t = g.trail[p];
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
    return true;
}

bool isOverlayNode(CCDrawNode* node) { return node && node == g.squares; }

void overlayNodes(std::vector<CCNode*>& out) {
    if (g.squares && wantLook()) out.push_back(g.squares);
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
    if (!g.anchored) return "Starting...";
    char b[160];
    int ahead = g.snap.gen == g.gen ? g.snap.first + static_cast<int>(g.snap.ticks.size()) - g.tick : 0;
    std::snprintf(b, sizeof(b), "Looking %d ticks ahead%s", std::max(0, ahead), g.snap.gen == g.gen && g.snap.ended ? " (no way through ahead!)" : "");
    return b;
}

}  // namespace framegaps
