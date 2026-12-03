#include "PredictCore.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace predict {

namespace {
int64_t i64(uint32_t v) { return static_cast<int64_t>(v); }
bool bit(uint8_t mask, int p) { return ((mask >> p) & 1u) != 0; }
}  // namespace

// ---------------------------------------------------------------------------
//  Start / stop
// ---------------------------------------------------------------------------

void Planner::start(Sim* sim, Settings const& s) {
    stop();
    m_sim = sim;
    m_set = s;
    if (m_set.snapEvery < 1) m_set.snapEvery = 1;
    if (m_set.maxOptions < 1) m_set.maxOptions = 1;
    if (m_set.maxSnaps < 8) m_set.maxSnaps = 8;
    m_players = sim->players() >= 2 ? 2 : 1;
    m_stats = Stats{};
    m_farthest = 0;
    m_farthestAt = 0;
    m_failsSinceProgress = 0;
    m_jumpLevel = 0;
    m_detourDist = 4;
    m_wild = 0;
    m_rng = 0x9E3779B9u;
    m_winTick = 0;
    m_exact = false;
    m_exactBase = 0;
    m_lastWho = 0;
    m_tl.clear();
    m_choices.clear();
    m_front = Frontier{};
    m_msg = "Thinking...";
    m_sim->setRecording(false);
    m_sim->restart();
    m_cur = 0;
    m_curValid = true;
    addSnap(0);
    if (m_snaps.empty()) {
        m_phase = Phase::Failed;
        m_msg = "Couldn't save a checkpoint in this level.";
        return;
    }
    m_phase = Phase::Searching;
}

void Planner::stop() {
    dropAllSnaps();
    if (m_sim) {
        for (auto const& s : m_vSnaps) m_sim->drop(s.handle);
        m_sim->setRecording(false);
    }
    m_vSnaps.clear();
    if (m_phase == Phase::Searching || m_phase == Phase::Verifying) {
        m_phase = Phase::Idle;
        m_msg = "Stopped.";
    }
}

// ---------------------------------------------------------------------------
//  Checkpoints ("snaps")
// ---------------------------------------------------------------------------

void Planner::addSnap(uint32_t tick) {
    if (m_exact && tick > m_exactBase) return;  // replay from a trusted point instead
    int h = m_sim->snapshot();
    if (h < 0) return;
    // keep sorted by tick, one per tick
    auto it = std::lower_bound(m_snaps.begin(), m_snaps.end(), tick, [](Snap const& s, uint32_t t) { return s.tick < t; });
    if (it != m_snaps.end() && it->tick == tick) {
        m_sim->drop(it->handle);
        it->handle = h;
    } else {
        m_snaps.insert(it, Snap{tick, h});
    }
    trimSnaps();
}

void Planner::pruneSnaps(uint32_t afterTick) {
    while (!m_snaps.empty() && m_snaps.back().tick > afterTick) {
        m_sim->drop(m_snaps.back().handle);
        m_snaps.pop_back();
    }
}

void Planner::trimSnaps() {
    if (static_cast<int>(m_snaps.size()) <= m_set.maxSnaps) return;
    // Thin out the older two thirds (keep the first one and every second one).
    size_t old = m_snaps.size() * 2 / 3;
    std::vector<Snap> keep;
    keep.reserve(m_snaps.size());
    for (size_t i = 0; i < m_snaps.size(); i++) {
        if (i == 0 || i >= old || (i % 2) == 0) keep.push_back(m_snaps[i]);
        else m_sim->drop(m_snaps[i].handle);
    }
    m_snaps.swap(keep);
}

void Planner::dropAllSnaps() {
    if (m_sim)
        for (auto const& s : m_snaps) m_sim->drop(s.handle);
    m_snaps.clear();
}

uint8_t Planner::heldAt(uint32_t tick) const {
    uint8_t held = 0;
    for (auto const& e : m_tl) {
        if (e.tick >= tick) break;
        if (e.down) held = static_cast<uint8_t>(held | (1u << e.player));
        else held = static_cast<uint8_t>(held & ~(1u << e.player));
    }
    return held;
}

