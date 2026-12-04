#include "Account.hpp"
#include "AccountCore.hpp"
#include "Config.hpp"
#include "Overlay.hpp"
#include "Paths.hpp"
#include "Server.hpp"
#include "Unlock.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/web.hpp>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <system_error>

using namespace geode::prelude;
namespace web = geode::utils::web;
namespace ac = accountcore;

namespace account {

namespace {

// what a version file must be made for (same as our own mod.json)
constexpr char const* kModId = "blueeatswaffles.sketch";
constexpr char const* kGdVersion = "2.2091";
constexpr char const* kGeodeMajor = "6";

using Clock = std::chrono::steady_clock;

struct Saved {
    std::string name, token;  // token empty = logged out here (needs the password again)
    int role = 0;
    std::string proof;        // so a role typed into the file by hand doesn't count
    bool discord = false;
    std::string discordName;
};

bool g_loaded = false;
bool g_welcomeDone = false;
std::vector<Saved> g_saved;
int g_active = -1;

bool g_started = false;
bool g_online = false;     // the server answered about the active account this session
bool g_inServer = false;
int g_busy = 0;
int g_level = -1;
std::string g_text;
bool g_adding = false;

// Discord in the browser
std::string g_state;
bool g_loginFlow = false;
bool g_waiting = false;
bool g_pollOut = false;
Clock::time_point g_flowStart{}, g_nextPoll{};
Clock::time_point g_skipOldUntil{};

// versions
std::vector<Version> g_versions;
bool g_vBusy = false, g_vLoaded = false;
int g_vLevel = -1;
std::string g_vText;
int g_install = 0;
std::string g_installText, g_installVer;

// ---------------------------------------------------------------- saving (accounts.txt in sketch's save folder)
std::filesystem::path file() { return paths::save() / "accounts.txt"; }

std::string oneLine(std::string s) {
    for (char& c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

void save() {
    std::ostringstream o;
    o << "welcome=" << (g_welcomeDone ? 1 : 0) << "\n";
    o << "active=" << g_active << "\n";
    for (auto const& a : g_saved)
        o << "acc=" << oneLine(a.name) << '\t' << a.token << '\t' << a.role << '\t' << a.proof << '\t' << (a.discord ? 1 : 0) << '\t'
          << oneLine(a.discordName) << "\n";
    std::error_code ec;
    std::filesystem::create_directories(paths::save(), ec);
    auto tmp = file();
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return;
        f << o.str();
    }
    std::filesystem::rename(tmp, file(), ec);
    if (ec) {
        std::filesystem::copy_file(tmp, file(), std::filesystem::copy_options::overwrite_existing, ec);
        std::filesystem::remove(tmp, ec);
    }
}

void load() {
    if (g_loaded) return;
    g_loaded = true;
    std::ifstream f(file(), std::ios::binary);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("welcome=", 0) == 0) g_welcomeDone = line.substr(8) == "1";
        else if (line.rfind("active=", 0) == 0) g_active = std::atoi(line.c_str() + 7);
        else if (line.rfind("acc=", 0) == 0) {
            std::vector<std::string> p;
            std::string cur;
            for (char c : line.substr(4)) {
                if (c == '\t') {
                    p.push_back(cur);
                    cur.clear();
                } else {
                    cur += c;
                }
            }
            p.push_back(cur);
            if (p.size() < 6 || !ac::validName(p[0]) || g_saved.size() >= 8) continue;
            Saved a;
            a.name = p[0];
            a.token = p[1].size() == 64 ? p[1] : "";
            a.role = std::atoi(p[2].c_str());
            a.proof = p[3];
            a.discord = p[4] == "1";
            a.discordName = p[5];
            g_saved.push_back(a);
        }
    }
    if (g_active < -1 || g_active >= static_cast<int>(g_saved.size())) g_active = -1;
    if (g_active >= 0 && g_saved[g_active].token.empty()) g_active = -1;
}

Saved* active() {
    load();
    if (g_active < 0 || g_active >= static_cast<int>(g_saved.size())) return nullptr;
    return &g_saved[g_active];
}

void say(int level, std::string text) {
    g_level = level;
    g_text = std::move(text);
}

// ---------------------------------------------------------------- talking to the server
std::string body(std::initializer_list<std::pair<char const*, std::string>> fields) {
    std::string o = "{";
    for (auto const& [k, v] : fields) {
        if (o.size() > 1) o += ',';
        o += ac::jsonEscape(k);
        o += ':';
        o += ac::jsonEscape(v);
    }
    return o + "}";
}

// done(answer, reached): reached = false if the server couldn't be reached / didn't answer properly
void post(std::string const& path, std::string const& json, std::function<void(ac::Json const&, bool)> done) {
    if (!ready()) {
        done(ac::Json{}, false);
        return;
    }
    auto req = web::WebRequest();
    req.header("Content-Type", "application/json");
    req.bodyString(json);
    req.timeout(asp::Duration::fromMillis(20000));
    geode::async::spawn(req.post(std::string(kServerUrl) + path), [done](web::WebResponse res) {
        ac::Json j;
        bool okJson = ac::parseJson(res.string().unwrapOr(""), j) && j.kind == ac::Json::Object;
        done(j, okJson);
    });
}

char const* kNoServer = "Couldn't reach the sketch server. Check your internet and try again.";
char const* kNotSetUp = "Accounts aren't set up yet. Check back soon!";

std::string reasonText(std::string const& r) {
    if (r == "taken") return "That name is taken. Try another one.";
    if (r == "badname") return "Names are 3-20 letters or numbers (you can also use _ . -).";
    if (r == "wrong") return "Wrong name or password.";
    if (r == "slow") return "Too many tries today. Try again tomorrow.";
    if (r == "loggedout") return "You were logged out. Log in again.";
    if (r == "notsetup") return "Connect Discord isn't set up on the server yet.";
    if (r == "denied") return "Cancelled. Nothing was connected.";
    if (r == "notlinked") return "That Discord isn't connected to a sketch account yet. Log in with your password, then connect it.";
    if (r == "expired") return "That took too long. Try again.";
    if (r == "failed") return "Discord didn't answer properly. Try again.";
    return "Something went wrong. Try again.";
}

// the server told us about you: remember it
void applyUser(Saved& a, ac::Json const& u) {
    if (u.kind != ac::Json::Object) return;
    std::string n = u["name"].text(a.name);
    if (ac::validName(n)) a.name = n;
    a.role = static_cast<int>(ac::roleFromString(u["role"].text()));
    a.proof = ac::roleProof(a.role, a.name, a.token);
    a.discord = u["discord"].isTrue();
    a.discordName = oneLine(u["discordName"].text());
    if (&a == active()) {
        g_online = true;
        g_inServer = u["inServer"].isTrue();
    }
}

// a fresh login: add it to this PC's list (or update it) and make it the active one
void adopt(std::string const& token, ac::Json const& user) {
    std::string n = user["name"].text();
    if (!ac::validName(n) || token.size() != 64) return;
    int idx = -1;
    for (size_t i = 0; i < g_saved.size(); i++)
        if (ac::lower(g_saved[i].name) == ac::lower(n)) idx = static_cast<int>(i);
    if (idx < 0) {
        if (g_saved.size() >= 8) g_saved.erase(g_saved.begin());
        g_saved.push_back(Saved{});
        idx = static_cast<int>(g_saved.size()) - 1;
    }
    g_active = idx;
    g_saved[idx].name = n;
    g_saved[idx].token = token;
    g_online = false;
    applyUser(g_saved[idx], user);
    g_welcomeDone = true;
    g_adding = false;
    save();
}

// the token stopped working (password changed somewhere, or logged out): keep the name, drop the login
void lostLogin(std::string const& token) {
    for (auto& a : g_saved)
        if (a.token == token) {
            a.token.clear();
            a.role = 0;
            a.proof.clear();
        }
    if (active() == nullptr || active()->token.empty()) g_active = -1;
    g_online = false;
    save();
}

void refreshNow(bool fresh) {
    Saved* a = active();
    if (!a || !ready()) return;
    std::string token = a->token;
    post("/account/me", body({{"token", token}, {"device", unlock::deviceId()}, {"fresh", fresh ? "1" : ""}}),
         [token](ac::Json const& j, bool reached) {
             Saved* now = active();
             if (!now || now->token != token) return;  // switched accounts meanwhile
             if (!reached) return;                     // offline: keep what we remembered
             if (j["ok"].isTrue()) {
                 int before = now->role;
                 applyUser(*now, j["user"]);
                 save();
                 if (before != now->role && now->role >= Moderator)
                     overlay::toast(std::string("Your role: ") + roleText() + ". Your stuff is unlocked!", overlay::Good);
             } else if (j["reason"].text() == "loggedout") {
                 lostLogin(token);
                 say(0, "You were logged out on this PC. Log in again.");
             }
         });
}

// the answer to sign up / log in / reset
std::function<void(ac::Json const&, bool)> loginDone(char const* good) {
    g_busy++;
    return [good](ac::Json const& j, bool reached) {
        g_busy--;
        if (!reached) {
            say(0, kNoServer);
            return;
        }
        if (j["ok"].isTrue()) {
            adopt(j["token"].text(), j["user"]);
            say(2, good);
            overlay::toast(std::string("Hi ") + name() + "!", overlay::Good);
        } else {
            say(0, reasonText(j["reason"].text()));
        }
    };
}

void startDiscord(bool loginFlow) {
    if (!ready()) {
        say(1, kNotSetUp);
        return;
    }
    std::string fields;
    if (loginFlow) {
        fields = body({{"purpose", "login"}, {"device", unlock::deviceId()}});
    } else {
        Saved* a = active();
        if (!a) return;
        fields = body({{"purpose", "link"}, {"token", a->token}, {"device", unlock::deviceId()}});
    }
    g_busy++;
    post("/account/discord/start", fields, [loginFlow](ac::Json const& j, bool reached) {
        g_busy--;
        if (!reached) {
            say(0, kNoServer);
            return;
        }
        if (!j["ok"].isTrue()) {
            say(0, reasonText(j["reason"].text()));
            return;
        }
        g_state = j["state"].text();
        g_loginFlow = loginFlow;
        g_waiting = true;
        g_flowStart = Clock::now();
        g_nextPoll = Clock::now() + std::chrono::seconds(3);
        web::openLinkInBrowser(j["url"].text());
        say(1, "Finish in your browser, then come back here. (Waiting...)");
    });
}

void pollDiscord() {
    if (!g_waiting || g_pollOut || Clock::now() < g_nextPoll) return;
    if (Clock::now() - g_flowStart > std::chrono::minutes(10)) {
        g_waiting = false;
        say(0, reasonText("expired"));
        return;
    }
    g_pollOut = true;
    std::string state = g_state;
    post("/account/discord/poll", body({{"state", state}, {"device", unlock::deviceId()}}), [state](ac::Json const& j, bool reached) {
        g_pollOut = false;
        g_nextPoll = Clock::now() + std::chrono::milliseconds(2500);
        if (!g_waiting || state != g_state) return;  // cancelled
        if (!reached) return;                        // try again in a moment
        if (j["ok"].isTrue() && !j["done"].isTrue()) return;
        g_waiting = false;
        if (!j["ok"].isTrue()) {
            say(0, reasonText(j["reason"].text()));
            return;
        }
        if (g_loginFlow) {
            adopt(j["token"].text(), j["user"]);
            g_skipOldUntil = Clock::now() + std::chrono::minutes(29);
            say(2, "Logged in with Discord! Forgot your password? Set a new one below.");
        } else if (Saved* a = active()) {
            applyUser(*a, j["user"]);
            save();
            say(2, std::string("Discord connected! Your role: ") + roleText() + ".");
        }
        overlay::toast(std::string("Discord connected. Role: ") + roleText(), overlay::Good);
    });
}

std::string shortVersion(std::string v) {
    // "v1.45.0" -> "v1.45", "v1.3.3" stays
    if (!v.empty() && v[0] != 'v') v = "v" + v;
    auto dot1 = v.find('.');
    auto dot2 = dot1 == std::string::npos ? std::string::npos : v.find('.', dot1 + 1);
    if (dot2 != std::string::npos && v.substr(dot2) == ".0" && dot2 - dot1 - 1 >= 2) v = v.substr(0, dot2);
    return v;
}

// is this file a sketch version that will load on this game?
bool checkPackage(geode::ByteVector const& bytes, std::string& why) {
    if (bytes.size() < 1024 || bytes[0] != 'P' || bytes[1] != 'K') {
        why = "That file isn't a .geode file.";
        return false;
    }
    auto zr = geode::utils::file::Unzip::create(bytes);
    if (zr.isErr()) {
        why = "That file is broken (can't open it).";
        return false;
    }
    auto zip = std::move(zr).unwrap();
    auto mj = zip.extract("mod.json");
    if (mj.isErr()) {
        why = "That file has no mod.json, so it's not a sketch version.";
        return false;
    }
    auto data = std::move(mj).unwrap();
    ac::Json m;
    if (!ac::parseJson(std::string(data.begin(), data.end()), m)) {
        why = "That version's mod.json is broken.";
        return false;
    }
    if (m["id"].text() != kModId) {
        why = "That's a different mod, not sketch.";
        return false;
    }
    std::string gd = m["gd"].kind == ac::Json::Object ? m["gd"]["win"].text() : m["gd"].text();
    if (!gd.empty() && gd != "*" && gd != kGdVersion) {
        why = "That version is made for GD " + gd + ", but you have GD " + kGdVersion + ". It wouldn't load.";
        return false;
    }
    std::string geodeV = m["geode"].text();
    if (!geodeV.empty() && geodeV.substr(0, geodeV.find('.')) != kGeodeMajor) {
        why = "That version is made for an older Geode (" + geodeV + "). It wouldn't load.";
        return false;
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------- public

bool ready() { return kServerUrl[0] != 0; }

void tick() {
    load();
    if (!g_started) {
        g_started = true;
        refreshNow(false);
    }
    pollDiscord();
}

bool loggedIn() { return active() != nullptr; }
std::string name() { return active() ? active()->name : std::string(); }

Role role() {
    Saved* a = active();
    if (!a || a->role < 0 || a->role > 3) return None;
    if (ac::roleProof(a->role, a->name, a->token) != a->proof) return None;
    return static_cast<Role>(a->role);
}

char const* roleText() {
    switch (role()) {
        case Creator: return "Creator";
        case Moderator: return "Moderator";
        case Sketcher: return "Sketcher";
        default: return "No role";
    }
}

bool checkedOnline() { return g_online; }
bool discordLinked() { return active() && active()->discord; }
std::string discordName() { return active() ? active()->discordName : std::string(); }
bool inServer() { return discordLinked() && (g_online ? g_inServer : role() != None); }

bool perkBlackHole() { return role() >= Moderator; }
bool perkRift() { return role() >= Moderator; }
bool perkEverything() { return role() == Creator; }

void signUp(std::string const& n, std::string const& pass) {
    if (busy()) return;
    if (!ready()) return say(1, kNotSetUp);
    if (!ac::validName(n)) return say(0, reasonText("badname"));
    if (!ac::validPassword(pass)) return say(0, "Passwords need at least 6 characters.");
    say(1, "Making your account...");
    post("/account/signup", body({{"name", n}, {"pass", ac::passwordPre(n, pass)}, {"device", unlock::deviceId()}}),
         loginDone("Account made! You're logged in on this PC."));
}

void logIn(std::string const& n, std::string const& pass) {
    if (busy()) return;
    if (!ready()) return say(1, kNotSetUp);
    if (!ac::validName(n) || pass.empty()) return say(0, reasonText("wrong"));
    say(1, "Logging in...");
    post("/account/login", body({{"name", n}, {"pass", ac::passwordPre(n, pass)}, {"device", unlock::deviceId()}}),
         loginDone("Logged in! You'll stay logged in on this PC."));
}

void logOut() {
    if (g_active >= 0) forget(g_active);
}

void refresh() {
    if (!ready()) return say(1, kNotSetUp);
    refreshNow(true);
}

bool canSkipOldPassword() { return active() && Clock::now() < g_skipOldUntil; }

void changePassword(std::string const& oldPass, std::string const& newPass) {
    Saved* a = active();
    if (!a || busy()) return;
    if (!ac::validPassword(newPass)) return say(0, "New passwords need at least 6 characters.");
    std::string token = a->token, n = a->name;
    std::string fields = canSkipOldPassword()
                             ? body({{"token", token}, {"device", unlock::deviceId()}, {"pass", ac::passwordPre(n, newPass)}})
                             : body({{"token", token}, {"device", unlock::deviceId()}, {"old", ac::passwordPre(n, oldPass)},
                                     {"pass", ac::passwordPre(n, newPass)}});
    g_busy++;
    say(1, "Changing your password...");
    post("/account/password", fields, [](ac::Json const& j, bool reached) {
        g_busy--;
        if (!reached) return say(0, kNoServer);
        if (j["ok"].isTrue()) {
            g_skipOldUntil = Clock::time_point{};
            return say(2, "Password changed! Any other PCs were logged out.");
        }
        std::string r = j["reason"].text();
        say(0, r == "wrong" ? "Your old password is wrong." : reasonText(r));
    });
}

void resetWithCode(std::string const& n, std::string const& code, std::string const& newPass) {
    if (busy()) return;
    if (!ready()) return say(1, kNotSetUp);
    if (!ac::validName(n)) return say(0, "Type your account name.");
    std::string digits;
    for (char c : code)
        if (c >= '0' && c <= '9') digits += c;
    if (digits.size() != 8) return say(0, "Reset codes are 8 numbers long.");
    if (!ac::validPassword(newPass)) return say(0, "New passwords need at least 6 characters.");
    say(1, "Checking your reset code...");
    auto done = loginDone("New password set! You're logged in.");
    post("/account/reset",
         body({{"name", n}, {"code", digits}, {"pass", ac::passwordPre(n, newPass)}, {"device", unlock::deviceId()}}),
         [done](ac::Json const& j, bool reached) {
             if (reached && !j["ok"].isTrue() && j["reason"].text() == "wrong") {
                 g_busy--;
                 return say(0, "That reset code is wrong or used up. Ask a Creator for a new one.");
             }
             done(j, reached);
         });
}

void connectDiscord() {
    if (!busy() && active()) startDiscord(false);
}

void disconnectDiscord() {
    Saved* a = active();
    if (!a || busy()) return;
    std::string token = a->token;
    g_busy++;
    post("/account/discord/unlink", body({{"token", token}, {"device", unlock::deviceId()}}), [token](ac::Json const& j, bool reached) {
        g_busy--;
        if (!reached) return say(0, kNoServer);
        Saved* now = active();
        if (j["ok"].isTrue() && now && now->token == token) {
            applyUser(*now, j["user"]);
            save();
            say(2, "Discord disconnected.");
        } else {
            say(0, reasonText(j["reason"].text()));
        }
    });
}

void logInWithDiscord() {
    if (!busy()) startDiscord(true);
}

bool discordWaiting() { return g_waiting; }

void cancelDiscord() {
    g_waiting = false;
    g_state.clear();
    say(1, "Cancelled.");
}

int savedCount() {
    load();
    return static_cast<int>(g_saved.size());
}
std::string savedName(int i) { return i >= 0 && i < savedCount() ? g_saved[i].name : std::string(); }
bool savedLoggedIn(int i) { return i >= 0 && i < savedCount() && !g_saved[i].token.empty(); }
int activeIndex() { return active() ? g_active : -1; }

void switchTo(int i) {
    if (i < 0 || i >= savedCount() || g_saved[i].token.empty()) return;
    g_active = i;
    g_online = false;
    g_adding = false;
    g_waiting = false;
    g_versions.clear();
    g_vLoaded = false;
    save();
    say(2, "Switched to " + g_saved[i].name + ".");
    refreshNow(true);
}

void forget(int i) {
    if (i < 0 || i >= savedCount()) return;
    std::string token = g_saved[i].token;
    if (!token.empty() && ready()) post("/account/logout", body({{"token", token}, {"device", unlock::deviceId()}}), [](ac::Json const&, bool) {});
    std::string gone = g_saved[i].name;
    g_saved.erase(g_saved.begin() + i);
    if (g_active == i) {
        g_active = -1;
        g_online = false;
        g_versions.clear();
        g_vLoaded = false;
    } else if (g_active > i) {
        g_active--;
    }
    save();
    say(1, "Logged out of " + gone + " on this PC.");
}

void startAdding() {
    g_adding = true;
    g_active = -1;  // the login form shows; your other accounts stay saved
    g_online = false;
    save();
    clearStatus();
}

bool busy() { return g_busy > 0; }
int statusLevel() { return g_level; }
std::string const& statusText() { return g_text; }
void showStatus(int level, std::string text) { say(level, std::move(text)); }

void clearStatus() {
    g_level = -1;
    g_text.clear();
}

bool showWelcome() {
    load();
    return !g_welcomeDone && g_saved.empty();
}

void closeWelcome() {
    g_welcomeDone = true;
    save();
}

// ---------------------------------------------------------------- versions

std::string currentVersion() { return shortVersion(Mod::get()->getVersion().toVString()); }

void loadVersions() {
    Saved* a = active();
    if (!a || g_vBusy) return;
    if (!ready()) {
        g_vLevel = 1;
        g_vText = kNotSetUp;
        return;
    }
    g_vBusy = true;
    g_vLevel = 1;
    g_vText = "Looking in #archives...";
    post("/account/versions", body({{"token", a->token}, {"device", unlock::deviceId()}}), [](ac::Json const& j, bool reached) {
        g_vBusy = false;
        g_vLoaded = true;
        if (!reached) {
            g_vLevel = 0;
            g_vText = kNoServer;
            return;
        }
        if (!j["ok"].isTrue()) {
            std::string r = j["reason"].text();
            g_vLevel = 0;
            if (r == "notcreator") g_vText = "Only Creators can use Versions.";
            else if (r == "noaccess") g_vText = "The bot can't see #archives. Give it View Channel + Read Message History there.";
            else if (r == "loggedout") g_vText = reasonText(r);
            else g_vText = "Discord didn't answer. Try again in a moment.";
            return;
        }
        g_versions.clear();
        auto const& list = j["versions"];
        for (size_t i = 0; i < list.size(); i++) {
            auto const& v = list.at(i);
            Version out;
            out.version = v["version"].text();
            out.file = v["file"].text();
            out.url = v["url"].text();
            out.note = v["note"].text();
            out.posted = v["posted"].text().substr(0, 10);
            out.size = v["size"].number();
            if (out.url.rfind("https://", 0) == 0) g_versions.push_back(out);
        }
        if (g_versions.empty()) {
            g_vLevel = 0;
            g_vText = j["hint"].text() == "intent"
                          ? "The bot can't read #archives. Turn on \"Message Content Intent\" for it (see the setup guide)."
                          : "No .geode files in #archives yet. Post a version there and press Refresh.";
        } else {
            g_vLevel = 2;
            g_vText = "Found " + std::to_string(g_versions.size()) + " version" + (g_versions.size() == 1 ? "" : "s") + " in #archives.";
        }
    });
}

bool versionsBusy() { return g_vBusy; }
bool versionsLoaded() { return g_vLoaded; }
std::vector<Version> const& versions() { return g_versions; }
int versionsLevel() { return g_vLevel; }
std::string const& versionsText() { return g_vText; }

void install(int index) {
    if (!perkEverything() || g_install == 1 || index < 0 || index >= static_cast<int>(g_versions.size())) return;
    Version v = g_versions[index];
    g_install = 1;
    g_installText = "Downloading " + (v.version.empty() ? v.file : v.version) + "...";
    auto req = web::WebRequest();
    req.timeout(asp::Duration::fromMillis(120000));
    geode::async::spawn(req.get(v.url), [v](web::WebResponse res) {
        if (!res.ok()) {
            g_install = 3;
            g_installText = "Download failed (" + std::to_string(res.code()) + "). Press Refresh and try again.";
            return;
        }
        auto bytes = res.data();
        std::string why;
        if (!checkPackage(bytes, why)) {
            g_install = 3;
            g_installText = why;
            return;
        }
        std::error_code ec;
        auto target = paths::package();
        if (target.empty()) {
            g_install = 3;
            g_installText = "Couldn't find sketch's own file in geode/mods.";
            return;
        }
        // keep a copy of the version you have now, just in case
        auto backup = paths::save() / "sketch before switching.geode";
        std::filesystem::create_directories(paths::save(), ec);
        std::filesystem::copy_file(target, backup, std::filesystem::copy_options::overwrite_existing, ec);
        auto tmp = target;
        tmp += ".download";
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!f) {
                g_install = 3;
                g_installText = "Couldn't save the file (is the game folder read-only?).";
                return;
            }
        }
        ec.clear();
        std::filesystem::rename(tmp, target, ec);
        if (ec) {
            ec.clear();
            std::filesystem::copy_file(tmp, target, std::filesystem::copy_options::overwrite_existing, ec);
            std::filesystem::remove(tmp, ec);
            if (ec) {
                g_install = 3;
                g_installText = "Couldn't swap the file. Close other programs using it and try again.";
                return;
            }
        }
        g_install = 2;
        g_installVer = v.version.empty() ? v.file : v.version;
        g_installText = "Ready! Restart Geometry Dash to use " + g_installVer + ".";
    });
}

int installState() { return g_install; }
std::string const& installText() { return g_installText; }
std::string const& installedVersion() { return g_installVer; }

void restartGame() {
    saveConfig();
    geode::utils::game::restart(true);
}

}  // namespace account
