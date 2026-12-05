#include "Practice.hpp"
#include "Bot.hpp"
#include "Config.hpp"
#include "Hacks.hpp"
#include "Overlay.hpp"
#include "Paths.hpp"
#include "Photo.hpp"
#include "Predict.hpp"
#include "Util.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>

using namespace geode::prelude;

namespace practice {

namespace {

Level g_lv;                  // the level you're in (or played last)
bool g_have = false;
PlayLayer* g_pl = nullptr;   // the level that's open right now (nullptr = none)
bool g_fromStart = false;    // this attempt started at 0% in normal mode
bool g_cheated = false;      // a hack (or the bot) was on during this attempt
bool g_dirty = false;
double g_lastSave = 0.0;
double g_session = 0.0;

// death map on the progress bar
CCDrawNode* g_bar = nullptr;
bool g_barDirty = true;
bool g_barShown = false;

// daily streak
struct Streak {
    bool loaded = false;
    std::string last;    // last day that counted
    int count = 0;
    int best = 0;
    std::string today;   // the day todaySec belongs to
    double todaySec = 0.0;
    bool dirty = false;
};
Streak g_st;

std::vector<Level> g_all;
double g_allTime = -100.0;

std::filesystem::path folder() { return paths::save() / "practice"; }

std::string dayString(std::time_t t) {
    std::tm tmv = util::localTime(t);
    char b[16];
    std::strftime(b, sizeof(b), "%Y-%m-%d", &tmv);
    return b;
}
std::string today() { return dayString(std::time(nullptr)); }
std::string yesterday() {
    std::tm tmv = util::localTime(std::time(nullptr));
    tmv.tm_mday -= 1;
    tmv.tm_hour = 12;  // midday, so clock changes can't push it to another day
    tmv.tm_isdst = -1;
    return dayString(std::mktime(&tmv));
}

std::string levelKey(GJGameLevel* lv) {
    int id = lv->m_levelID.value();
    if (id > 0) return "id" + std::to_string(id);
    return "local-" + util::safeFileName(lv->m_levelName.c_str());
}

std::string oneLine(std::string s) {
    for (auto& ch : s)
        if (ch == '\n' || ch == '\r') ch = ' ';
    return s;
}

// --- files -----------------------------------------------------------------
bool readLevel(std::filesystem::path const& p, Level& out) {
    std::ifstream in(p);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "name") out.name = v;
        else if (k == "platformer") out.platformer = (v == "1");
        else if (k == "attempts") out.attempts = std::atoi(v.c_str());
        else if (k == "seconds") out.seconds = std::strtod(v.c_str(), nullptr);
        else if (k == "best") out.best = std::strtof(v.c_str(), nullptr);
        else if (k == "completed") out.completed = (v == "1");
        else if (k == "day") out.lastDay = v;
        else if (k == "deaths") {
            std::stringstream ss(v);
            std::string part;
            int i = 0;
            while (i < 100 && std::getline(ss, part, ',')) out.deaths[i++] = util::maxv(0, std::atoi(part.c_str()));
        } else if (k == "recent") {
            std::stringstream ss(v);
            std::string part;
            out.recent.clear();
            while (std::getline(ss, part, ','))
                if (!part.empty()) out.recent.push_back(util::clamp(std::strtof(part.c_str(), nullptr), 0.f, 100.f));
            while (static_cast<int>(out.recent.size()) > kRecent) out.recent.erase(out.recent.begin());
        }
    }
    return true;
}

void writeLevel(Level const& l) {
    if (l.key.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(folder(), ec);
    std::string o;
    char b[64];
    o += "name=" + oneLine(l.name) + "\n";
    o += std::string("platformer=") + (l.platformer ? "1" : "0") + "\n";
    o += "attempts=" + std::to_string(l.attempts) + "\n";
    std::snprintf(b, sizeof(b), "seconds=%.1f\n", l.seconds);
    o += b;
    std::snprintf(b, sizeof(b), "best=%.2f\n", l.best);
    o += b;
    o += std::string("completed=") + (l.completed ? "1" : "0") + "\n";
    o += "day=" + l.lastDay + "\n";
    o += "deaths=";
    for (int i = 0; i < 100; i++) {
        if (i) o += ',';
        o += std::to_string(l.deaths[i]);
    }
    o += "\nrecent=";
    for (size_t i = 0; i < l.recent.size(); i++) {
        std::snprintf(b, sizeof(b), "%s%.1f", i ? "," : "", l.recent[i]);
        o += b;
    }
    o += "\n";
    auto path = folder() / util::u8path(l.key + ".txt");
    auto tmp = folder() / util::u8path(l.key + ".tmp");
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return;
        out << o;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {  // (rename over an existing file can fail on some systems)
        std::filesystem::remove(path, ec);
        std::filesystem::rename(tmp, path, ec);
    }
}

void loadStreak() {
    if (g_st.loaded) return;
    g_st.loaded = true;
    std::ifstream in(folder() / "streak.txt");
    std::string line;
    while (in && std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "last") g_st.last = v;
        else if (k == "streak") g_st.count = std::atoi(v.c_str());
        else if (k == "best") g_st.best = std::atoi(v.c_str());
        else if (k == "today") g_st.today = v;
        else if (k == "todaySeconds") g_st.todaySec = std::strtod(v.c_str(), nullptr);
    }
}