void Planner::applyHeld(uint8_t held) {
    for (int p = 0; p < m_players; p++) m_sim->setButton(p, bit(held, p));
}

// Puts the game at the start of `tick` on the committed path.
bool Planner::gotoTick(uint32_t tick) {
    if (m_curValid && m_cur == tick) return true;
    // the closest checkpoint at or before `tick`
    auto it = std::upper_bound(m_snaps.begin(), m_snaps.end(), tick, [](uint32_t t, Snap const& s) { return t < s.tick; });
    bool fromCurrent = m_curValid && m_cur < tick && (it == m_snaps.begin() || std::prev(it)->tick <= m_cur);
    if (!fromCurrent) {
        if (it == m_snaps.begin()) return false;
        --it;
        if (!m_sim->restore(it->handle)) return false;
        m_cur = it->tick;
        m_curValid = true;
        applyHeld(0);  // checkpoints are only taken with every button up
    }
    RunResult r = runTo(m_cur, tick, {}, false);
    return r.kind == Run::Survived;
}

StepResult Planner::step() {
    m_budget--;
    m_stats.steps++;
    StepResult r = m_sim->step();
    if ((m_stats.steps & 7) == 0 || r != StepResult::Alive) {
        float p = m_sim->percent();
        if (p > m_stats.bestPercent && r != StepResult::Dead) m_stats.bestPercent = p;
    }
    return r;
}

// Runs from the start of `fromTick` (the game must be there) to the start of
// `untilTick`, using the committed clicks plus a few extra toggles (sorted).
Planner::RunResult Planner::runTo(uint32_t fromTick, uint32_t untilTick, std::vector<Toggle> const& extras, bool makeSnaps) {
    uint8_t held = heldAt(fromTick);
    applyHeld(held);
    auto ev = std::lower_bound(m_tl.begin(), m_tl.end(), fromTick, [](Toggle const& e, uint32_t t) { return e.tick < t; });
    size_t xi = 0;
    uint32_t lastSnap = m_snaps.empty() ? 0 : m_snaps.back().tick;
    for (uint32_t k = fromTick; k < untilTick; k++) {
        bool onPath = extras.empty() || k <= extras.front().tick;
        if (makeSnaps && onPath && held == 0 && k > lastSnap && k - lastSnap >= static_cast<uint32_t>(m_set.snapEvery)) {
            m_cur = k;
            m_curValid = true;
            addSnap(k);
            lastSnap = k;
        }
        while (ev != m_tl.end() && ev->tick == k) {
            if (ev->down) held = static_cast<uint8_t>(held | (1u << ev->player));
            else held = static_cast<uint8_t>(held & ~(1u << ev->player));
            m_sim->setButton(ev->player, ev->down);
            ++ev;
        }
        while (xi < extras.size() && extras[xi].tick == k) {
            int p = extras[xi].player;
            bool d = !bit(held, p);
            held = static_cast<uint8_t>(held ^ (1u << p));
            m_sim->setButton(p, d);
            xi++;
        }
        StepResult r = step();
        if (r == StepResult::Dead) {
            m_lastWho = m_players > 1 ? (m_sim->whoDied() == 1 ? 1 : 0) : 0;
            m_curValid = false;
            return {Run::Dead, k};
        }
        if (r == StepResult::Won) {
            m_curValid = false;
            return {Run::Won, k};
        }
    }
    m_cur = untilTick;
    m_curValid = extras.empty() || untilTick <= extras.front().tick;
    return {Run::Survived, untilTick};
}

// ---------------------------------------------------------------------------
//  Search
// ---------------------------------------------------------------------------

// Tries extra toggles (sorted) from the committed path; survives = gets past `mustPass` + margin.
Planner::RunResult Planner::test(std::vector<Toggle> const& toggles, uint32_t mustPass, int margin) {
    if (!gotoTick(toggles.front().tick)) return {Run::Broken, toggles.front().tick};
    return runTo(toggles.front().tick, mustPass + static_cast<uint32_t>(margin) + 1, toggles, false);
}

