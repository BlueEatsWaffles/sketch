#pragma once
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
//  sketch accounts: make one or log in (you stay logged in on this PC),
//  connect Discord if you want, and get things for your role in the sketch server:
//    Sketcher  - normal sketch (special themes still need their codes)
//    Moderator - Black Hole theme + Dimension Rift, automatically
//    Creator   - everything + the Versions tab (pick which sketch version to use)
// ---------------------------------------------------------------------------
namespace account {

enum Role { None = 0, Sketcher = 1, Moderator = 2, Creator = 3 };

void tick();               // every frame: starts things up, checks on Discord in the browser
bool ready();              // false until the server address is filled in (Server.hpp)

// you
bool loggedIn();
std::string name();
Role role();               // what you get (remembered on this PC, re-checked with the server at start)
char const* roleText();    // "Creator", "Moderator", "Sketcher" or "No role"
bool checkedOnline();      // true once the server answered this session
bool discordLinked();
std::string discordName();
bool inServer();           // in the sketch Discord (only known if Discord is connected)

// what your role gives you
bool perkBlackHole();      // Moderator, Creator
bool perkRift();           // Moderator, Creator
bool perkEverything();     // Creator

// forms
void signUp(std::string const& name, std::string const& pass);
void logIn(std::string const& name, std::string const& pass);
void logOut();                                   // this account, on this PC
void refresh();                                  // ask the server again (role changes etc.)
void changePassword(std::string const& oldPass, std::string const& newPass);
bool canSkipOldPassword();                       // just logged in with Discord (forgot password)
void resetWithCode(std::string const& name, std::string const& code, std::string const& newPass);

// Discord (optional)
void connectDiscord();
void disconnectDiscord();
void logInWithDiscord();
bool discordWaiting();                           // waiting for you to finish in the browser
void cancelDiscord();

// accounts saved on this PC (switch between them)
int savedCount();
std::string savedName(int i);
bool savedLoggedIn(int i);                       // false = needs the password again
int activeIndex();
void switchTo(int i);
void forget(int i);                              // log out + remove from this PC
void startAdding();                              // "Add another account": shows the login form

// what's going on (for the menu)
bool busy();
int statusLevel();                               // 2 good, 1 info, 0 problem, -1 nothing
std::string const& statusText();
void clearStatus();
void showStatus(int level, std::string text);

// the first-time "make an account or log in" window
bool showWelcome();
void closeWelcome();

// ---- Versions tab (Creators): every .geode in #archives
struct Version {
    std::string version;  // "v1.44" (empty if the post didn't say)
    std::string file, url, note, posted;
    double size = 0;
};
std::string currentVersion();                    // the version running right now, like "v1.45"
void loadVersions();
bool versionsBusy();
bool versionsLoaded();
std::vector<Version> const& versions();
int versionsLevel();
std::string const& versionsText();
void install(int index);                         // download it and swap it in (restart to use it)
int installState();                              // 0 nothing, 1 downloading, 2 ready (restart), 3 failed
std::string const& installText();
std::string const& installedVersion();           // what you switch to after the restart
void restartGame();

}  // namespace account