void saveStreak() {
    std::error_code ec;
    std::filesystem::create_directories(folder(), ec);
    std::ofstream out(folder() / "streak.txt", std::ios::trunc);
    if (!out) return;
    char b[64];
    std::snprintf(b, sizeof(b), "%.1f", g_st.todaySec);
    out << "last=" << g_st.last << "\nstreak=" << g_st.count << "\nbest=" << g_st.best << "\ntoday=" << g_st.today
        << "\ntodaySeconds=" << b << "\n";
    g_st.dirty = false;
}

void saveNow() {
    if (g_have && g_dirty) writeLevel(g_lv);
    g_dirty = false;
    if (g_st.dirty) saveStreak();
    g_lastSave = util::now();
    g_allTime = -100.0;  // the "all levels" list should re-read
}

void addPlayTime(double dt) {
    loadStreak();
    std::string t = today();
    if (g_st.today != t) {
        g_st.today = t;
        g_st.todaySec = 0.0;
    }
    g_st.todaySec += dt;
    g_st.dirty = true;
    if (g_st.todaySec >= kStreakSeconds && g_st.last != t) {
        g_st.count = (g_st.last == yesterday()) ? g_st.count + 1 : 1;
        g_st.last = t;
        g_st.best = util::maxv(g_st.best, g_st.count);
        saveStreak();
        char b[96];
        if (g_st.count == 1) std::snprintf(b, sizeof(b), "Practice streak started! Come back tomorrow for day 2.");
        else std::snprintf(b, sizeof(b), "Practice streak: %d days in a row!", g_st.count);
        overlay::toast(b, overlay::Good);
    }
}

// --- the death map on the progress bar --------------------------------------
void drawBar(PlayLayer* pl) {
    g_barDirty = false;
    auto bar = pl->m_progressBar;
    bool want = cfg().deathMap && g_have && !g_lv.platformer && !pl->m_isPlatformer && bar;
    if (!want) {
        if (g_bar) {
            g_bar->clear();
            g_bar->setVisible(false);
        }
        g_barShown = false;
        return;
    }
    if (!g_bar) {
        g_bar = CCDrawNode::create();
        if (!g_bar) return;
        bar->addChild(g_bar, 10);
    }
    g_bar->clear();
    g_bar->setVisible(true);
    g_barShown = true;
    int mx = 0;
    for (int d : g_lv.deaths) mx = util::maxv(mx, d);
    if (mx <= 0) return;
    CCSize sz = bar->getContentSize();
    float x0 = 2.f, x1 = sz.width - 2.f, y0 = 2.f, y1 = sz.height - 2.f;
    if (x1 <= x0 || y1 <= y0) return;
    for (int i = 0; i < 100; i++) {
        int d = g_lv.deaths[i];
        if (d <= 0) continue;
        float t = static_cast<float>(d) / static_cast<float>(mx);
        // few deaths = see-through yellow, lots = solid red
        ccColor4F col{1.f, 0.85f - 0.7f * t, 0.15f * (1.f - t), 0.3f + 0.65f * t};
        float xa = x0 + (x1 - x0) * static_cast<float>(i) / 100.f;
        float xb = x0 + (x1 - x0) * static_cast<float>(i + 1) / 100.f;
        CCPoint quad[4] = {ccp(xa, y0), ccp(xb, y0), ccp(xb, y1), ccp(xa, y1)};
        g_bar->drawPolygon(quad, 4, col, 0.f, col);
    }
    // a little bracket over the hardest part
    Part hp = hardestPart(g_lv);
    if (hp.from >= 0) {
        float xa = x0 + (x1 - x0) * static_cast<float>(hp.from) / 100.f;
        float xb = x0 + (x1 - x0) * static_cast<float>(hp.to + 1) / 100.f;
        ccColor4F white{1.f, 1.f, 1.f, 0.9f};
        float top = sz.height + 2.f;
        g_bar->drawSegment(ccp(xa, top), ccp(xb, top), 0.9f, white);
        g_bar->drawSegment(ccp(xa, top), ccp(xa, top - 3.f), 0.9f, white);
        g_bar->drawSegment(ccp(xb, top), ccp(xb, top - 3.f), 0.9f, white);
    }
}