bool Planner::tryToggle(uint32_t t, int player, uint32_t death, int margin) {
    RunResult r = test({Toggle{t, false, static_cast<uint8_t>(player)}}, death, margin);
    return r.kind == Run::Survived || r.kind == Run::Won;
}

// Looks for a working click/release of `player` before `death`. Pushes a choice if found.
bool Planner::searchWindow(int player, uint32_t death, int64_t lo, int margin) {
    // Latest timing that works: check every 2nd tick first (half the tries),
    // then fill in the ticks that were skipped.
    int64_t latest = -1;
    for (int64_t t = death; t >= lo; t -= 2) {
        if (tryToggle(static_cast<uint32_t>(t), player, death, margin)) {
            latest = t;
            break;
        }
    }
    if (latest >= 0) {
        if (latest + 1 <= i64(death) && tryToggle(static_cast<uint32_t>(latest + 1), player, death, margin)) latest++;
    } else {
        for (int64_t t = i64(death) - 1; t >= lo; t -= 2) {
            if (tryToggle(static_cast<uint32_t>(t), player, death, margin)) {
                latest = t;
                break;
            }
        }
    }
    if (latest < 0) return false;
    // Find the earliest timing that still works, without testing every tick:
    // jump back 1, 2, 4, 8... ticks while it works, then narrow down.
    int64_t good = latest, bad = lo - 1;
    for (int64_t stepBack = 1; good - stepBack >= lo; stepBack *= 2) {
        int64_t t = good - stepBack;
        if (tryToggle(static_cast<uint32_t>(t), player, death, margin)) {
            good = t;
        } else {
            bad = t;
            break;
        }
        if (latest - good > 160) break;
    }
    while (bad + 1 < good) {
        int64_t mid = (bad + good) / 2;
        if (tryToggle(static_cast<uint32_t>(mid), player, death, margin)) good = mid;
        else bad = mid;
    }
    std::vector<uint32_t> window;
    for (int64_t t = good; t <= latest; t++) window.push_back(static_cast<uint32_t>(t));
    pushChoice(window, player);
    return true;
}

// No single click works: try two in a row (like "let go, then click again"),
// and on 2-player levels "player 1 clicks, then player 2 clicks".
// Returns true if it found some and pushed a choice for the first one.
bool Planner::rescuePairs(int player, uint32_t death, int64_t lo) {
    std::vector<uint32_t> firsts;
    int tried = 0;
    uint8_t pl = static_cast<uint8_t>(player);
    for (int64_t t = death; t >= lo && tried < 36 && static_cast<int>(firsts.size()) < m_set.maxOptions; t -= 4, tried++) {
        uint32_t ut = static_cast<uint32_t>(t);
        RunResult r1 = test({Toggle{ut, false, pl}}, death, m_set.margin);
        if (r1.kind == Run::Survived || r1.kind == Run::Won) {
            firsts.push_back(ut);
            continue;
        }
        if (r1.kind != Run::Dead || r1.tick <= ut) continue;
        uint32_t d1 = r1.tick;
        uint32_t pass = std::max(death, d1);
        int who1 = m_lastWho;
        int order[2] = {who1, 1 - who1};
        int count = m_players > 1 ? 2 : 1;
        if (count == 1) order[0] = player;
        bool found = false;
        for (int qi = 0; qi < count && !found; qi++) {
            int q = order[qi];
            int64_t stop = q == player ? t : t - 1;  // the same player can't toggle twice in one tick
            int tried2 = 0;
            for (int64_t t2 = d1; t2 > stop && tried2 < 48; t2--, tried2++) {
                RunResult r2 = test({Toggle{ut, false, pl}, Toggle{static_cast<uint32_t>(t2), false, static_cast<uint8_t>(q)}}, pass, m_set.margin);
                if (r2.kind == Run::Survived || r2.kind == Run::Won) {
                    found = true;
                    break;
                }
            }
        }
        if (found) firsts.push_back(ut);
    }
    if (firsts.empty()) return false;
    std::sort(firsts.begin(), firsts.end());
    pushChoice(firsts, player);
    return true;
}

