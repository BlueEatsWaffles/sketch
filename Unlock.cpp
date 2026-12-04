#include "Unlock.hpp"
#include "Config.hpp"
#include "Overlay.hpp"
#include "Server.hpp"
#include "Theme.hpp"
#include "UnlockCore.hpp"
#include "Account.hpp"
#include "WinPaths.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>

#include <chrono>
#include <cstdio>
#include <random>

namespace unlock {

namespace {

// ===========================================================================
//  FILL THIS IN (see "Black Hole code.txt")
// ===========================================================================
// Your Discord server's invite link, like "https://discord.gg/abcd1234".
// Tip: make it a link that never expires.
constexpr char const* kDiscordInvite = "https://discord.gg/HeBBxetzA5";
// The scrambled form of the Black Hole code you post in the Discord.
// (The real code is NOT written here, so people can't just read it on GitHub.)
// To change the code, ask Claude for the new scrambled form and paste it here.
constexpr char const* kCodeHash = "180f81db009a33dd";
// (Dimension Rift codes are checked by the sketch server: its address is in Server.hpp.)
// ===========================================================================

using Clock = std::chrono::steady_clock;
Clock::time_point g_previewEnd{};
bool g_previewOn = false;
int g_level = -1;
std::string g_text;

void say(int level, std::string text) {
    g_level = level;
    g_text = std::move(text);
}

template <size_t N>
void copyTo(char (&dst)[N], std::string const& src) {
    std::snprintf(dst, N, "%s", src.c_str());
}

// Dimension Rift
bool g_riftBusy = false;
Clock::time_point g_riftStart{};
int g_riftLevel = -1;
std::string g_riftText;

void riftSay(int level, std::string text) {
    g_riftLevel = level;
    g_riftText = std::move(text);
}

// the server answers like {"ok":true} or {"ok":false,"reason":"used"}
bool has(std::string const& body, char const* bit) { return body.find(bit) != std::string::npos; }

}  // namespace

// this PC's id (scrambled). Windows' own id, so reinstalling sketch keeps your code working.
// If Windows won't say, a random one is made once and saved.
std::string const& deviceId() {
    static std::string id;
    if (!id.empty()) return id;
    std::string raw = winpaths::machineId();
    if (!raw.empty()) {
        id = "w" + unlockcore::deviceTag(raw);
        return id;
    }
    auto& c = cfg();
    if (std::string(c.riftDevice).size() < 16) {
        std::random_device rd;
        std::mt19937_64 rng((static_cast<uint64_t>(rd()) << 32) ^ rd() ^
                            static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
        char buf[40];
        std::snprintf(buf, sizeof(buf), "r%016llx%016llx", static_cast<unsigned long long>(rng()),
                      static_cast<unsigned long long>(rng()));
        copyTo(c.riftDevice, buf);
        saveConfig();
    }
    id = c.riftDevice;
    return id;
}

bool blackHole() {
    auto const& c = cfg();
    return account::perkBlackHole() || unlockcore::isUnlocked(c.bhKey, c.bhProof);
}

bool discordReady() { return kDiscordInvite[0] != 0; }

void openDiscord() {
    if (!discordReady()) {
        say(1, "The Discord link isn't set up yet. Check back soon!");
        return;
    }
    geode::utils::web::openLinkInBrowser(kDiscordInvite);
}

void startPreview(float seconds) {
    g_previewEnd = Clock::now() + std::chrono::milliseconds(static_cast<long long>(seconds * 1000.f));
    g_previewOn = true;
}

bool previewing() {
    if (!g_previewOn) return false;
    if (Clock::now() < g_previewEnd) return true;
    g_previewOn = false;
    if (!blackHole()) overlay::toast("Test drive over! Get the free code in the Discord to keep it.", overlay::Info);
    return false;
}

float previewLeft() {
    if (!previewing()) return 0.f;
    return std::chrono::duration<float>(g_previewEnd - Clock::now()).count();
}

void check(std::string code) {
    code = unlockcore::normalizeCode(code);
    if (code.empty()) {
        say(0, "Type the code from the sketch Discord first.");
        return;
    }
    if (code.size() >= sizeof(cfg().bhKey)) {
        say(0, "That's too long to be the code.");
        return;
    }
    if (!unlockcore::codeMatches(code, kCodeHash)) {
        say(0, "That's not the code. Check the sketch Discord and try again.");
        return;
    }
    auto& c = cfg();
    copyTo(c.bhKey, code);
    copyTo(c.bhProof, unlockcore::proofFor(code));
    c.themeIndex = theme::blackHoleIndex();
    saveConfig();
    say(2, "Unlocked! Have fun <3");
    overlay::toast("Black Hole unlocked! Have fun <3", overlay::Good);
}

bool rift() {
    if (account::perkRift()) return true;  // Moderators and Creators get it automatically
    auto const& c = cfg();
    if (!c.riftCode[0] || !c.riftProof[0]) return false;
    return unlockcore::riftUnlocked(c.riftCode, c.riftProof, deviceId());
}

bool riftReady() { return kServerUrl[0] != 0; }
bool riftBusy() {
    if (g_riftBusy && Clock::now() - g_riftStart > std::chrono::seconds(25)) {  // never heard back: let them try again
        g_riftBusy = false;
        riftSay(0, "Couldn't reach the code server. Check your internet and try again.");
    }
    return g_riftBusy;
}

void redeemRift(std::string code) {
    if (riftBusy()) return;
    code = unlockcore::riftDigits(code);
    if (code.empty()) {
        riftSay(0, "Type your code first.");
        return;
    }
    if (code.size() != 8) {
        riftSay(0, "Codes are 8 numbers long. Check yours and try again.");
        return;
    }
    if (!riftReady()) {
        riftSay(1, "Dimension Rift codes aren't set up yet. Check back soon!");
        return;
    }
    std::string device = deviceId();
    g_riftBusy = true;
    g_riftStart = Clock::now();
    riftSay(1, "Checking your code...");
    auto req = geode::utils::web::WebRequest();
    req.header("Content-Type", "application/json");
    req.bodyString("{\"code\":\"" + code + "\",\"device\":\"" + device + "\"}");
    req.timeout(asp::Duration::fromMillis(15000));
    geode::async::spawn(req.post(std::string(kServerUrl) + "/redeem"), [code, device](geode::utils::web::WebResponse res) {
        g_riftBusy = false;  // this runs back on the game's main thread
        std::string body = res.string().unwrapOr("");
        if (has(body, "\"ok\":true")) {
            auto& c = cfg();
            copyTo(c.riftCode, code);
            copyTo(c.riftProof, unlockcore::riftProof(code, device));
            c.visionStyle = 15;
            saveConfig();
            riftSay(2, "Unlocked! Welcome to the Rift.");
            overlay::toast("Dimension Rift unlocked!", overlay::Good);
        } else if (has(body, "\"used\"")) {
            riftSay(0, "Someone already used that code. Each code works for one person only.");
        } else if (has(body, "\"slow\"")) {
            riftSay(0, "Too many tries today. Try again tomorrow.");
        } else if (has(body, "\"bad\"")) {
            riftSay(0, "That code isn't real. Check it and try again.");
        } else {
            riftSay(0, "Couldn't reach the code server. Check your internet and try again.");
        }
    });
}

int riftStatusLevel() { return g_riftLevel; }
std::string const& riftStatusText() { return g_riftText; }

int statusLevel() { return g_level; }
std::string const& statusText() { return g_text; }

}  // namespace unlock
