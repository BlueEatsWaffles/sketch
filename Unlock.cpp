#include "Unlock.hpp"
#include "Config.hpp"
#include "Overlay.hpp"
#include "Theme.hpp"
#include "UnlockCore.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>

#include <chrono>
#include <cstdio>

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

}  // namespace

bool blackHole() {
    auto const& c = cfg();
    return unlockcore::isUnlocked(c.bhKey, c.bhProof);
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

int statusLevel() { return g_level; }
std::string const& statusText() { return g_text; }

}  // namespace unlock