// Spam parts (wave, fast clicks): no click survives long on its own, because the
// next obstacle needs another click right away. So find the clicks that get the
// furthest past this death and take those; the next step handles the next obstacle.
bool Planner::searchFarthest(int player, uint32_t death, int64_t lo) {
    int64_t lo2 = std::max<int64_t>(lo, i64(death) - m_set.tightWindow);
    struct Cand {
        uint32_t t;
        uint32_t reach;
    };
    std::vector<Cand> cands;
    uint32_t farTick = death + static_cast<uint32_t>(m_set.margin) + 1;
    for (int64_t t = death; t >= lo2; t--) {
        RunResult r = test({Toggle{static_cast<uint32_t>(t), false, static_cast<uint8_t>(player)}}, death, m_set.margin);
        if (r.kind == Run::Broken) continue;
        uint32_t reach = (r.kind == Run::Survived || r.kind == Run::Won) ? farTick : r.tick;
        if (reach >= death + 2) cands.push_back({static_cast<uint32_t>(t), reach});
    }
    if (cands.empty()) return false;
    uint32_t E = cands.back().t, L = cands.front().t;
    uint32_t pref = m_set.timing == Timing::Early ? E : (m_set.timing == Timing::Late ? L : static_cast<uint32_t>((i64(E) + i64(L)) / 2));
    // furthest first; among equally far ones, closest to your timing setting
    std::stable_sort(cands.begin(), cands.end(), [pref](Cand const& a, Cand const& b) {
        if (a.reach != b.reach) return a.reach > b.reach;
        return std::llabs(i64(a.t) - i64(pref)) < std::llabs(i64(b.t) - i64(pref));
    });
    if (m_wild > 0) {
        // just after a detour: any timing that gets past this spot, in random order
        m_wild--;
        for (size_t q = cands.size() - 1; q > 0; q--) std::swap(cands[q], cands[rnd() % (q + 1)]);
    } else if (exploring()) {
        // after a wrong turn: mix up timings that get equally far, so the next try can take another path
        for (size_t i = 0; i < cands.size();) {
            size_t j = i;
            while (j < cands.size() && cands[j].reach == cands[i].reach) j++;
            for (size_t q = j - 1; q > i; q--) std::swap(cands[q], cands[i + rnd() % (q - i + 1)]);
            i = j;
        }
    }
    // keep lots of backups here: in spam parts the right click often doesn't get the
    // furthest on its own (it needs the next click sooner)
    std::vector<uint32_t> opts;
    int most = std::max(m_set.maxOptions * 3, 24);
    for (auto const& c : cands) {
        if (static_cast<int>(opts.size()) >= most) break;
        opts.push_back(c.t);
    }
    pushOrdered(opts, player);
    return true;
}

void Planner::pushChoice(std::vector<uint32_t> const& window, int player) {
    // window is sorted from earliest to latest
    uint32_t E = window.front(), L = window.back();
    uint32_t pref = m_set.timing == Timing::Early ? E : (m_set.timing == Timing::Late ? L : static_cast<uint32_t>((i64(E) + i64(L)) / 2));
    std::vector<uint32_t> pick;
    size_t n = window.size(), k = static_cast<size_t>(m_set.maxOptions);
    if (n <= k) {
        pick = window;
    } else {
        pick.push_back(pref);
        for (size_t j = 0; j < k - 1; j++) pick.push_back(window[(j * (n - 1)) / (k - 2 > 0 ? k - 2 : 1)]);
        std::sort(pick.begin(), pick.end());
        pick.erase(std::unique(pick.begin(), pick.end()), pick.end());
    }
    std::stable_sort(pick.begin(), pick.end(), [pref](uint32_t a, uint32_t b) {
        return std::llabs(i64(a) - i64(pref)) < std::llabs(i64(b) - i64(pref));
    });
    if (m_wild > 0) m_wild--;
    if (exploring() && pick.size() > 1)  // after a wrong turn: try the timings in a new order
        for (size_t q = pick.size() - 1; q > 0; q--) std::swap(pick[q], pick[rnd() % (q + 1)]);
    pushOrdered(pick, player);
}

