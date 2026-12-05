#pragma once
#include <string>
#include <vector>

class PlayLayer;

// ---------------------------------------------------------------------------
//  Practice helpers, kept per level (in sketch's "practice" folder):
//   * Death map: where you die the most. Red marks on the progress bar, and a
//     bar chart in the menu.
//   * Practice coach: attempts, time played, your best, your hardest part,
//     whether you're getting better, and a daily streak.
// ---------------------------------------------------------------------------
namespace practice {

void forgetLevel();                 // a level is about to open
void ensureLevel(PlayLayer* pl);    // loads this level's notes (once)
void onReset(PlayLayer* pl);
void onDeath(PlayLayer* pl);
void onComplete(PlayLayer* pl);
void onQuit(PlayLayer* pl);
void tick(float dt);  // time played, saving, the daily streak, the progress bar marks

constexpr int kRecent = 30;  // how many recent runs the coach remembers

struct Level {
    std::string key;            // file name (level ID, or "local-<name>")
    std::string name;
    bool platformer = false;
    int deaths[100] = {};       // deaths at each percent (0..99)
    int attempts = 0;           // with sketch
    double seconds = 0.0;       // time played in this level
    float best = 0.f;           // best run from the start (normal mode, no cheats)
    bool completed = false;     // beaten with sketch (normal mode, no cheats)
    std::vector<float> recent;  // the last runs from the start (%), newest last
    std::string lastDay;        // YYYY-MM-DD
};

struct Part {
    int from = -1, to = -1;  // percent range (to is included)
    int deaths = 0;
};

Level const* current();          // the level you're in, or the last one you played (nullptr = none yet)
bool inLevel();                  // true = current() is the level you're playing right now
Part hardestPart(Level const& l);
int totalDeaths(Level const& l);
std::vector<std::string> tips(Level const& l);
double sessionSeconds();         // how long you've been in this level without leaving

int streak();                    // days in a row (0 = broken / not started)
int bestStreak();
bool doneToday();                // today's 5 minutes are done
double todaySeconds();
constexpr double kStreakSeconds = 300.0;  // 5 minutes a day keeps the streak going

std::vector<Level> const& allLevels();  // every level with notes, most played first
void clearDeaths();                     // wipe the death map of current()

}  // namespace practice