bool countsHere(PlayLayer* pl) { return pl && pl == g_pl && g_have && !predictor::active(); }

}  // namespace

void forgetLevel() {
    if (g_have && g_dirty) saveNow();
    g_pl = nullptr;
    g_bar = nullptr;  // the old one went away with the old level
}

void ensureLevel(PlayLayer* pl) {
    if (!pl || pl == g_pl) return;
    forgetLevel();
    if (!pl->m_level) return;
    Level l;
    l.key = levelKey(pl->m_level);
    readLevel(folder() / util::u8path(l.key + ".txt"), l);
    l.name = pl->m_level->m_levelName.c_str();
    l.platformer = pl->m_isPlatformer;
    l.lastDay = today();
    g_lv = std::move(l);
    g_have = true;
    g_pl = pl;
    g_session = 0.0;
    g_dirty = true;
    g_barDirty = true;
}

void onReset(PlayLayer* pl) {
    ensureLevel(pl);
    if (!countsHere(pl)) return;
    g_lv.attempts++;
    g_fromStart = !pl->m_isPracticeMode;
    g_cheated = hacks::cheating() || bot::state() == bot::State::Play;
    g_dirty = true;
}

void onDeath(PlayLayer* pl) {
    if (!countsHere(pl) || bot::state() == bot::State::Play) return;
    if (!pl->m_isPlatformer) {
        float pct = util::clamp(pl->getCurrentPercent(), 0.f, 100.f);
        int bucket = util::clamp(static_cast<int>(pct), 0, 99);
        g_lv.deaths[bucket]++;
        g_barDirty = true;
        if (g_fromStart && !pl->m_isPracticeMode && !g_cheated) {
            g_lv.recent.push_back(pct);
            while (static_cast<int>(g_lv.recent.size()) > kRecent) g_lv.recent.erase(g_lv.recent.begin());
            g_lv.best = util::maxv(g_lv.best, pct);
        }
    }
    g_dirty = true;
}

void onComplete(PlayLayer* pl) {
    if (!countsHere(pl)) return;
    if (g_fromStart && !pl->m_isPracticeMode && !g_cheated && !hacks::cheating() && bot::state() != bot::State::Play) {
        g_lv.completed = true;
        g_lv.best = 100.f;
        if (!pl->m_isPlatformer) {
            g_lv.recent.push_back(100.f);
            while (static_cast<int>(g_lv.recent.size()) > kRecent) g_lv.recent.erase(g_lv.recent.begin());
        }
    }
    g_dirty = true;
    saveNow();
}

void onQuit(PlayLayer* pl) {
    if (pl == g_pl) {
        saveNow();
        g_pl = nullptr;
        g_bar = nullptr;
    }
}

void tick(float dt) {
    PlayLayer* pl = hacks::playLayer();
    if (pl && pl == g_pl) {
        if (hacks::cheating() || bot::state() == bot::State::Play) g_cheated = true;
        bool counting = !pl->m_isPaused && !photo::active() && !predictor::active();
        if (counting && dt > 0.f && dt < 1.f) {
            g_lv.seconds += dt;
            g_session += dt;
            g_dirty = true;
            addPlayTime(dt);
        }
        if (g_barDirty || g_barShown != cfg().deathMap) drawBar(pl);
    }
    if ((g_dirty || g_st.dirty) && util::now() - g_lastSave > 10.0) saveNow();
}

Level const* current() { return g_have ? &g_lv : nullptr; }
bool inLevel() { return g_have && g_pl != nullptr && hacks::playLayer() == g_pl; }
double sessionSeconds() { return inLevel() ? g_session : 0.0; }

int totalDeaths(Level const& l) {
    int n = 0;
    for (int d : l.deaths) n += d;
    return n;
}