// Makes a decision with these timings (first one now, the rest as backups).
void Planner::pushOrdered(std::vector<uint32_t> const& options, int player) {
    Choice c;
    c.baseTick = m_front.tick;
    c.baseHeld = m_front.held;
    c.player = static_cast<uint8_t>(player);
    c.baseTl = m_tl.size();
    c.options = options;
    c.idx = 0;
    m_choices.push_back(c);

    uint32_t t = m_choices.back().options[0];
    bool down = !bit(c.baseHeld, player);
    pruneSnaps(t);
    m_tl.push_back({t, down, c.player});
    m_front = {t, static_cast<uint8_t>(c.baseHeld ^ (1u << player)), true};
    m_curValid = false;
    m_stats.decisions++;
}

// Like backtrack(), but if it keeps hitting dead ends without getting any further,
// the mistake was probably made earlier (like taking the wrong path at a fork).
// Then it jumps back 2, 4, 8... decisions and tries something else there.
uint32_t Planner::rnd() {
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    return m_rng;
}

bool Planner::backtrackSmart() {
    m_failsSinceProgress++;
    long long patience = (m_jumpLevel == 0 ? 4LL : 2LL) * m_set.maxOptions;
    if (m_failsSinceProgress <= patience || m_choices.empty()) {
        if (backtrack()) return true;
        if (m_jumpLevel == 0) return false;
        // tried everything from here while looking for another path: start over (with
        // the timings mixed up, so it goes a different way)
        m_tl.clear();
        m_front = Frontier{};
        pruneSnaps(0);
        if (m_snaps.empty()) {
            m_sim->restart();
            m_cur = 0;
            m_curValid = true;
            addSnap(0);
        }
        m_curValid = false;
        return true;
    }
    m_failsSinceProgress = 0;
    int level = m_jumpLevel++;
    m_stats.backtracks++;
    m_curValid = false;
    m_msg = "Went the wrong way somewhere. Going back to try another path...";
    if (level % 4 == 3) {
        // Re-decide a few decisions back (2, 4, 8 ... 64), with the timings mixed up.
        size_t jump = static_cast<size_t>(2) << ((level / 4) % 6);
        size_t keep = m_choices.size() > jump ? m_choices.size() - jump : 0;
        Choice c = m_choices[keep];
        m_choices.resize(keep);
        m_tl.resize(c.baseTl);
        bool afterToggle = c.baseTl > 0 && m_tl[c.baseTl - 1].tick == c.baseTick;
        m_front = {c.baseTick, c.baseHeld, afterToggle};
        pruneSnaps(m_front.tick);
    } else {
        // Take a detour: click a little earlier than anything tried so far before the
        // stuck spot (like taking the other way at a fork), then carry on from there.
        // Each detour goes a bit further back.
        uint32_t stuck = m_farthest;
        uint32_t back = m_detourDist;
        m_detourDist += 3;
        if (m_detourDist > 1200) m_detourDist = 4;
        uint32_t td = stuck > back ? stuck - back : 0;
        size_t keep = 0;
        while (keep < m_choices.size() && m_tl[m_choices[keep].baseTl].tick < td) keep++;
        size_t cut = keep < m_choices.size() ? m_choices[keep].baseTl : m_tl.size();
        while (cut > 0 && m_tl[cut - 1].tick >= td) cut--;
        m_choices.resize(keep);
        m_tl.resize(cut);
        m_front = {td, heldAt(td), false};
        pruneSnaps(td);
        if (m_snaps.empty()) {
            m_sim->restart();
            m_cur = 0;
            m_curValid = true;
            addSnap(0);
        }
        int player = m_players > 1 ? static_cast<int>(rnd() % 2u) : 0;
        pushOrdered({td, td + 1, td + 2}, player);
        m_wild = 1 + static_cast<int>(rnd() % 4u);  // and stay off the usual path for a few clicks
        return true;
    }
    if (m_snaps.empty()) {
        m_sim->restart();
        m_cur = 0;
        m_curValid = true;
        addSnap(0);
    }
    return true;
}

bool Planner::backtrack() {
    while (!m_choices.empty()) {
        Choice& c = m_choices.back();
        c.idx++;
        if (c.idx < c.options.size()) {
            uint32_t t = c.options[c.idx];
            bool down = !bit(c.baseHeld, c.player);
            m_tl.resize(c.baseTl);
            pruneSnaps(t);
            m_tl.push_back({t, down, c.player});
            m_front = {t, static_cast<uint8_t>(c.baseHeld ^ (1u << c.player)), true};
            m_curValid = false;
            m_stats.backtracks++;
            return true;
        }
        m_choices.pop_back();
    }
    return false;
}

// Stuck for a long time: look further ahead and keep more backups, then go back
// a few clicks and try again from there.
bool Planner::thinkHarder() {
    if (m_stats.harder >= m_set.harder) return false;
    m_stats.harder++;
    m_set.margin = std::min(m_set.margin + 16, 72);
    m_set.maxWindow = std::min(m_set.maxWindow * 3 / 2, 600);
    m_set.tightWindow = std::min(m_set.tightWindow + 32, 192);
    m_set.maxOptions += 4;
    // forget the last few decisions so they get remade with the new settings
    size_t keep = m_choices.size() > 6 ? m_choices.size() - 6 : 0;
    if (keep < m_choices.size()) {
        Choice const& c = m_choices[keep];
        m_tl.resize(c.baseTl);
        bool afterToggle = c.baseTl > 0 && m_tl[c.baseTl - 1].tick == c.baseTick;
        m_front = {c.baseTick, c.baseHeld, afterToggle};
        m_choices.resize(keep);
        pruneSnaps(m_front.tick);
        if (m_snaps.empty()) {
            m_sim->restart();
            m_cur = 0;
            m_curValid = true;
            addSnap(0);
        }
    }
    m_curValid = false;
    m_farthestAt = m_stats.steps + 1;
    m_msg = "This part is tricky. Thinking harder...";
    return true;
}