Part hardestPart(Level const& l) {
    Part best;
    if (l.platformer || totalDeaths(l) < 5) return best;
    constexpr int kWide = 5;  // look at 5% at a time
    int run = 0;
    for (int i = 0; i < 100; i++) {
        run += l.deaths[i];
        if (i >= kWide) run -= l.deaths[i - kWide];
        if (i >= kWide - 1 && run > best.deaths) {
            best.deaths = run;
            best.from = i - kWide + 1;
            best.to = i;
        }
    }
    if (best.deaths < 3) return Part{};
    // trim empty ends so the range is tight
    while (best.from < best.to && l.deaths[best.from] == 0) best.from++;
    while (best.to > best.from && l.deaths[best.to] == 0) best.to--;
    return best;
}

std::vector<std::string> tips(Level const& l) {
    std::vector<std::string> out;
    char b[300];
    if (l.attempts == 0) {
        out.emplace_back("Play a few attempts and the coach will start noticing things.");
        return out;
    }
    if (l.completed) out.emplace_back("You beat this level! Try to beat it again with fewer attempts, or race your ghost.");

    if (!l.platformer) {
        Part hp = hardestPart(l);
        if (hp.from >= 0) {
            std::snprintf(b, sizeof(b),
                          "Your hardest part is %d-%d%% (%d deaths there). Turn on practice mode and put a checkpoint "
                          "just before %d%%, then play that part until it feels easy.",
                          hp.from, hp.to + 1, hp.deaths, hp.from);
            out.emplace_back(b);
        }
        int total = totalDeaths(l), early = 0;
        for (int i = 0; i < 5; i++) early += l.deaths[i];
        if (total >= 20 && early * 10 >= total * 3)
            out.emplace_back("Lots of your deaths are right at the start. Warm up for a minute in practice mode first.");

        size_t n = l.recent.size();
        if (n >= 20) {
            float now = 0.f, before = 0.f;
            for (size_t i = n - 10; i < n; i++) now += l.recent[i];
            for (size_t i = n - 20; i < n - 10; i++) before += l.recent[i];
            now /= 10.f;
            before /= 10.f;
            if (now > before + 2.f)
                std::snprintf(b, sizeof(b), "You're getting better: your last 10 runs reached %.0f%% on average, up from %.0f%%.", now, before);
            else if (now < before - 2.f)
                std::snprintf(b, sizeof(b), "Your last 10 runs reached %.0f%% on average, down from %.0f%%. Tired hands? A short break might help.", now, before);
            else
                std::snprintf(b, sizeof(b), "Your runs are steady at about %.0f%%. Practicing the hardest part is the fastest way to push past it.", now);
            out.emplace_back(b);
        } else if (n > 0) {
            std::snprintf(b, sizeof(b), "Play %d more runs from the start and the coach can tell if you're getting better.", static_cast<int>(20 - n));
            out.emplace_back(b);
        }
        if (!l.completed && l.best >= 80.f) {
            std::snprintf(b, sizeof(b), "Your best is %.0f%%. You're really close!", l.best);
            out.emplace_back(b);
        }
    }
    if (inLevel() && &l == &g_lv && g_session >= 40.0 * 60.0)
        out.emplace_back("You've been on this level for over 40 minutes. A 5-minute break can actually make you play better.");
    return out;
}

int streak() {
    loadStreak();
    if (g_st.last == today() || g_st.last == yesterday()) return g_st.count;
    return 0;
}
int bestStreak() {
    loadStreak();
    return g_st.best;
}
bool doneToday() {
    loadStreak();
    return g_st.last == today();
}
double todaySeconds() {
    loadStreak();
    return g_st.today == today() ? g_st.todaySec : 0.0;
}

std::vector<Level> const& allLevels() {
    if (util::now() - g_allTime < 3.0) return g_all;
    g_allTime = util::now();
    g_all.clear();
    std::error_code ec;
    for (auto it = std::filesystem::directory_iterator(folder(), ec); !ec && it != std::filesystem::directory_iterator();
         it.increment(ec)) {
        auto const& p = it->path();
        if (p.extension() != ".txt" || p.filename() == "streak.txt") continue;
        Level l;
        l.key = util::pathStr(p.stem());
        if (g_have && l.key == g_lv.key) {
            g_all.push_back(g_lv);  // the live one (newer than the file)
            continue;
        }
        if (readLevel(p, l)) g_all.push_back(std::move(l));
        if (g_all.size() > 500) break;
    }
    std::sort(g_all.begin(), g_all.end(), [](Level const& a, Level const& b) { return a.seconds > b.seconds; });
    return g_all;
}

void clearDeaths() {
    if (!g_have) return;
    for (int& d : g_lv.deaths) d = 0;
    g_dirty = true;
    g_barDirty = true;
    saveNow();
}

}  // namespace practice