void Planner::expand() {
    Frontier f = m_front;
    m_stats.frontier = f.tick;
    if (f.tick > m_farthest || m_farthestAt == 0) {
        m_farthest = std::max(m_farthest, f.tick);
        m_farthestAt = m_stats.steps + 1;
        m_failsSinceProgress = 0;
        m_jumpLevel = 0;
        m_detourDist = 4;
        m_wild = 0;
        if (m_stats.harder == 0) m_msg = "Thinking...";
    } else if (m_stats.steps - m_farthestAt > m_set.stuckSteps) {
        if (thinkHarder()) return;
        m_phase = Phase::Failed;
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Stuck at %.1f%% for too long. Try a different click timing or a bigger look-ahead.",
                      static_cast<double>(m_stats.bestPercent));
        m_msg = buf;
        return;
    }
    m_stats.depth = m_choices.size();
    if (!gotoTick(f.tick)) {
        // The saved run doesn't hold up any more (can happen if a checkpoint
        // wasn't perfect). Treat it like a dead end.
        if (!backtrack()) {
            if (m_snaps.size() > 1) {  // try once more from the very start
                pruneSnaps(0);
                m_tl.clear();
                m_front = Frontier{};
                m_curValid = false;
                return;
            }
            m_phase = Phase::Failed;
            m_msg = "Got stuck right at the start.";
        }
        return;
    }
    RunResult r = runTo(f.tick, f.tick + static_cast<uint32_t>(m_set.horizon), {}, true);
    if (r.kind == Run::Won) {
        m_winTick = r.tick;
        if (m_set.verify) beginVerify();
        else {
            m_phase = Phase::Done;
            m_msg = "Beat the level!";
        }
        return;
    }
    if (r.kind == Run::Survived) {
        // Nothing to do for a while: just move on.
        m_front = {f.tick + static_cast<uint32_t>(m_set.horizon / 2), f.held, false};
        return;
    }
    if (r.kind == Run::Broken) return;

    // Just pressed? If a short tap gets just as far, let go right away. That's
    // how a person clicks, and it lets the planner save checkpoints again
    // (holding forever works for the cube but leaves nothing to go back to).
    if (f.fromToggle && !m_tl.empty() && m_tl.back().tick == f.tick && m_tl.back().down) {
        int p = m_tl.back().player;
        uint32_t rel = f.tick + 3;
        uint32_t limit = r.kind == Run::Dead ? r.tick + 1 : f.tick + static_cast<uint32_t>(m_set.horizon);
        if (rel < limit && gotoTick(rel)) {
            RunResult r2 = runTo(rel, limit, {Toggle{rel, false, static_cast<uint8_t>(p)}}, false);
            bool asFar = r2.kind == Run::Survived || r2.kind == Run::Won || (r.kind == Run::Dead && r2.kind == Run::Dead && r2.tick >= r.tick);
            if (asFar) {
                m_tl.push_back({rel, false, static_cast<uint8_t>(p)});
                m_front = {rel, static_cast<uint8_t>(f.held & ~(1u << p)), true};
                m_curValid = false;
                return;
            }
        }
    }

    uint32_t death = r.tick;
    int who = m_lastWho;
    int64_t lo = i64(f.tick) + (f.fromToggle ? 1 : 0);
    lo = std::max<int64_t>(lo, i64(death) - m_set.maxWindow);

    // the player who died first, then the other one (2-player levels)
    int order[2] = {who, 1 - who};
    int count = m_players > 1 ? 2 : 1;
    if (count == 1) order[0] = 0;
    // 1) a click that keeps the player safe for a while
    for (int i = 0; i < count; i++)
        if (searchWindow(order[i], death, lo, m_set.margin)) return;
    // 2) spam parts: the click that gets the furthest (the next step does the next one)
    for (int i = 0; i < count; i++)
        if (searchFarthest(order[i], death, lo)) return;
    // 3) two clicks close together
    for (int i = 0; i < count; i++)
        if (rescuePairs(order[i], death, lo)) return;
    if (!backtrackSmart()) {
        if (thinkHarder()) return;
        m_phase = Phase::Failed;
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Couldn't find a way past %.1f%%. This part may be too tight.",
                      static_cast<double>(m_stats.bestPercent));
        m_msg = buf;
    }
}

// ---------------------------------------------------------------------------
//  Double-check from the start
// ---------------------------------------------------------------------------

void Planner::beginVerify() {
    m_phase = Phase::Verifying;
    m_msg = "Double-checking from the start...";
    for (auto const& s : m_vSnaps) m_sim->drop(s.handle);
    m_vSnaps.clear();
    m_sim->restart();
    applyHeld(0);
    m_sim->setRecording(true);
    m_vTick = 0;
    m_vEvent = 0;
    m_curValid = false;
}

void Planner::verifyChunk(long long budget) {
    uint8_t held = heldAt(m_vTick);
    uint32_t lastEvent = m_tl.empty() ? 0 : m_tl.back().tick;
    while (budget-- > 0) {
        if (held == 0 && (m_vTick % static_cast<uint32_t>(m_set.snapEvery * 2)) == 0) {
            int h = m_sim->snapshot();
            if (h >= 0) m_vSnaps.push_back({m_vTick, h});
            if (static_cast<int>(m_vSnaps.size()) > m_set.maxSnaps) {
                // thin out the older half
                std::vector<Snap> keep;
                for (size_t i = 0; i < m_vSnaps.size(); i++) {
                    if (i == 0 || i >= m_vSnaps.size() / 2 || (i % 2) == 0) keep.push_back(m_vSnaps[i]);
                    else m_sim->drop(m_vSnaps[i].handle);
                }
                m_vSnaps.swap(keep);
            }
        }
        while (m_vEvent < m_tl.size() && m_tl[m_vEvent].tick == m_vTick) {
            Toggle const& e = m_tl[m_vEvent];
            if (e.down) held = static_cast<uint8_t>(held | (1u << e.player));
            else held = static_cast<uint8_t>(held & ~(1u << e.player));
            m_sim->setButton(e.player, e.down);
            m_vEvent++;
        }
        StepResult r = step();
        if (r == StepResult::Won) {
            m_sim->setRecording(false);
            for (auto const& s : m_vSnaps) m_sim->drop(s.handle);
            m_vSnaps.clear();
            dropAllSnaps();
            m_phase = Phase::Done;
            m_msg = "Beat the level! Double-checked from the start.";
            return;
        }
        bool tooLong = m_vTick > std::max(lastEvent, m_winTick) + static_cast<uint32_t>(m_set.horizon);
        if (r == StepResult::Dead || tooLong) {
            // The real run died here: repair from a little before this spot.
            m_sim->setRecording(false);
            m_stats.repairs++;
            if (m_stats.repairs > m_set.maxRepairs) {
                for (auto const& s : m_vSnaps) m_sim->drop(s.handle);
                m_vSnaps.clear();
                dropAllSnaps();
                m_phase = Phase::Failed;
                m_msg = "The double-check kept failing. This level may not play the same way twice.";
                return;
            }
            uint32_t back = static_cast<uint32_t>(60 + 60 * m_stats.repairs);
            uint32_t target = m_vTick > back ? m_vTick - back : 0;
            // switch to the clean checkpoints from this run
            dropAllSnaps();
            m_snaps.clear();
            for (auto const& s : m_vSnaps) {
                if (s.tick <= target) m_snaps.push_back(s);
                else m_sim->drop(s.handle);
            }
            m_vSnaps.clear();
            if (m_snaps.empty()) {
                m_sim->restart();
                m_cur = 0;
                m_curValid = true;
                addSnap(0);
            }
            uint32_t base = m_snaps.back().tick;
            while (!m_tl.empty() && m_tl.back().tick >= base) m_tl.pop_back();
            if (m_stats.repairs >= 2) {
                // Checkpoints after this point were wrong twice: from now on,
                // test everything by replaying from this trusted point.
                m_exact = true;
                m_exactBase = base;
            }
            m_choices.clear();
            m_front = {base, heldAt(base), false};
            m_curValid = false;
            m_phase = Phase::Searching;
            m_msg = "Fixing a spot the double-check found...";
            return;
        }
        m_vTick++;
    }
}

// ---------------------------------------------------------------------------

void Planner::run(long long maxSteps) {
    m_budget = maxSteps;
    long long idle = 0;  // big steps in a row that didn't move the game at all
    while (m_budget > 0) {
        m_sim->breathe();
        long long before = m_stats.steps;
        if (m_stats.steps > m_set.maxSteps) {
            stop();
            m_phase = Phase::Failed;
            m_msg = "Thought for too long and gave up. Try a different click timing.";
            return;
        }
        if (m_phase == Phase::Searching) {
            expand();
        } else if (m_phase == Phase::Verifying) {
            verifyChunk(m_budget);
            m_budget = 0;
        } else {
            return;
        }
        if (m_stats.steps != before) {
            idle = 0;
        } else if (++idle > 50000 && (m_phase == Phase::Searching || m_phase == Phase::Verifying)) {
            // going round in circles without ever moving: stop instead of hanging
            m_phase = Phase::Failed;
            m_msg = "Pathfinder got stuck going round in circles here, so it stopped.";
            return;
        }
    }
}

void Planner::showFrontier() {
    if (m_phase != Phase::Searching) return;
    gotoTick(m_front.tick);
}

}  // namespace predict
