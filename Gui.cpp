#include "Gui.hpp"
#include "Tweaks.hpp"
#include "Clips.hpp"
#include "Account.hpp"
#include "BlackHole.hpp"
#include "Bot.hpp"
#include "Config.hpp"
#include "Hacks.hpp"
#include "Import.hpp"
#include "Overlay.hpp"
#include "Predict.hpp"
#include "Render.hpp"
#include "Stats.hpp"
#include "Theme.hpp"
#include "Ui.hpp"
#include "Unlock.hpp"
#include "Util.hpp"
#include "Visuals.hpp"
#include "Vision.hpp"
#include "Beat.hpp"
#include "Ghost.hpp"
#include "Photo.hpp"
#include "Practice.hpp"
#include "FrameGaps.hpp"
#include "WinPaths.hpp"

#include <Geode/Geode.hpp>
#include <imgui-cocos.hpp>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

using namespace geode::prelude;

namespace gui {

namespace {

// Sketch Vision's Ray style (heavy): picking it shows a warning first
constexpr int kRayStyle = 6;
bool g_rayWarn = false;
int g_rayBefore = 0;
// Dimension Rift: a Sketch Vision look you only get with your own code from #support
constexpr int kRiftStyle = 15;
bool g_riftPanel = false;
char g_riftInput[24] = "";

bool g_open = false;
float g_openT = 0.f;      // 0 = closed, 1 = open (bouncy, can go a bit past 1)
int g_tab = 0;
double g_tabTime = 0.0;   // when the current tab was opened
float g_markerY = -1.f;
float g_scrollCur = 0.f;
float g_scrollTarget = 0.f;
float g_saveTimer = 0.f;

std::vector<std::string> g_macros;
bool g_macrosDirty = true;
int g_selMacro = -1;
int g_resetClicks = 0;
bool g_importScanned = false;
std::string g_importSel;
bool g_autoChecked = false;

// every tab (Versions only shows for Creators)
constexpr int kTabTotal = 12;
constexpr int kTabAccount = 9;
constexpr int kTabVersions = 10;
constexpr int kTabPractice = 11;
char const* const kTabs[kTabTotal] = {"Bot", "Pathfinder", "Player", "Visual", "Speed", "Render",
                                      "Labels", "Extra", "Themes", "Account", "Versions", "Practice"};
char const* const kTabTitles[kTabTotal] = {"Bot & Replays", "Pathfinder", "Player", "Hitboxes & Visuals", "Speed",
                                           "Video Maker",   "Labels",  "Extra",  "Themes", "Your account", "Versions",
                                           "Practice"};
// top to bottom (Practice sits right under Player)
constexpr int kTabOrder[kTabTotal] = {0, 1, 2, kTabPractice, 3, 4, 5, 6, 7, 8, kTabAccount, kTabVersions};

// the tabs you can see right now, top to bottom
int visibleTabs(int* out) {
    int n = 0;
    for (int id : kTabOrder)
        if (id != kTabVersions || account::perkEverything()) out[n++] = id;
    return n;
}

char const* const kFontNames[] = {"ImGui pixel font", "Segoe UI Bold", "Comic Sans Bold (sketchy!)", "Consolas Bold",
                                  "Segoe UI"};
char const* const kFontFiles[] = {"", "segoeuib.ttf", "comicbd.ttf", "consolab.ttf", "segoeui.ttf"};
constexpr int kFontCount = 5;

std::string fontPath(int idx) {
    if (idx <= 0 || idx >= kFontCount) return {};
    char win[MAX_PATH] = {};
    UINT n = GetWindowsDirectoryA(win, MAX_PATH);
    std::string base = (n > 0 && n < MAX_PATH) ? std::string(win) : std::string("C:\\Windows");
    return base + "\\Fonts\\" + kFontFiles[idx];
}

ImVec2 v2(float x, float y) { return ImVec2(x, y); }

float enterTime() { return static_cast<float>(ImGui::GetTime() - g_tabTime); }

// ---------------------------------------------------------------------------
//  Little hand-drawn tab icons
// ---------------------------------------------------------------------------
void drawIcon(ImDrawList* dl, int idx, ImVec2 c, float r, ImU32 col, float th) {
    switch (idx) {
        case 0: {  // bot: robot head
            dl->AddRect(v2(c.x - r, c.y - r * 0.7f), v2(c.x + r, c.y + r * 0.8f), col, r * 0.3f, 0, th);
            dl->AddCircleFilled(v2(c.x - r * 0.4f, c.y), r * 0.2f, col);
            dl->AddCircleFilled(v2(c.x + r * 0.4f, c.y), r * 0.2f, col);
            dl->AddLine(v2(c.x, c.y - r * 0.7f), v2(c.x, c.y - r * 1.1f), col, th);
            dl->AddCircleFilled(v2(c.x, c.y - r * 1.15f), r * 0.15f, col);
            break;
        }
        case 1: {  // predict: crystal ball with a sparkle
            dl->AddCircle(v2(c.x, c.y - r * 0.15f), r * 0.85f, col, 0, th);
            dl->AddLine(v2(c.x - r * 0.8f, c.y + r * 0.95f), v2(c.x + r * 0.8f, c.y + r * 0.95f), col, th * 1.3f);
            float tw = 0.6f + 0.4f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.f);
            dl->AddLine(v2(c.x + r * 0.15f, c.y - r * 0.55f * tw), v2(c.x + r * 0.15f, c.y + r * 0.15f * tw), col, th * 0.8f);
            dl->AddLine(v2(c.x - r * 0.2f, c.y - r * 0.2f), v2(c.x + r * 0.5f, c.y - r * 0.2f), col, th * 0.8f);
            break;
        }
        case 2: {  // player: GD cube
            dl->AddRect(v2(c.x - r, c.y - r), v2(c.x + r, c.y + r), col, 0.f, 0, th);
            dl->AddRectFilled(v2(c.x - r * 0.4f, c.y - r * 0.4f), v2(c.x + r * 0.4f, c.y + r * 0.4f), col);
            break;
        }
        case 3: {  // visual: eye
            for (int i = 0; i < 24; i++) {
                float a = 6.2831853f * static_cast<float>(i) / 24.f;
                dl->PathLineTo(v2(c.x + std::cos(a) * r, c.y + std::sin(a) * r * 0.55f));
            }
            dl->PathStroke(col, ImDrawFlags_Closed, th);
            dl->AddCircleFilled(c, r * 0.3f, col);
            break;
        }
        case 4: {  // speed: lightning bolt
            ImVec2 pts[6] = {
                v2(c.x + r * 0.25f, c.y - r),        v2(c.x - r * 0.55f, c.y + r * 0.1f), v2(c.x - r * 0.02f, c.y + r * 0.1f),
                v2(c.x - r * 0.25f, c.y + r),        v2(c.x + r * 0.55f, c.y - r * 0.15f), v2(c.x + r * 0.02f, c.y - r * 0.15f),
            };
            dl->AddPolyline(pts, 6, col, ImDrawFlags_Closed, th);
            break;
        }
        case 5: {  // render: camera
            dl->AddRect(v2(c.x - r, c.y - r * 0.6f), v2(c.x + r * 0.35f, c.y + r * 0.6f), col, r * 0.2f, 0, th);
            dl->AddTriangleFilled(v2(c.x + r * 0.35f, c.y), v2(c.x + r, c.y - r * 0.5f), v2(c.x + r, c.y + r * 0.5f), col);
            break;
        }
        case 6: {  // labels: note with lines
            dl->AddRect(v2(c.x - r * 0.8f, c.y - r), v2(c.x + r * 0.8f, c.y + r), col, r * 0.15f, 0, th);
            for (int i = -1; i <= 1; i++)
                dl->AddLine(v2(c.x - r * 0.45f, c.y + i * r * 0.45f), v2(c.x + r * 0.45f, c.y + i * r * 0.45f), col, th * 0.8f);
            break;
        }
        case 7: {  // extra: gear
            dl->AddCircle(c, r * 0.55f, col, 0, th);
            for (int i = 0; i < 8; i++) {
                float a = 6.2831853f * static_cast<float>(i) / 8.f;
                dl->AddLine(v2(c.x + std::cos(a) * r * 0.55f, c.y + std::sin(a) * r * 0.55f),
                            v2(c.x + std::cos(a) * r, c.y + std::sin(a) * r), col, th * 1.3f);
            }
            dl->AddCircleFilled(c, r * 0.18f, col);
            break;
        }
        case 9: {  // account: a little person
            dl->AddCircle(v2(c.x, c.y - r * 0.45f), r * 0.42f, col, 0, th);
            dl->PathArcTo(v2(c.x, c.y + r * 1.0f), r * 0.85f, 3.14159265f * 1.08f, 3.14159265f * 1.92f, 12);
            dl->PathStroke(col, 0, th);
            break;
        }
        case 10: {  // versions: a stack of files with an arrow going round
            dl->AddRect(v2(c.x - r * 0.75f, c.y - r * 0.55f), v2(c.x + r * 0.45f, c.y + r * 0.95f), col, r * 0.12f, 0, th);
            dl->AddLine(v2(c.x - r * 0.45f, c.y - r * 0.85f), v2(c.x + r * 0.75f, c.y - r * 0.85f), col, th);
            dl->AddLine(v2(c.x + r * 0.75f, c.y - r * 0.85f), v2(c.x + r * 0.75f, c.y + r * 0.65f), col, th);
            dl->AddLine(v2(c.x - r * 0.45f, c.y + r * 0.05f), v2(c.x + r * 0.15f, c.y + r * 0.05f), col, th * 0.8f);
            dl->AddLine(v2(c.x - r * 0.45f, c.y + r * 0.45f), v2(c.x + r * 0.15f, c.y + r * 0.45f), col, th * 0.8f);
            break;
        }
        case 11: {  // practice: a target with a dart in the middle
            dl->AddCircle(c, r, col, 0, th);
            dl->AddCircle(c, r * 0.55f, col, 0, th * 0.9f);
            dl->AddCircleFilled(c, r * 0.18f, col);
            dl->AddLine(v2(c.x + r * 0.15f, c.y - r * 0.15f), v2(c.x + r * 1.05f, c.y - r * 1.05f), col, th * 0.9f);
            break;
        }
        case 8: {  // themes: paint palette
            dl->AddCircle(c, r, col, 0, th);
            dl->AddCircleFilled(v2(c.x - r * 0.4f, c.y - r * 0.3f), r * 0.2f, col);
            dl->AddCircleFilled(v2(c.x + r * 0.15f, c.y - r * 0.5f), r * 0.2f, col);
            dl->AddCircleFilled(v2(c.x + r * 0.5f, c.y + r * 0.05f), r * 0.2f, col);
            break;
        }
    }
}

// ---------------------------------------------------------------------------
//  Tab: Bot
// ---------------------------------------------------------------------------
void botStatusCard() {
    auto* dl = ImGui::GetWindowDrawList();
    auto const& t = theme::live();
    float s = ui::sc();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = util::maxv(ImGui::GetContentRegionAvail().x - 8.f * s, 50.f);
    float h = 58.f * s;
    ImGui::Dummy(ImVec2(w, h));

    auto st = bot::state();
    auto const& m = bot::macro();
    ImVec2 a = p, b(p.x + w, p.y + h);
    dl->AddRectFilled(a, b, theme::col(t.field), cfg().rounding * s);
    ui::sketchRect(dl, a, b, theme::col(t.outline), cfg().outline * s * 0.8f, cfg().rounding * s, 0xB07u);

    float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 5.f);
    Col dot = st == bot::State::Record ? rgb(255, 70, 70) : (st == bot::State::Play ? rgb(80, 220, 120) : t.textDim);
    float dotA = st == bot::State::Idle ? 0.7f : (0.55f + 0.45f * pulse);
    ImVec2 dc(a.x + 22.f * s, a.y + h * 0.5f);
    dl->AddCircleFilled(dc, 9.f * s, theme::col(dot, dotA));
    dl->AddCircle(dc, 9.f * s, theme::col(t.outline), 0, 2.f * s);

    char const* title = st == bot::State::Record ? "RECORDING" : (st == bot::State::Play ? "PLAYING" : "IDLE");
    float fs = ImGui::GetFontSize();
    ui::text(dl, v2(a.x + 42.f * s, a.y + 8.f * s), theme::col(t.text), title, nullptr, fs * 1.25f);

    char buf[200];
    auto pl = hacks::playLayer();
    uint32_t f = pl ? bot::frame(pl) : 0u;
    if (st == bot::State::Idle) {
        if (m.inputs.empty() && m.fixes.empty())
            std::snprintf(buf, sizeof(buf), "No macro loaded");
        else
            std::snprintf(buf, sizeof(buf), "Loaded: %zu clicks, %zu fixes, %.1fs%s%s", m.inputs.size(), m.fixes.size(),
                          bot::lastFrame() / 240.0, m.level.empty() ? "" : "  -  ", m.level.c_str());
    } else if (st == bot::State::Record) {
        std::snprintf(buf, sizeof(buf), "Frame %u   -   %zu clicks   -   %zu fixes", f, m.inputs.size(), m.fixes.size());
    } else {
        std::snprintf(buf, sizeof(buf), "Frame %u of %u", f, bot::lastFrame());
    }
    dl->PushClipRect(a, b, true);
    ui::text(dl, v2(a.x + 42.f * s, a.y + 10.f * s + fs * 1.3f), theme::col(t.textDim), buf);
    dl->PopClipRect();
}

std::string lowerStr(std::string s) {
    for (auto& ch : s) ch = static_cast<char>((ch >= 'A' && ch <= 'Z') ? ch - 'A' + 'a' : ch);
    return s;
}

void importSection() {
    auto& c = cfg();
    float s = ui::sc();
    ui::section("Macros from other bots");
    ui::note("Play macros made with Eclipse (.gdr2), Mega Hack, xdBot, zBot or Prism (.gdr), "
             "yBot 2 (.ybot) and ToastyReplay (.ttr). They're found by themselves. "
             "You can also drop the files into the macros folder (the Folder button above).");
    if (!g_importScanned) {
        g_importScanned = true;
        imports::scan();
    }
    ui::inputText("Search##impsearch", c.importSearch, sizeof(c.importSearch), "level or file name");

    float gap = ImGui::GetStyle().ItemSpacing.x;
    float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap * 2.f) / 3.f;
    auto loadSel = [&](bool play) {
        if (g_importSel.empty()) {
            overlay::toast("Pick a macro in the list first.", overlay::Warn);
            return;
        }
        std::string sum, err;
        if (!imports::load(g_importSel, sum, err)) {
            overlay::toast(err, overlay::Bad);
            return;
        }
        overlay::toast("Loaded " + sum, overlay::Good);
        if (play) bot::startPlay();
    };
    if (ui::button(imports::scanning() ? "Looking...##imprescan" : "Look again##imprescan", v2(bw, 0))) imports::scan();
    ImGui::SameLine();
    if (ui::button("Load##impload", v2(bw, 0))) loadSel(false);
    ImGui::SameLine();
    if (ui::button("Load & Play##impplay", v2(bw, 0), true)) loadSel(true);

    auto all = imports::found();
    std::string q = lowerStr(c.importSearch);
    int shown = 0, matches = 0;
    auto* dl = ImGui::GetWindowDrawList();
    auto const& t = theme::live();
    for (size_t i = 0; i < all.size(); i++) {
        auto const& f = all[i];
        if (!q.empty() && lowerStr(f.name).find(q) == std::string::npos && lowerStr(f.bot).find(q) == std::string::npos)
            continue;
        matches++;
        if (shown >= 80) continue;
        shown++;
        ImGui::PushID(static_cast<int>(i) + 5000);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = util::maxv(ImGui::GetContentRegionAvail().x - 8.f * s, 50.f);
        float h = ImGui::GetFontSize() + 10.f * s;
        bool clicked = ImGui::InvisibleButton("##imp", v2(w, h));
        bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetTooltip("%s", f.path.c_str());
        bool sel = (g_importSel == f.path);
        if (clicked) g_importSel = f.path;
        if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            g_importSel = f.path;
            loadSel(false);
        }
        ImGuiID id = ImGui::GetID("##imp");
        float sa = ui::anim(id, sel ? 1.f : 0.f, 14.f);
        float ha = ui::anim(id ^ 0x77u, hov ? 1.f : 0.f, 14.f);
        if (sa + ha > 0.01f)
            dl->AddRectFilled(p, v2(p.x + w, p.y + h), theme::col(theme::mix(t.field, t.accent, sa * 0.35f), 0.5f * ha + sa),
                              cfg().rounding * s * 0.6f);
        ImVec2 tagSize = ui::textSize(f.bot.c_str());
        float tagX = p.x + w - 8.f * s - tagSize.x;
        dl->PushClipRect(p, v2(tagX - 8.f * s, p.y + h), true);
        ui::text(dl, v2(p.x + 10.f * s + ha * 3.f * s, p.y + 5.f * s), theme::col(t.text), f.name.c_str());
        dl->PopClipRect();
        ui::text(dl, v2(tagX, p.y + 5.f * s), theme::col(t.textDim), f.bot.c_str());
        ImGui::PopID();
    }
    if (imports::scanning() && all.empty()) {
        ui::note("Looking for macros on your PC...");
    } else if (all.empty()) {
        ui::note("No macros from other bots found yet. Drop .gdr / .gdr2 / .ybot / .ttr files into the macros "
                 "folder and press Look again.");
    } else if (matches > shown) {
        char b[96];
        std::snprintf(b, sizeof(b), "Showing %d of %d. Type in Search to find more.", shown, matches);
        ui::note(b);
    } else if (matches == 0) {
        ui::note("Nothing matches your search.");
    }
    ui::sliderInt("Frame offset", &c.importOffset, -5, 5,
                  "If a macro from another bot dies right away, try -1 or +1, then load it again.");
    ui::inputText("Also look in folder", c.importDir, sizeof(c.importDir), "C:\\my macros");
}

void tabBot() {
    auto& c = cfg();
    float s = ui::sc();
    ui::section("Bot type");
    ui::note("Works on platformer levels too: left, right and jump are all recorded, and the replay bot keeps your sideways speed exact.");
    static char const* modes[] = {"Macro bot", "Replay bot"};
    ui::segmented("##botmode", &c.botMode, modes, 2);
    ui::note(c.botMode == 0
                 ? "Macro bot: saves only your clicks. Small files. On some levels it can drift a tiny bit."
                 : "Replay bot: saves your clicks AND where the player is. During playback it puts the player back "
                   "in the right spot, so it never drifts.");

    ui::section("Controls");
    botStatusCard();
    ui::spacing(4);
    float gap = ImGui::GetStyle().ItemSpacing.x;
    float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap * 2.f) / 3.f;
    float bh = ui::rowH() * 1.25f;
    auto st = bot::state();
    if (ui::button("Record##botrec", v2(bw, bh), st == bot::State::Record)) bot::startRecord();
    ImGui::SameLine();
    if (ui::button("Play##botplay", v2(bw, bh), st == bot::State::Play)) bot::startPlay();
    ImGui::SameLine();
    if (ui::button("Stop##botstop", v2(bw, bh))) bot::stop();

    if (c.botMode == 1)
        ui::sliderInt("Fix player every N ticks", &c.fixInterval, 1, 60,
                      "1 = most accurate. Bigger number = smaller file.");
    ui::toggle("Block my clicks while playing", &c.blockInputOnPlay, "So you can't mess up the macro by accident.");
    ui::toggle("Stop when the level is beaten", &c.autoStopAtEnd);
    ui::toggle("Make a video while playing", &c.rAutoWithBot, "Starts the Video Maker when you press Play.");

    ui::section("Macro library");
    ui::inputText("Name##macroname", c.macroName, sizeof(c.macroName), "type a name");
    float bw4 = (ImGui::GetContentRegionAvail().x - 8.f * s - gap * 3.f) / 4.f;
    std::string err;
    if (ui::button("Save##msave", v2(bw4, 0))) {
        if (bot::save(c.macroName, err)) overlay::toast(std::string("Saved \"") + c.macroName + "\"", overlay::Good);
        else overlay::toast(err, overlay::Bad);
        g_macrosDirty = true;
    }
    ImGui::SameLine();
    if (ui::button("Load##mload", v2(bw4, 0))) {
        if (bot::load(c.macroName, err)) overlay::toast(std::string("Loaded \"") + c.macroName + "\"", overlay::Good);
        else overlay::toast(err, overlay::Bad);
    }
    ImGui::SameLine();
    if (ui::button("Delete##mdel", v2(bw4, 0))) {
        if (bot::remove(c.macroName)) overlay::toast(std::string("Deleted \"") + c.macroName + "\"", overlay::Info);
        g_macrosDirty = true;
        g_selMacro = -1;
    }
    ImGui::SameLine();
    if (ui::button("Folder##mfolder", v2(bw4, 0))) render::openFolder(util::pathStr(bot::folder()));

    if (g_macrosDirty) {
        g_macros = bot::list();
        g_macrosDirty = false;
    }
    if (g_macros.empty()) {
        ui::note("No saved macros yet. Record one, give it a name and press Save.");
    } else {
        auto* dl = ImGui::GetWindowDrawList();
        auto const& t = theme::live();
        for (int i = 0; i < static_cast<int>(g_macros.size()); i++) {
            ImGui::PushID(i);
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = util::maxv(ImGui::GetContentRegionAvail().x - 8.f * s, 50.f);
            float h = ImGui::GetFontSize() + 10.f * s;
            bool clicked = ImGui::InvisibleButton("##m", v2(w, h));
            bool hov = ImGui::IsItemHovered();
            if (clicked) {
                g_selMacro = i;
                std::snprintf(c.macroName, sizeof(c.macroName), "%s", g_macros[static_cast<size_t>(i)].c_str());
            }
            if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                if (bot::load(g_macros[static_cast<size_t>(i)], err)) overlay::toast("Macro loaded", overlay::Good);
                else overlay::toast(err, overlay::Bad);
            }
            ImGuiID id = ImGui::GetID("##m");
            float sel = ui::anim(id, g_selMacro == i ? 1.f : 0.f, 14.f);
            float ha = ui::anim(id ^ 0x77u, hov ? 1.f : 0.f, 14.f);
            if (sel + ha > 0.01f)
                dl->AddRectFilled(p, v2(p.x + w, p.y + h), theme::col(theme::mix(t.field, t.accent, sel * 0.35f), 0.5f * ha + sel),
                                  cfg().rounding * s * 0.6f);
            // little page icon
            ImVec2 ic(p.x + 14.f * s, p.y + h * 0.5f);
            dl->AddRect(v2(ic.x - 5.f * s, ic.y - 7.f * s), v2(ic.x + 5.f * s, ic.y + 7.f * s), theme::col(t.text), 1.5f * s, 0, 1.5f * s);
            ui::text(dl, v2(p.x + 28.f * s + ha * 3.f * s, p.y + 5.f * s), theme::col(t.text), g_macros[static_cast<size_t>(i)].c_str());
            ImGui::PopID();
        }
        ui::note("Click = pick, double-click = load.");
    }

    importSection();

    ui::section("Frame stepper");
    ui::toggle("Frame stepper (freeze the game)", &c.frameStepper,
               "Freezes the level. Each press of the step key moves it forward by 1 tick (1/240 s). "
               "Hold the key to keep going.");
    ui::keybind("Step 1 tick key", &c.stepKey);
    ui::keybind("Stepper on/off key", &c.stepToggleKey);
    if (ui::button("Step +1 tick##stepbtn", v2(-1.f, 0))) hacks::requestStep();
}

// ---------------------------------------------------------------------------
//  Tab: Pathfinder (a bot that beats the level by itself)
// ---------------------------------------------------------------------------
std::string g_predictSaved;  // where the last file went

std::string clockStr(double secs) {
    if (secs < 0.0) secs = 0.0;
    int t = static_cast<int>(secs);
    char b[32];
    if (t >= 3600) std::snprintf(b, sizeof(b), "%d:%02d:%02d", t / 3600, (t / 60) % 60, t % 60);
    else std::snprintf(b, sizeof(b), "%d:%02d", t / 60, t % 60);
    return b;
}

std::string bigNum(long long n) {
    std::string s = std::to_string(n < 0 ? 0 : n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}

void predictCard() {
    auto* dl = ImGui::GetWindowDrawList();
    auto const& t = theme::live();
    float s = ui::sc();
    float slide = 0.f;
    float en = ui::rowEnter(&slide);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = util::maxv(ImGui::GetContentRegionAvail().x - 8.f * s, 50.f);
    float fs = ImGui::GetFontSize();
    float h = fs * 2.6f + 46.f * s;
    ImGui::Dummy(ImVec2(w, h));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * util::clamp(en * 1.5f, 0.f, 1.f));

    auto ph = predictor::phase();
    bool act = predictor::active();
    bool done = !act && predictor::hasResult();
    bool failed = !act && !done && ph == predict::Phase::Failed;
    auto st = predictor::stats();
    float time = static_cast<float>(ImGui::GetTime());
    ImVec2 a(p.x + slide, p.y), b(p.x + slide + w, p.y + h);
    float R = cfg().rounding * s;

    // little shadow, box, pencil outline
    dl->AddRectFilled(ImVec2(a.x + 4.f * s, a.y + 5.f * s), ImVec2(b.x + 4.f * s, b.y + 5.f * s), theme::col(t.outline, 0.3f), R);
    dl->AddRectFilled(a, b, theme::col(t.field), R);
    ui::sketchRect(dl, a, b, theme::col(t.outline), cfg().outline * s * 0.85f, R, 0x9E1Du);

    // crystal ball that wobbles while the bot thinks
    float bob = act ? std::sin(time * 3.2f) * 3.f * s : 0.f;
    ImVec2 bc(a.x + 32.f * s, a.y + 30.f * s + bob);
    float br = 16.f * s;
    Col ballCol = done ? rgb(90, 220, 130) : (failed ? rgb(240, 90, 90) : t.accent);
    float glow = act ? 0.35f + 0.25f * std::sin(time * 5.f) : 0.2f;
    dl->AddCircleFilled(bc, br * 1.35f, theme::col(ballCol, glow * 0.5f));
    dl->AddCircleFilled(bc, br, theme::col(ballCol, 0.85f));
    dl->AddCircle(bc, br, theme::col(t.outline), 0, 2.4f * s);
    if (act) {  // swirl inside the ball
        for (int i = 0; i < 3; i++) {
            float ang = time * 2.4f + static_cast<float>(i) * 2.094f;
            ImVec2 q(bc.x + std::cos(ang) * br * 0.5f, bc.y + std::sin(ang) * br * 0.5f);
            dl->AddCircleFilled(q, 2.6f * s, theme::col(t.accentText, 0.8f));
        }
    } else if (done) {
        ui::checkMark(dl, bc, br * 0.9f, theme::col(t.accentText), 2.6f * s);
    } else if (failed) {
        ui::crossMark(dl, bc, br * 0.8f, theme::col(t.accentText), 2.6f * s);
    } else {
        dl->AddCircleFilled(ImVec2(bc.x - br * 0.35f, bc.y - br * 0.35f), br * 0.22f, theme::col(t.accentText, 0.7f));
    }
    dl->AddLine(ImVec2(bc.x - br * 0.9f, bc.y + br + 4.f * s), ImVec2(bc.x + br * 0.9f, bc.y + br + 4.f * s), theme::col(t.outline), 3.f * s);

    // title + one line of details
    char const* title = "Ready";
    std::string detail;
    char buf[200];
    if (act && ph == predict::Phase::Verifying) {
        title = "Double-checking...";
        detail = "Playing the run from 0% to make sure it really works.";
    } else if (act) {
        int dots = static_cast<int>(time * 3.f) % 4;
        static char const* const thinking[] = {"Thinking", "Thinking.", "Thinking..", "Thinking..."};
        title = thinking[dots];
        std::snprintf(buf, sizeof(buf), "%sBest %.1f%%   -   %s tries   -   %s backtracks",
                      predictor::twoPlayer() ? "2 players   -   " : "", st.bestPercent, bigNum(st.decisions).c_str(),
                      bigNum(st.backtracks).c_str());
        detail = buf;
    } else if (done) {
        title = "Beat it!";
        std::snprintf(buf, sizeof(buf), "%zu clicks, found in %s. Save it below.", predictor::result().inputs.size(),
                      clockStr(predictor::elapsed()).c_str());
        detail = buf;
    } else if (failed) {
        title = "Gave up";
        detail = predictor::message();
    } else if (!hacks::playLayer()) {
        title = "Open a level";
        detail = "Go into any level, then press the big button.";
    } else {
        detail = "Press the big button and the bot plays this level by itself.";
    }
    float tx = a.x + 62.f * s;
    dl->PushClipRect(a, b, true);
    ui::text(dl, ImVec2(tx, a.y + 9.f * s), theme::col(t.text), title, nullptr, fs * 1.25f);
    if (act) {
        std::string tm = clockStr(predictor::elapsed());
        ImVec2 ts = ui::textSize(tm.c_str());
        ui::text(dl, ImVec2(b.x - 12.f * s - ts.x, a.y + 12.f * s), theme::col(t.textDim), tm.c_str());
    }
    ui::text(dl, ImVec2(tx, a.y + 13.f * s + fs * 1.3f), theme::col(t.textDim), detail.c_str());
    dl->PopClipRect();

    // progress bar (hatched like pencil shading)
    float pct = done ? 100.f : predictor::percentDone();
    float shown = ui::anim(ImGui::GetID("##predbar"), pct / 100.f, 6.f);
    ImVec2 g0(tx, b.y - 20.f * s), g1(b.x - 74.f * s, b.y - 9.f * s);
    dl->AddRectFilled(g0, g1, theme::col(t.panel), 4.f * s);
    if (shown > 0.003f) {
        ImVec2 f1(g0.x + (g1.x - g0.x) * util::clamp(shown, 0.f, 1.f), g1.y);
        dl->AddRectFilled(g0, f1, theme::col(t.accent, 0.9f), 4.f * s);
        ui::hatch(dl, g0, f1, theme::col(t.accentText, 0.25f), 6.f * s, 1.2f * s, 0x4A7Cu);
    }
    ui::sketchRect(dl, g0, g1, theme::col(t.outline), 2.f * s, 4.f * s, 0x4A7Du);
    std::snprintf(buf, sizeof(buf), "%.0f%%", pct);
    ImVec2 ps = ui::textSize(buf);
    ui::text(dl, ImVec2(b.x - 12.f * s - ps.x, (g0.y + g1.y) * 0.5f - fs * 0.5f), theme::col(t.text), buf);
    ImGui::PopStyleVar();
}

void predictSaved(bool ok, std::string const& path, std::string const& err) {
    if (ok) {
        g_predictSaved = path;
        overlay::toast("Saved to " + path, overlay::Good);
    } else {
        overlay::toast(err, overlay::Bad);
    }
}

void tabPredict() {
    auto& c = cfg();
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    bool act = predictor::active();
    auto pl = hacks::playLayer();

    ui::note("Pathfinder finds a way through the level all by itself. It tries, dies, goes back a bit "
             "(backtracking) and tries again until it wins. If it took a wrong turn it goes back further "
             "and tries another path. It uses practice mode while it thinks and never uses speedhack.");
    predictCard();
    ui::spacing(4);

    float bh = ui::rowH() * 1.6f;
    if (!act) {
        if (ui::button("Find the path!##pgo", v2(-1.f, bh), true)) {
            if (!pl) {
                overlay::toast("Open a level first, then press Find the path!", overlay::Warn);
            } else if (predictor::start(pl)) {
                g_predictSaved.clear();
                if (g_open) toggle();  // close the menu so you can watch
            }
        }
    } else {
        if (ui::button("Stop thinking##pstop", v2(-1.f, bh), true)) predictor::stop(true);
        ui::note("You can close the menu and watch. Your clicks are blocked until it's done.");
    }

    ui::section("How should it click?");
    static char const* const timings[] = {"Early", "Normal", "Late"};
    if (act) {
        ui::note("Stop the bot first to change this.");
    } else {
        ui::segmented("##ptiming", &c.predictTiming, timings, 3);
    }
    static char const* const timingNotes[] = {
        "Early: clicks as soon as it safely can. Looks quick and snappy.",
        "Normal: clicks in the middle of the safe window. The safest choice.",
        "Late: waits until the very last safe moment. Looks risky and cool.",
    };
    ui::note(timingNotes[util::clamp(c.predictTiming, 0, 2)]);

    ui::section("Smarts");
    ui::sliderInt("Look-ahead after a click", &c.predictMargin, 8, 90,
                  "How far (in ticks) the bot checks that a click is really safe.\n"
                  "Bigger = smarter on hard parts, but slower.");
    ui::toggle("Double-check from the start", &c.predictVerify,
               "When it wins, it plays the whole run again from 0% to make sure it works.\nKeep this on!");
    ui::toggle("Show the bot thinking", &c.predictShow, "Shows how far the bot got while it thinks.");
    ui::sliderInt("Thinking speed", &c.predictBudget, 4, 60,
                  "Milliseconds of thinking per frame.\nBigger = finds the run faster, but the game gets choppy.");

    ui::section("Save the run");
    if (!predictor::hasResult()) {
        ui::note("When the bot beats the level, you can save it here.");
    } else {
        char info[200];
        std::snprintf(info, sizeof(info), "Run for \"%s\": %zu clicks.", predictor::levelName().c_str(),
                      predictor::result().inputs.size());
        ui::note(info);
        if (!c.predictName[0]) std::snprintf(c.predictName, sizeof(c.predictName), "%s", predictor::defaultName().c_str());
        ui::inputText("File name##pname", c.predictName, sizeof(c.predictName), predictor::defaultName().c_str());
        static char const* const formats[] = {"GDR (.gdr) - works in other bots", "sketch (.skm) - this menu"};
        ui::combo("File type", &c.predictFormat, formats, 2,
                  ".gdr works in Mega Hack, xdBot, zBot, Prism, ToastyReplay and this menu.");

        std::string name = c.predictName;
        std::string err, path;
        float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap * 2.f) / 3.f;
        if (ui::button("Save as macro##psavelib", v2(bw, 0), true)) {
            bool ok = predictor::saveToLibrary(name, err);
            if (ok) {
                g_macrosDirty = true;
                std::snprintf(c.macroName, sizeof(c.macroName), "%s", util::safeFileName(name).c_str());
                g_predictSaved = "your macro library (Bot tab)";
                overlay::toast("Saved! It's in the Bot tab's macro list.", overlay::Good);
            } else {
                overlay::toast(err, overlay::Bad);
            }
        }
        ImGui::SameLine();
        if (ui::button("Save to Downloads##psavedl", v2(bw, 0))) {
            bool ok = predictor::saveToFolder(winpaths::downloads(), name, c.predictFormat, path, err);
            predictSaved(ok, path, err);
        }
        ImGui::SameLine();
        if (ui::button("Watch it##pwatch", v2(bw, 0))) {
            if (predictor::watch() && g_open) toggle();
        }

        ui::inputText("Your folder##pdir", c.predictDir, sizeof(c.predictDir), "C:\\my bot runs");
        float bw2 = (ImGui::GetContentRegionAvail().x - 8.f * s - gap) / 2.f;
        if (ui::button("Save to my folder##psavedir", v2(bw2, 0))) {
            bool ok = predictor::saveToFolder(c.predictDir, name, c.predictFormat, path, err);
            predictSaved(ok, path, err);
        }
        ImGui::SameLine();
        if (ui::button("Open my folder##popendir", v2(bw2, 0))) {
            if (c.predictDir[0]) render::openFolder(c.predictDir);
            else overlay::toast("Type a folder first.", overlay::Warn);
        }
        if (ui::button("Make a video of it##pvideo", v2(-1.f, 0))) {
            bool old = c.rAutoWithBot;
            c.rAutoWithBot = true;  // the Video Maker starts with the playback
            bool ok = predictor::watch();
            c.rAutoWithBot = old;
            if (ok && g_open) toggle();
        }
        if (!g_predictSaved.empty()) {
            std::string m = "Last saved to: " + g_predictSaved;
            ui::note(m.c_str());
        }
    }

    ui::section("Good to know");
    ui::note("- Works on normal and 2-player levels (each player gets its own clicks).\n"
             "- Platformer levels aren't supported by Pathfinder yet (the macro bot in the Bot tab can record and play them).\n"
             "- Short levels take seconds. Extreme demons can take a long time: turn Thinking speed up and let it run.\n"
             "- It can only beat levels that are possible at 240 ticks a second.\n"
             "- It's in practice mode, so nothing gets saved to your stats.\n"
             "- When it wins it asks if you want to save the run, then plays it for you.");
}

// ---------------------------------------------------------------------------
//  Tab: Player
// ---------------------------------------------------------------------------
void tabPlayer() {
    auto& c = cfg();
    ui::section("Not dying");
    ui::toggle("Noclip", &c.noclip, "You can't die. Spikes go right through you.");
    if (ui::subBegin("##noclipsub", c.noclip)) {
        ui::toggle("Player 1", &c.noclipP1);
        ui::toggle("Player 2", &c.noclipP2);
        ui::toggle("Red flash when you get hit", &c.deathFlash);
        ui::keybind("Noclip on/off key", &c.noclipKey);
        ui::subEnd();
    }
    ui::toggle("Safe mode", &c.safeMode, "Your progress and stars will NOT be saved.");
    ui::toggle("Auto safe mode", &c.autoSafe, "Turns safe mode on by itself whenever a cheat is on.");

    ui::section("Respawning");
    ui::toggle("Custom respawn time", &c.customRespawn);
    if (ui::subBegin("##respawnsub", c.customRespawn)) {
        ui::sliderFloat("Respawn delay (seconds)", &c.respawnDelay, 0.f, 2.f, "%.2f s", "0 = instant respawn");
        ui::subEnd();
    }
    ui::toggle("No death effect", &c.noDeathEffect, "No explosion when you die.");
    ui::toggle("No respawn effect", &c.noSpawnEffect, "No circle effect when you come back.");

    ui::section("Clicking");
    ui::toggle("Jump hack (jump in the air)", &c.jumpHack, "Lets you jump again while flying through the air.");
    ui::toggle("Auto clicker", &c.autoclicker);
    if (ui::subBegin("##acsub", c.autoclicker)) {
        ui::sliderInt("Hold for (ticks)", &c.acHold, 1, 60);
        ui::sliderInt("Let go for (ticks)", &c.acRelease, 1, 60);
        ui::toggle("Also click for player 2", &c.acP2);
        ui::subEnd();
    }

    ui::section("Other");
    ui::toggle("Don't pause when I click away", &c.noUnfocusPause, "The game keeps going when the window loses focus.");
    ui::toggle("No \"New best\" popup", &c.noNewBest);
}

// ---------------------------------------------------------------------------
//  Tab: Visual
// ---------------------------------------------------------------------------
void tabVisual() {
    auto& c = cfg();
    float s = ui::sc();
    ui::section("Sketch Vision");
    ui::toggle("Sketch Vision", &c.vision,
               "Makes the whole game look hand-drawn in a notebook: pencil lines, colored pencil and lined paper. "
               "Only changes the look.");
    if (ui::subBegin("##visionsub", c.vision)) {
        // several rows, one setting: Pencil / Pen / Crayon, then the special looks
        if (c.visionStyle == kRiftStyle && !unlock::rift()) c.visionStyle = 0;  // Rift needs its code
        int before = c.visionStyle;
        static char const* const styles[] = {"Pencil", "Pen", "Crayon"};
        ui::segmented("##vstyle", &c.visionStyle, styles, 3);
        static char const* const special[] = {"Static", "Metallic", "Hell", "Ray"};
        int sp = c.visionStyle - 3;
        if (ui::segmented("##vstyle2", &sp, special, 4)) c.visionStyle = sp + 3;
        static char const* const art[] = {"Chalkboard", "Neon", "Watercolor", "Pixel"};
        int ap = c.visionStyle - 7;
        if (ui::segmented("##vstyle3", &ap, art, 4)) c.visionStyle = ap + 7;
        static char const* const wild[] = {"Manga", "Glitch", "Underwater", "Matrix"};
        int wp = c.visionStyle - 11;
        if (ui::segmented("##vstyle4", &wp, wild, 4)) c.visionStyle = wp + 11;
        // the secret one
        if (unlock::rift()) {
            static char const* const rift[] = {"Dimension Rift"};
            int rp = c.visionStyle - kRiftStyle;
            if (ui::segmented("##vstyle5", &rp, rift, 1)) c.visionStyle = kRiftStyle;
        } else if (ui::button(g_riftPanel ? "Dimension Rift (locked) - hide##riftbtn" : "Dimension Rift (locked) - get it##riftbtn",
                              v2(-1.f, 0), true)) {
            g_riftPanel = !g_riftPanel;
        }
        if (!unlock::rift() && g_riftPanel) {
            ui::note("Dimension Rift: the level shatters into floating pieces over a glowing cosmic void, with "
                     "energy crackling through the cracks. You can't buy it or find it - you have to ask for it.");
            ui::note("Open a ticket in #support on the sketch Discord and ask for a Dimension Rift code. "
                     "You get your own 8-number code. It works for one person only.");
            if (ui::button("Open the sketch Discord##riftdisc", v2(-1.f, 0))) unlock::openDiscord();
            ui::inputText("Code##riftcode", g_riftInput, sizeof(g_riftInput), "your 8-number code");
            if (ui::button(unlock::riftBusy() ? "Checking...##riftgo" : "Unlock##riftgo", v2(-1.f, 0)) && !unlock::riftBusy())
                unlock::redeemRift(g_riftInput);
            if (unlock::riftStatusLevel() >= 0) ui::status(unlock::riftStatusLevel(), unlock::riftStatusText().c_str(), "");
            ui::note("Keep your code to yourself. Whoever shares it with others will face consequences.");
            ui::note("Moderators and Creators get it automatically: connect Discord in the Account tab.");
        }
        if (c.visionStyle == kRayStyle && before != kRayStyle) {  // picked Ray: warn first
            g_rayWarn = true;
            g_rayBefore = before;
        }
        static char const* const styleNotes[] = {
            "Pencil: soft gray lines and colored-pencil colors.",
            "Pen: clean dark ink lines, like a comic.",
            "Crayon: thick waxy lines and bright streaky colors.",
            "Static: an old black-and-white TV, with fuzz, scanlines and flicker.",
            "Metallic: everything stamped into shiny brushed steel.",
            "Hell: burnt ground, lines glowing like hot coals, embers and heat shimmer.",
            "Ray: the real game with RTX-style ray tracing: light rays, soft shadows, shiny reflections and bounce light. Very heavy on your PC!",
            "Chalkboard: colored chalk on a green board, smudges and all, in a wooden frame.",
            "Neon: glowing neon tubes in the level's own colors, on plain black.",
            "Watercolor: wet paint that bleeds past the lines, on white art paper.",
            "Pixel: chunky retro pixels in the level's own colors.",
            "Manga: black and white with halftone dots, a comic panel border, and speed lines every time you click.",
            "Glitch: a broken screen, all the time: torn rows, split colors and blocky junk.",
            "Underwater: tropical water with dancing light ripples, sun beams and a wavy screen.",
            "Matrix: the whole level made of glowing green code, with code raining down.",
            "Dimension Rift: the level shatters into floating pieces over a glowing cosmic void. Very rare!",
        };
        ui::note(styleNotes[util::clamp(c.visionStyle, 0, 15)]);
        ui::toggle("Wiggly lines", &c.visionWiggle, "The lines wiggle a little, 12 times a second, like a cartoon.");
        ui::toggle("Beat drawing", &c.beatDraw,
                   "Sketch Vision listens to the level's music: on every beat the lines get redrawn, thicker and "
                   "wobblier, then calm down. Works best with songs that have a strong beat.");
        if (ui::subBegin("##beatsub", c.beatDraw)) {
            ui::sliderFloat("Beat strength", &c.beatStrength, 0.2f, 2.f, "%.1fx");
            float p = util::clamp(beat::pulse(), 0.f, 1.f);
            char b[64];
            std::snprintf(b, sizeof(b), "%s  %s", beat::listening() ? "Listening" : "Not listening yet",
                          p > 0.5f ? "- BEAT!" : (p > 0.15f ? "- beat" : ""));
            ui::note(b);
            ui::subEnd();
        }
        ui::toggle("Draw my icon in this style too", &c.visionIcon,
                   "Your icon gets painted / sketched like the rest of the level (no dark outline). Off = your icon stays clear.");
        ui::note("Busy parts of a level keep only their main lines so they stay easy to read. Your icon gets a dark "
                 "outline, and hit borders stay sharp. Die = chalk dust + eraser, win = gold star. Videos and screenshots look hand-drawn too.");
        if (vision::failed()) {
            std::string m = "Sketch Vision can't run on this PC: " + vision::error();
            ui::note(m.c_str());
        }
        ui::subEnd();
    }
    ui::keybind("Sketch Vision on/off key", &c.visionKey);

    ui::section("Hitboxes");
    ui::toggle("Show hitboxes", &c.hitboxes, "Shows the invisible boxes the game uses to check if you hit something.");
    ui::toggle("Show hitboxes when I die", &c.hitboxOnDeath);
    ui::toggle("Only my hitbox", &c.hbOnlyPlayer, "Hides all the other boxes. Just you.");
    ui::toggle("Highlight my own hitbox", &c.playerBox);
    ui::toggle("Hitbox trail", &c.hitboxTrail, "Leaves a trail of your hitbox behind you.");
    if (ui::subBegin("##trailsub", c.hitboxTrail)) {
        ui::sliderInt("Trail length", &c.trailLen, 5, 400);
        ui::subEnd();
    }
    ui::toggle("Custom hitbox colors", &c.hbCustom, "Pick your own colors and line thickness for the hitboxes.");
    if (ui::subBegin("##customhb", c.hbCustom)) {
        ui::sliderFloat("Line thickness##hbw", &c.borderWidth, 0.1f, 3.f, "%.2f");
        ui::toggle("Rainbow lines##hbr", &c.hbRainbow, "The lines slowly change color.");
        ui::toggle("Fill the boxes", &c.hbFill);
        if (ui::subBegin("##fillsub", c.hbFill)) {
            ui::sliderFloat("Fill see-through", &c.hbFillAlpha, 0.f, 1.f, "%.2f");
            ui::subEnd();
        }
        ui::colorEdit("Spikes & saws (kill you)##hb1", &c.hbHazard);
        ui::colorEdit("Blocks (solid)##hb2", &c.hbSolid);
        ui::colorEdit("Orbs, pads, portals##hb3", &c.hbSpecial);
        ui::colorEdit("Everything else##hb4", &c.hbOther);
        ui::colorEdit("Player##hb5", &c.hbPlayer);
        ui::subEnd();
    }

    ui::section("Hit borders");
    if (ui::toggle("Hit borders", &c.hitBorders,
                   "Your player becomes a small dot, and every spike, saw and block grows by your size.\n"
                   "The dot crashes exactly when it touches a red border, so tight gaps are easy to see.\n"
                   "Turning this on hides the normal hitboxes (you can turn them back on).") &&
        c.hitBorders)
        c.hitboxes = false;
    if (ui::subBegin("##bordersub", c.hitBorders)) {
        ui::toggle("Path line", &c.hbPath, "A line that shows where the dot went.");
        if (ui::subBegin("##pathsub", c.hbPath)) {
            ui::sliderInt("Path length", &c.hbPathLen, 60, 4000, "How long the line is (240 = 1 second).");
            ui::subEnd();
        }
        ui::toggle("Show where I clicked", &c.hbClicks, "Little rings on the path where you clicked.");
        ui::toggle("Blocks too (blue)", &c.hbSolids);
        ui::toggle("Orbs, pads & portals too (green)", &c.hbSpecials);
        ui::sliderFloat("Line thickness", &c.borderWidth, 0.1f, 3.f, "%.2f");
        ui::sliderFloat("Fill strength", &c.hbBorderFill, 0.f, 1.f, "%.2f", "0 = only outlines, 1 = solid colors.");
        ui::toggle("Rainbow borders", &c.hbRainbow, "The borders slowly change color.");
        if (!c.hbRainbow) {
            ui::colorEdit("Spikes & saws", &c.hbHazard);
            ui::colorEdit("Blocks", &c.hbSolid);
            ui::colorEdit("Orbs, pads, portals", &c.hbSpecial);
        }
        ui::colorEdit("Player dot & path", &c.hbPlayer);
        if (hacks::playLayer()) {
            char info[96];
            std::snprintf(info, sizeof(info), "Shapes on screen: %d%s", visuals::borderShapes(),
                          visuals::bordersBackup() ? " (found with the backup search)" : "");
            ui::note(info);
        }
        ui::subEnd();
    }
    ui::keybind("Hit borders on/off key", &c.hitBordersKey);

    ui::section("Markers");
    ui::toggle("Death markers", &c.deathMarkers, "Draws an X everywhere you died (or got hit with noclip).");
    ui::toggle("Click markers", &c.clickMarkers, "Draws a dot everywhere you clicked.");
    if (ui::subBegin("##marksub", c.deathMarkers || c.clickMarkers)) {
        if (ui::button("Clear all markers##clrmarks", v2(-1.f, 0))) {
            visuals::clearDeathMarkers();
            overlay::toast("Markers cleared", overlay::Info);
        }
        ui::note("Markers also go away when you leave the level.");
        ui::subEnd();
    }

    ui::section("Level look");
    ui::toggle("No ghost trail", &c.noGhostTrail, "The see-through copies some levels make behind your icon don't show.");
    ui::toggle("No particles in levels", &c.noParticles, "Hides particles while you play. Easier to see, and less work for slower PCs.");
    ui::sliderFloat("Orb size", &c.orbScale, 0.25f, 3.f, "%.2fx", "Makes jump orbs bigger or smaller. Anything but 1.00x counts as a hack.");
    if (std::fabs(c.orbScale - 1.f) > 0.001f) ui::note("Orb size isn't 1.00x, so it counts as a hack (cheat indicator + safe mode). Takes effect when you open a level.");

    ui::section("Player look");
    ui::toggle("Rainbow icon", &c.rainbow, "Turn off = colors come back next time you open a level.");
    if (ui::subBegin("##rainbowsub", c.rainbow)) {
        ui::sliderFloat("Rainbow speed", &c.rainbowSpeed, 0.05f, 3.f, "%.2f");
        ui::toggle("Rainbow trail too", &c.rainbowTrail);
        ui::subEnd();
    }
    ui::toggle("No wave trail", &c.noWaveTrail);
    ui::toggle("Solid wave trail", &c.solidWave, "Wave trail is not see-through.");
    ui::toggle("No player trail", &c.noTrail);
    ui::toggle("Hide player", &c.hidePlayer);

    ui::section("Level screen");
    ui::toggle("Hide attempt counter", &c.hideAttempts);
    ui::toggle("Hide percentage", &c.hidePercent);
    ui::toggle("Hide progress bar", &c.hideProgress);
    ui::toggle("Exact percentage", &c.accuratePercent, "Shows 54.37% instead of 54%.");
    if (ui::subBegin("##pctsub", c.accuratePercent)) {
        ui::sliderInt("Decimals", &c.percentDecimals, 0, 6);
        ui::subEnd();
    }
    (void)s;
}

// ---------------------------------------------------------------------------
//  Tab: Speed
// ---------------------------------------------------------------------------
void tabSpeed() {
    auto& c = cfg();
    float s = ui::sc();
    if (predictor::active()) ui::note("Speedhack and slow motion are paused while Pathfinder is thinking.");
    ui::section("Speedhack");
    ui::toggle("Speedhack", &c.speedhack, "Makes the whole game faster or slower.");
    if (ui::subBegin("##speedsub", c.speedhack)) {
        ui::sliderFloat("Speed", &c.speed, 0.1f, 4.f, "%.2fx");
        static float const presets[] = {0.25f, 0.5f, 0.75f, 1.f, 1.5f, 2.f, 3.f};
        static char const* const names[] = {"0.25x", "0.5x", "0.75x", "1x", "1.5x", "2x", "3x"};
        float gap = ImGui::GetStyle().ItemSpacing.x;
        float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap * 6.f) / 7.f;
        for (int i = 0; i < 7; i++) {
            if (i) ImGui::SameLine();
            ImGui::PushID(i);
            if (ui::button(names[i], v2(bw, 0), std::fabs(c.speed - presets[i]) < 0.001f)) c.speed = presets[i];
            ImGui::PopID();
        }
        ui::toggle("Change music speed too", &c.speedAudio);
        ui::toggle("Only inside levels", &c.speedOnlyInLevel);
        ui::keybind("Speedhack on/off key", &c.speedKey);
        ui::subEnd();
    }

    ui::section("Slow motion");
    ui::toggle("Hold a key for slow motion", &c.slowmo, "While you hold the key the game slows down. Let go = normal.");
    if (ui::subBegin("##slowsub", c.slowmo)) {
        ui::keybind("Slow motion key", &c.slowmoKey);
        ui::sliderFloat("Slow speed", &c.slowmoSpeed, 0.05f, 0.95f, "%.2fx");
        ui::subEnd();
    }

    ui::section("Frames");
    ui::toggle("FPS unlock", &c.fpsBypass, "Lets the game run at more FPS. Turn off V-Sync in GD settings for this.");
    if (ui::subBegin("##fpssub", c.fpsBypass)) {
        ui::sliderFloat("Target FPS", &c.fpsValue, 30.f, 1000.f, "%.0f");
        ui::subEnd();
    }
    ui::toggle("Lock delta (smooth physics)", &c.lockDelta,
               "Every frame moves the game by exactly the same time. Helps bots and videos stay smooth.");
}

// ---------------------------------------------------------------------------
//  Tab: Render (video maker)
// ---------------------------------------------------------------------------
void ffmpegReport(render::Report const& r) {
    ui::status(r.ffmpegFound ? 2 : 0, "FFmpeg (needed for this renderer!)",
               r.ffmpegFound ? r.ffmpegPath.c_str() : "Not found. You need to install it - steps below.");
    if (r.ffmpegFound && !r.version.empty()) ui::status(2, "FFmpeg version", r.version.c_str());
    if (r.ffmpegFound) {
        for (int i = 0; i < render::kEncCount; i++) {
            bool cpu = (i == 0 || i == 4);
            ui::status(r.enc[i] ? 2 : (cpu ? 0 : 1), render::kEncLabels[i],
                       r.enc[i] ? "works on this PC" : (cpu ? "missing - get a full FFmpeg build" : "not available (optional)"));
        }
    }
}

void builtinReport(render::Report const& r) {
    ui::status(r.builtinOk ? 2 : 0, "Windows video encoder (built in)",
               r.builtinOk ? "ready - nothing to install" : "not found. Use the FFmpeg renderer instead.");
    ui::status(r.builtinGpu ? 2 : 1, "Graphics card encoding",
               r.builtinGpu ? "yes - extra fast" : "no - your CPU will do it (still works)");
}

// Video quality: either a simple quality setting or an exact bitrate.
void bitrateRows(bool ffmpeg) {
    auto& c = cfg();
    static char const* const modes[] = {"Quality", "Bitrate"};
    ui::segmented("##ratemode", &c.rRateMode, modes, 2);
    if (c.rRateMode == 0) {
        if (ffmpeg) {
            ui::sliderInt("Quality (lower = better)", &c.rQuality, 0, 51, "18 looks great. 0 = perfect but huge files.");
        } else {
            static char const* const q[] = {"Low", "Medium", "High"};
            ui::combo("Quality##bq", &c.rBQuality, q, 3, "Higher = nicer video, bigger file.");
        }
        return;
    }
    ui::sliderFloat("Bitrate", &c.rBitrate, 1.f, 1000.f, "%.1f Mbps",
                    "How much data each second of video gets. More = sharper video and a bigger file.\n"
                    "1080p 60 FPS: 8-12 is good, 20-40 is great. YouTube likes 12+.\n"
                    "4K: 50-100. 8K or 240+ FPS: 200-500. 1000 = almost perfect (giant files).");
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    static float const presets[] = {6.f, 12.f, 25.f, 50.f, 100.f, 200.f, 350.f, 500.f, 1000.f};
    static char const* const names[] = {"6 Mbps",   "12 Mbps",  "25 Mbps",  "50 Mbps",  "100 Mbps",
                                        "200 Mbps", "350 Mbps", "500 Mbps", "1000 Mbps"};
    float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap * 2.f) / 3.f;
    for (int i = 0; i < 9; i++) {
        if (i % 3) ImGui::SameLine();
        ImGui::PushID(i + 900);
        if (ui::button(names[i], v2(bw, 0), std::fabs(c.rBitrate - presets[i]) < 0.05f)) c.rBitrate = presets[i];
        ImGui::PopID();
    }
    char b[160];
    std::snprintf(b, sizeof(b), "About %.0f MB for each minute of video.%s", static_cast<double>(c.rBitrate) * 7.5,
                  (!ffmpeg && c.rBitrate > 300.f) ? "\nThe built-in renderer stops at 300 Mbps." : "");
    ui::note(b);
}

// Instant replay: records in the background, the clip key saves the last bit as a video
void instantReplay() {
    auto& c = cfg();
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    ui::section("Instant replay");
    ui::toggle("Record in the background", &c.clipOn,
               "sketch keeps recording the game. Press the clip key to save the last bit as a video. Great for "
               "completions: no OBS needed, and it's light on slower PCs.");
    if (ui::subBegin("##clipsub", c.clipOn)) {
        ui::keybind("Clip key (save the last bit)", &c.clipKey);
        static char const* const keep[] = {"30 sec", "1 min", "2 min", "5 min"};
        ui::segmented("##clipkeep", &c.clipKeep, keep, 4);
        static char const* const res[] = {"480p", "720p", "1080p"};
        ui::segmented("##clipres", &c.clipRes, res, 3);
        static char const* const fps[] = {"30 FPS", "60 FPS"};
        ui::segmented("##clipfps", &c.clipFps, fps, 2);
        if (c.lightMode && (c.clipRes > 1 || c.clipFps > 0)) ui::note("Light mode is on, so clips stay at 720p, 30 FPS.");
        ui::toggle("Game sound", &c.clipGame, "The music, sound effects and click sounds.");
        if (c.clipGame) ui::sliderFloat("Game volume", &c.clipGameVol, 0.f, 2.f, "%.1fx");
        ui::toggle("Microphone", &c.clipMic, "Records your mic too (your default Windows microphone), so your clicks can be heard.");
        if (c.clipMic) ui::sliderFloat("Mic volume", &c.clipMicVol, 0.f, 3.f, "%.1fx");
        std::string st = clips::status();
        ui::status(clips::recording() ? 2 : (c.clipOn ? 1 : 0), st.c_str(), "");
        if (ui::button("Open clips folder##clipdir", v2((ImGui::GetContentRegionAvail().x - gap) / 2.f, 0))) {
            std::error_code ec;
            std::filesystem::create_directories(util::u8path(clips::folder()), ec);
            render::openFolder(clips::folder());
        }
        ImGui::SameLine();
        if (ui::button("Save a clip now##clipnow", v2(-1.f, 0), true)) clips::save();
        ui::note("Clips are the real game in real time (with Sketch Vision if it's on, without the sketch menu). "
                 "If a hack like noclip is on, the clip gets a red \"CHEATS ON\" stamp.");
        ui::subEnd();
    }
    (void)s;
}

void tabRender() {
    auto& c = cfg();
    float s = ui::sc();
    auto r = render::report();
    if (!g_autoChecked) {
        g_autoChecked = true;
        render::runCheck();
    }
    instantReplay();
    bool ffm = (c.rEngine == render::FFmpeg);

    ui::section("Pick a renderer");
    static char const* const engines[] = {"FFmpeg  (best)", "Built-in  (fast)"};
    if (render::active()) {
        ui::note("Stop the video first to switch renderer.");
    } else {
        ui::segmented("##engine", &c.rEngine, engines, 2);
    }
    ui::note(ffm ? "FFmpeg: best quality, any size up to 8K, up to 1000 FPS, and it adds the level's music. "
                   "You must install FFmpeg (free). The game looks slow while it renders - that's normal, "
                   "the video comes out perfectly smooth."
                 : "Built-in: uses Windows' own video maker, so there is nothing to install, and it records "
                   "while you play at normal speed. But it's worse: lower quality, no music, and the video is "
                   "the size of your game window.");

    ui::section("Setup report (what you need)");
    if (r.checking || !r.checked) {
        ui::note("Checking your PC...");
    } else {
        if (ffm) ffmpegReport(r);
        else builtinReport(r);
        ui::status(r.outputOk ? 2 : 0, "Output folder", r.outputDir.c_str());
        if (ffm) {
            if (auto pl = hacks::playLayer()) {
                std::string song = render::songPath(pl);
                ui::status(song.empty() ? 1 : 2, "This level's song",
                           song.empty() ? "not found - the video will be silent (optional)" : song.c_str());
            } else {
                ui::status(1, "Level song", "open a level to check it");
            }
        }
    }
    float gap = ImGui::GetStyle().ItemSpacing.x;
    if (ffm) {
        float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap * 2.f) / 3.f;
        if (ui::button("Check again##rcheck", v2(bw, 0))) render::runCheck();
        ImGui::SameLine();
        if (ui::button("Open mod folder##rmod", v2(bw, 0))) render::openFolder(render::saveDirStr());
        ImGui::SameLine();
        if (ui::button("Get FFmpeg##rget", v2(bw, 0))) render::openUrl("https://ffmpeg.org/download.html#build-windows");

        if (r.checked && !r.ffmpegFound) {
            ui::note("How to install FFmpeg (it's free):\n"
                     "1. Press \"Get FFmpeg\". Pick a Windows build (gyan.dev or BtbN).\n"
                     "2. Download the \"essentials\" .zip and unzip it.\n"
                     "3. Press \"Open mod folder\" and copy bin\\ffmpeg.exe into it.\n"
                     "   (Or paste the full path to ffmpeg.exe in the box below.)\n"
                     "4. Press \"Check again\". The red X should turn into a green tick.\n"
                     "No time for that? Pick the Built-in renderer above.");
        }
        ui::inputText("FFmpeg path (optional)", c.ffmpegPath, sizeof(c.ffmpegPath), "auto-detect");
    } else {
        if (ui::button("Check again##rcheck2", v2(-1.f, 0))) render::runCheck();
    }

    ui::section("Video");
    if (ffm) {
        // the list is in size order; the saved number keeps "Custom" at 4 so old settings still work
        static char const* const res[] = {"1280 x 720 (720p)",  "1920 x 1080 (1080p)", "2560 x 1440 (1440p)",
                                          "3840 x 2160 (4K)",   "5120 x 2880 (5K)",    "7680 x 4320 (8K)",
                                          "Custom"};
        static int const resId[] = {0, 1, 2, 3, 5, 6, 4};
        int shown = 1;
        for (int i = 0; i < 7; i++)
            if (resId[i] == c.rResIdx) shown = i;
        if (ui::combo("Size", &shown, res, 7, "Bigger = sharper, but slower to make and a bigger file."))
            c.rResIdx = resId[util::clamp(shown, 0, 6)];
        if (ui::subBegin("##ressub", c.rResIdx == 4)) {
            ui::sliderInt("Width", &c.rW, 256, 8192);
            ui::sliderInt("Height", &c.rH, 256, 8192);
            ui::subEnd();
        }
        if (c.rResIdx == 5 || c.rResIdx == 6 || (c.rResIdx == 4 && (c.rW > 3840 || c.rH > 2160)))
            ui::note("Huge video! It takes a lot longer to make. Graphics-card H.264 can't go this big, "
                     "so pick H.265 or a CPU encoder (it switches for you if you forget).");
        static char const* const fps[] = {"30 FPS",  "60 FPS",  "120 FPS", "144 FPS",
                                          "240 FPS", "360 FPS", "480 FPS", "Custom"};
        ui::combo("Frame rate", &c.rFpsIdx, fps, 8);
        if (ui::subBegin("##fpssub", c.rFpsIdx == 7)) {
            ui::sliderInt("FPS", &c.rFpsCustom, 10, 1000);
            ui::subEnd();
        }
        int vf = render::fpsFor(c.rFpsIdx);
        if (vf > 240)
            ui::note("GD moves 240 times a second, so above 240 FPS some frames are copies of the last one. "
                     "It works, but it won't look smoother than 240.");

        std::vector<std::string> encLabels;
        std::vector<char const*> encPtrs;
        for (int i = 0; i < render::kEncCount; i++) {
            std::string l = render::kEncLabels[i];
            if (r.checked && !r.enc[i]) l += "  (not on this PC)";
            encLabels.push_back(l);
        }
        for (auto const& l : encLabels) encPtrs.push_back(l.c_str());
        ui::combo("Encoder", &c.rEncIdx, encPtrs.data(), render::kEncCount, "GPU encoders are much faster if you have one.");
        bitrateRows(true);
        if (c.rEncIdx == 0 || c.rEncIdx == 4) {
            static char const* const pre[] = {"ultrafast", "superfast", "veryfast", "faster", "fast", "medium", "slow"};
            ui::combo("CPU speed", &c.rPresetIdx, pre, 7, "Faster = quicker render, slightly bigger file.");
        }
        ui::inputText("Extra FFmpeg options", c.rExtra, sizeof(c.rExtra), "for experts");
    } else {
        auto px = CCDirector::sharedDirector()->getWinSizeInPixels();
        char sz[96];
        std::snprintf(sz, sizeof(sz), "Size: same as your game window (%d x %d)",
                      static_cast<int>(px.width) & ~1, static_cast<int>(px.height) & ~1);
        ui::note(sz);
        bitrateRows(false);
        static char const* const bf[] = {"30 FPS", "60 FPS", "120 FPS", "144 FPS", "240 FPS"};
        ui::combo("Frame rate##bfps", &c.rBFpsIdx, bf, 5,
                  "120+ FPS needs a newer PC. If the video fails, pick a lower one.");
        ui::toggle("Real-time (no slow-down)", &c.rBRealtime,
                   "ON: records while you play at normal speed (fastest).\n"
                   "OFF: slows the game down so no frame is missed (smoother).");
    }

    ui::section("Sound & timing");
    if (ffm) {
        ui::toggle("Add sound", &c.rMusic);
        if (ui::subBegin("##musicsub", c.rMusic)) {
            static char const* const modes[] = {"Song file", "Record the game"};
            ui::segmented("##audiomode", &c.rAudioMode, modes, 2);
            if (c.rAudioMode == 0) {
                ui::note("Adds the level's song file. NONG songs (from the Jukebox mod) work too. Fast.");
                ui::sliderFloat("Music start (seconds)", &c.rMusicOffset, -5.f, 60.f, "%.2f s",
                                "Skip into the song. Negative = song starts later.");
            } else {
                ui::note("After the video is made, the macro plays the level once more at normal speed while "
                         "sketch records everything you'd hear: music, NONG songs, sound effects and clicks. "
                         "Then it puts that sound into the video.\n"
                         "Needs a macro playing (Bot tab). Don't touch anything while it records, and keep "
                         "your game volume up.");
                ui::sliderFloat("Sound timing", &c.rRecDelay, -0.5f, 0.5f, "%.2f s",
                                "If the sound is a little early or late in the video, nudge it here.\n"
                                "Bigger = sound comes earlier.");
            }
            ui::subEnd();
        }
    } else {
        ui::note("The built-in renderer makes silent videos. Want music? Use FFmpeg.");
    }
    ui::sliderFloat("Keep recording after win", &c.rEndPad, 0.f, 10.f, "%.1f s");
    ui::toggle("Restart the level when I press Start", &c.rRestart, "Closes the pause menu too, if it's open.");
    ui::toggle("Close this menu when the video starts", &c.rCloseMenu);
    ui::inputText("Save videos to", c.renderDir, sizeof(c.renderDir), "mod folder / renders");

    ui::spacing(4);
    bool on = render::active();
    float bh = ui::rowH() * 1.4f;
    if (render::audioPassActive()) {
        char pb[128];
        std::snprintf(pb, sizeof(pb), "Recording the sound... %.0f s. The level is playing once more - don't touch anything!",
                      render::audioPassSeconds());
        ui::note(pb);
        if (ui::button("Stop recording sound (use the song file)##rpass", v2(-1.f, bh))) render::cancelAudioPass();
    } else if (!on) {
        char const* lbl = ffm ? "Start video (FFmpeg)##rstart" : "Start video (built-in)##rstart";
        if (ui::button(lbl, v2(-1.f, bh), true)) render::start(hacks::playLayer(), c.rRestart);
    } else {
        if (ui::button("Stop & save video##rstop", v2(-1.f, bh), true)) render::stop(true);
        char b[160];
        double vs = render::videoSeconds();
        std::snprintf(b, sizeof(b), "%d frames  -  %.1f s of video  -  running %.0f s", render::frames(), vs, render::elapsed());
        ui::note(b);
    }
    if (ui::button("Open videos folder##rvids", v2(-1.f, 0))) render::openFolder(render::outputDir());
    ui::note("Tip: record or load a macro in the Bot tab and turn on \"Make a video while playing\" to get a perfect showcase.");
    ui::note("Labels and this menu are NOT in the video - only the game is.");
}

// ---------------------------------------------------------------------------
//  Tab: Labels
// ---------------------------------------------------------------------------
void tabLabels() {
    auto& c = cfg();
    ui::section("Show on screen");
    ui::toggle("Cheat indicator (dot)", &c.lblCheat, "Green = legit, yellow = cheats but safe mode, red = cheats.");
    ui::toggle("FPS", &c.lblFps);
    ui::toggle("Clicks per second", &c.lblCps);
    ui::toggle("Noclip accuracy", &c.lblNoclipAcc);
    ui::toggle("Noclip deaths", &c.lblNoclipDeaths);
    ui::toggle("Level name", &c.lblLevel);
    ui::toggle("Attempts (this session)", &c.lblAttempts);
    ui::toggle("Deaths (this session)", &c.lblDeaths);
    ui::toggle("Best run (this session)", &c.lblBest);
    ui::toggle("Attempt time", &c.lblTime);
    ui::toggle("Time played (this session)", &c.lblSession);
    ui::toggle("Jumps", &c.lblJumps);
    ui::toggle("Clock", &c.lblClock);
    ui::toggle("Speedhack speed", &c.lblSpeed);
    ui::toggle("Bot status", &c.lblBot);
    ui::toggle("Player position (debug)", &c.lblPlayer);

    ui::section("Fun extras");
    ui::toggle("FPS graph", &c.fpsGraph, "A little line that shows if the game stutters.");
    ui::toggle("Input display", &c.inputDisplay, "Shows when the jump button is held (great for videos).");
    if (ui::subBegin("##inputsub", c.inputDisplay)) {
        ui::sliderFloat("Input display size", &c.inputScale, 0.5f, 2.5f, "%.2fx");
        ui::subEnd();
    }

    ui::section("Where & how");
    static char const* const corners[] = {"Top left", "Top right", "Bottom left", "Bottom right"};
    ui::segmented("##corner", &c.lblCorner, corners, 4);
    ui::sliderFloat("Label size", &c.lblScale, 0.5f, 2.5f, "%.2fx");
    ui::sliderFloat("Label see-through", &c.lblAlpha, 0.1f, 1.f, "%.2f");
}

// ---------------------------------------------------------------------------
//  Tab: Extra
// ---------------------------------------------------------------------------
void tabExtra() {
    auto& c = cfg();
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    ui::section("Game");
    ui::toggle("No screen fade", &c.noTransition, "Menus switch instantly.");
    ui::toggle("Unlock all icons & colors", &c.unlockAll, "Lets you pick any icon or color in the garage.");
    ui::toggle("Mute when I click away", &c.muteUnfocused, "The game goes quiet when it's not the window you're using.");

    ui::section("Songs");
    ui::toggle("Auto song download", &c.autoSong, "Opening a level downloads its song if you don't have it yet.");
    ui::toggle("Delete songs after playing", &c.deleteSongs,
               "Leaving a level deletes its downloaded song, to save space. Only GD's own song files, never your NONGs.");

    ui::section("Click Between Frames");
    if (tweaks::cbfInstalled()) {
        ui::note("Click Between Frames (CBF) is installed. Turn it (or Click on Steps) on and off in its settings.");
        if (ui::button("Open CBF settings##cbf", v2(-1.f, 0), true)) tweaks::openCbfSettings();
    } else {
        ui::note("CBF makes your clicks land between frames (more precise at 60 FPS). It's a separate mod: get it, then turn it on and off from here.");
        if (ui::button("Get Click Between Frames##cbfget", v2(-1.f, 0))) tweaks::getCbf();
    }

    ui::section("Performance");
    bool light = c.lightMode;
    if (ui::toggle("Light mode (slower PCs)", &light,
                   "Sketch Vision draws a bit smaller (much less work for the graphics chip), the heavy menu effects turn off, "
                   "and clips stay at 720p, 30 FPS."))
        clips::setLight(light);
    if (c.lightMode) ui::note("Light mode is on. Turn it off if your PC is fast and you want the sharpest Sketch Vision.");
    ui::toggle("Performance boost", &c.perfBoost,
               "The game gets your PC's attention first (above other programs) and Windows' timer ticks faster, for smoother frames.");
    if (ui::button("Free up memory##freemem", v2(-1.f, 0))) tweaks::freeMemory();
    ui::note("Free up memory drops the pictures the game isn't using right now. Handy on PCs with 4 GB.");

    ui::section("Texture pack");
    {
        static std::vector<std::string> packs;
        static bool scanned = false;
        if (!scanned) {
            packs = tweaks::texturePacks();
            scanned = true;
        }
        std::vector<char const*> names = {"None (normal look)"};
        int cur = 0;
        for (size_t i = 0; i < packs.size(); i++) {
            names.push_back(packs[i].c_str());
            if (packs[i] == c.texturePack) cur = static_cast<int>(i) + 1;
        }
        int pick = cur;
        if (ui::combo("Pack", &pick, names.data(), static_cast<int>(names.size()), "Put texture pack folders in sketch's \"texture packs\" folder.") && pick != cur) {
            std::snprintf(c.texturePack, sizeof(c.texturePack), "%s", pick == 0 ? "" : packs[static_cast<size_t>(pick - 1)].c_str());
            saveConfig();
            overlay::toast("Restart the game to switch texture packs.", overlay::Info);
        }
        float bw3 = (ImGui::GetContentRegionAvail().x - gap) / 2.f;
        if (ui::button("Open packs folder##packdir", v2(bw3, 0))) render::openFolder(tweaks::texturePackFolder());
        ImGui::SameLine();
        if (ui::button("Restart to apply##packrestart", v2(-1.f, 0))) tweaks::restartGame();
        if (ui::button("Look for new packs##packscan", v2(-1.f, 0))) scanned = false;
        ui::note("A pack is a folder of the game's pictures (like GJ_GameSheet03-uhd.png). Any pack made for Texture Loader works.");
    }

    ui::section("Get better: practice path");
    ui::note("Famous levels from easy demon to extreme demon, in order. Beat one, then try the next! Click one to search for it.");
    {
        char const* lastTier = "";
        int idx = 0;
        for (auto const& lv : tweaks::practicePath()) {
            if (std::strcmp(lastTier, lv.tier) != 0) {
                ImGui::PushStyleColor(ImGuiCol_Text, theme::vec(theme::live().textDim));
                ImGui::TextUnformatted(lv.tier);
                ImGui::PopStyleColor();
                lastTier = lv.tier;
            }
            char lbl[96];
            std::snprintf(lbl, sizeof(lbl), "%s##path%d", lv.name, idx++);
            if (ui::button(lbl, v2(-1.f, 0)) && !tweaks::openLevelSearch(lv.name))
                overlay::toast("Leave the level first, then click it again.", overlay::Info);
        }
    }

    ui::section("Screenshots");
    ui::keybind("Screenshot key", &c.screenshotKey);
    float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap) / 2.f;
    if (ui::button("Take one now##shotnow", v2(bw, 0))) {
        std::string path;
        if (render::screenshot(path)) overlay::toast("Screenshot saved", overlay::Good);
        else overlay::toast("Couldn't take a screenshot here.", overlay::Bad);
    }
    ImGui::SameLine();
    if (ui::button("Open screenshots##shotdir", v2(bw, 0))) {
        std::string dir = render::saveDirStr() + "\\screenshots";
        std::error_code ec;
        std::filesystem::create_directories(util::u8path(dir), ec);
        render::openFolder(dir);
    }
    ui::note("Screenshots only show the game - not this menu.");

    ui::section("Photo mode");
    ui::note("Freezes the level so you can take a nice picture: the game's buttons and bars hide, you can zoom in "
             "and move around, pick any Sketch Vision look, and save a picture up to 4 times bigger than your screen.");
    ui::keybind("Photo mode key", &c.photoKey);
    static char const* const sizes[] = {"Screen size", "2x bigger", "4x bigger"};
    ui::segmented("##photosize", &c.photoScale, sizes, 3);
    if (ui::button(photo::active() ? "Leave photo mode##photogo" : "Start photo mode##photogo", v2(bw, 0))) photo::toggle();
    ImGui::SameLine();
    if (ui::button("Open photos##photodir", v2(bw, 0))) {
        std::error_code ec;
        std::filesystem::create_directories(util::u8path(photo::folder()), ec);
        render::openFolder(photo::folder());
    }
    ui::note("In photo mode: WASD / arrows or drag = move, mouse wheel or Q / E = zoom, Enter = save, H = hide the "
             "photo bar, R = reset, Esc = leave. You can only zoom into what was already on screen, so it can't be "
             "used to look ahead.");

    ui::section("Keys (in a level)");
    ui::keybind("Restart level", &c.restartKey);
    ui::keybind("Practice mode on/off", &c.practiceKey);

    ui::section("Menu");
    ui::keybind("Open / close menu", &c.menuKey);
    ui::note("You can also change it in Geode: Mods > sketch > Settings (the gear).");
    ui::toggle("Popup messages", &c.toasts);
    ui::toggle("Draw mouse cursor in levels", &c.softCursor, "GD hides the mouse in levels. This shows it while the menu is open.");

    ui::section("Settings file");
    if (ui::button("Save now##savenow", v2(bw, 0))) {
        saveConfig();
        overlay::toast("Settings saved", overlay::Good);
    }
    ImGui::SameLine();
    char const* resetLabel = g_resetClicks > 0 ? "Click again to reset!##reset" : "Reset everything##reset";
    if (ui::button(resetLabel, v2(bw, 0), g_resetClicks > 0)) {
        if (++g_resetClicks >= 2) {
            resetConfig();
            hacks::requestFontReload();
            g_resetClicks = 0;
            overlay::toast("Everything is back to default", overlay::Info);
        }
    }
    if (!ImGui::IsItemHovered() && g_resetClicks > 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) g_resetClicks = 0;
    ui::note("Settings save by themselves every few seconds and when you close the menu.");
}

// ---------------------------------------------------------------------------
//  Tab: Themes
// ---------------------------------------------------------------------------
bool themeCard(char const* idStr, char const* name, ThemeColors const& tc, bool selected, float w, float h, int index) {
    auto* dl = ImGui::GetWindowDrawList();
    auto const& L = theme::live();
    float s = ui::sc();
    float slide = 0.f;
    float en = ui::rowEnter(&slide);  // cards pop in one after another
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(idStr, v2(w, h));
    bool hov = ImGui::IsItemHovered();
    ImGuiID id = ImGui::GetID(idStr);
    float ha = ui::spring(id ^ 0xC0FFEEu, hov ? 1.f : 0.f, 240.f, 14.f);
    float sel = ui::spring(id ^ 0xBEEFu, selected ? 1.f : 0.f, 200.f, 12.f);
    float pop = util::clamp(en, 0.f, 1.3f);
    float k = 0.82f + 0.18f * pop;  // grows from 82% to 100% (bouncy)
    float lift = ha * 4.f * s;
    float r = cfg().rounding * s;
    ImVec2 ctr(p.x + w * 0.5f, p.y + h * 0.5f - lift);
    float hw = (w - 8.f * s) * 0.5f * k, hh = (h - 10.f * s) * 0.5f * k;
    ImVec2 a(ctr.x - hw, ctr.y - hh), b(ctr.x + hw, ctr.y + hh);
    float al = util::clamp(en * 1.6f, 0.f, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * al);

    dl->AddRectFilled(v2(a.x + 4.f * s, a.y + 5.f * s + lift * 0.6f), v2(b.x + 4.f * s, b.y + 5.f * s + lift * 0.6f),
                      theme::col(L.outline, 0.35f + 0.2f * util::clamp(ha, 0.f, 1.f)), r);
    dl->AddRectFilled(a, b, theme::col(L.field), r);

    // mini notebook preview in that theme's colors
    float px0 = a.x + 8.f * s, py0 = a.y + 8.f * s, px1 = b.x - 8.f * s, py1 = b.y - 24.f * s;
    float pw = px1 - px0, ph = py1 - py0;
    if (tc.glow) {
        for (int g = 3; g >= 1; g--)
            dl->AddRectFilled(v2(px0 + pw * 0.3f - g * 3.f * s, py0 - g * 3.f * s), v2(px1 + g * 3.f * s, py1 + g * 3.f * s),
                              theme::col(tc.accent, 0.07f), 6.f * s);
    }
    dl->AddRectFilled(v2(px0 + pw * 0.28f, py0 - 3.f * s), v2(px1 + 3.f * s, py1 + 4.f * s), theme::col(tc.blob), 8.f * s);
    for (int i = 0; i < 3; i++) {
        float ty = py0 + ph * 0.1f + static_cast<float>(i) * ph * 0.3f;
        ImVec2 t0(px0 + (i == 0 ? 0.f : 4.f * s), ty), t1(px0 + pw * 0.36f, ty + ph * 0.21f);
        dl->AddRectFilled(t0, t1, theme::col(i == 0 ? tc.tabActive : tc.tab), 2.f * s);
        dl->AddRect(t0, t1, theme::col(tc.outline), 2.f * s, 0, 1.4f * s);
    }
    ImVec2 q0(px0 + pw * 0.32f, py0), q1(px1, py1);
    dl->AddRectFilledMultiColor(q0, q1, theme::col(tc.panel), theme::col(tc.panel), theme::col(tc.panel2), theme::col(tc.panel2));
    ui::drawPattern(dl, q0, q1, tc, 0.45f * s, 0x7000u + static_cast<uint32_t>(index));
    dl->AddRect(q0, q1, theme::col(tc.glow ? tc.accent : tc.outline), 2.f * s, 0, 1.8f * s);
    for (int i = 0; i < 3; i++) {
        float ly = q0.y + (q1.y - q0.y) * (0.25f + static_cast<float>(i) * 0.25f);
        ui::squiggle(dl, v2(q0.x + 6.f * s, ly), (q1.x - q0.x) * 0.48f, theme::col(tc.text), 1.4f * s, 1.5f * s, static_cast<float>(i) * 1.3f);
        ImVec2 b0(q1.x - 15.f * s, ly - 4.5f * s), b1(q1.x - 6.f * s, ly + 4.5f * s);
        if (i != 1) dl->AddRectFilled(b0, b1, theme::col(tc.accent), 1.5f * s);
        dl->AddRect(b0, b1, theme::col(tc.outline), 1.5f * s, 0, 1.3f * s);
    }

    dl->PushClipRect(a, b, true);
    ui::text(dl, v2(a.x + 9.f * s, b.y - 21.f * s), theme::col(L.text), name);
    dl->PopClipRect();
    ui::sketchRect(dl, a, b, theme::col(theme::mix(L.outline, L.accent, util::clamp(sel, 0.f, 1.f))),
                   (cfg().outline + sel * 1.5f) * s * 0.85f, r, id);
    if (theme::locked(index)) {
        // padlock in the corner + a "FREE" tag
        ImVec2 lc(b.x - 13.f * s, a.y + 14.f * s);
        dl->AddCircleFilled(lc, 11.f * s, theme::col(L.field));
        dl->AddCircle(lc, 11.f * s, theme::col(L.outline), 0, 1.6f * s);
        dl->PathArcTo(v2(lc.x, lc.y - 1.5f * s), 3.4f * s, 3.14159f, 6.28318f, 10);
        dl->PathStroke(theme::col(L.text), 0, 1.8f * s);
        dl->AddRectFilled(v2(lc.x - 5.f * s, lc.y - 1.5f * s), v2(lc.x + 5.f * s, lc.y + 5.5f * s), theme::col(L.text), 1.5f * s);
        char const* price = "FREE";
        float tsz = ImGui::GetFontSize() * 0.85f;
        ImVec2 ts = ui::textSize(price, nullptr, tsz);
        ImVec2 p0(a.x + 6.f * s, a.y + 6.f * s), p1(p0.x + ts.x + 10.f * s, p0.y + ts.y + 4.f * s);
        dl->AddRectFilled(p0, p1, theme::col(L.accent), 6.f * s);
        dl->AddRect(p0, p1, theme::col(L.outline), 6.f * s, 0, 1.4f * s);
        ui::text(dl, v2(p0.x + 5.f * s, p0.y + 2.f * s), theme::col(L.accentText), price, nullptr, tsz);
        if (hov) ImGui::SetTooltip("%s", "Black Hole: free with the code from the sketch Discord. Click to try it or unlock it.");
    }
    if (sel > 0.01f) {
        float e = util::clamp(sel, 0.f, 1.3f);
        ImVec2 cc(b.x - 11.f * s, a.y + 11.f * s);
        dl->AddCircleFilled(cc, 9.f * s * e, theme::col(L.accent));
        dl->AddCircle(cc, 9.f * s * e, theme::col(L.outline), 0, 2.f * s);
        if (e > 0.5f) ui::checkMark(dl, cc, 9.f * s, theme::col(L.accentText), 2.f * s, util::clamp((e - 0.5f) * 2.f, 0.f, 1.f));
    }
    ImGui::PopStyleVar();
    return pressed;
}

// The Black Hole theme: try it, get the free code in the Discord, type it in.
bool g_bhPanel = false;
char g_bhKeyInput[96] = "";

void blackHolePanel() {
    auto& c = cfg();
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    ui::section("Black Hole theme");
    if (unlock::blackHole()) {
        ui::status(2, "Unlocked", "Enjoy your black hole!");
        if (ui::button("Use Black Hole##bhuse", v2(-1.f, 0), true)) c.themeIndex = theme::blackHoleIndex();
        return;
    }
    ui::note("A real black hole on your menu page: stars fall in and stretch like spaghetti, the glowing disk spins, "
             "light bends over the top, and every few seconds a comet gets eaten with a flash.");
    float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap) / 2.f;
    char tryLabel[64];
    if (unlock::previewing())
        std::snprintf(tryLabel, sizeof(tryLabel), "Test driving... %ds##bhtry", static_cast<int>(unlock::previewLeft() + 0.99f));
    else
        std::snprintf(tryLabel, sizeof(tryLabel), "Try it for 15 seconds##bhtry");
    if (ui::button(tryLabel, v2(bw, 0))) unlock::startPreview(15.f);
    ImGui::SameLine();
    if (ui::button("Join the Discord##bhdisc", v2(bw, 0), true)) unlock::openDiscord();
    ui::inputText("Code", g_bhKeyInput, sizeof(g_bhKeyInput), "the code from the sketch Discord");
    if (ui::button("Unlock##bhgo", v2(-1.f, 0))) unlock::check(g_bhKeyInput);
    if (unlock::statusLevel() >= 0) ui::status(unlock::statusLevel(), unlock::statusText().c_str(), "");
    ui::note("It's free! Join the sketch Discord, grab the Black Hole code there and type it in above.");
    ui::note("Keep the code to yourself. Whoever shares it with others will face consequences.");
    ui::note("Moderator or Creator in the sketch server? Connect Discord in the Account tab and it unlocks by itself.");
}

// ---------------------------------------------------------------------------
//  Account: make one / log in / switch, connect Discord (optional)
// ---------------------------------------------------------------------------
int g_accMode = 0;  // 0 log in, 1 create account, 2 forgot password
char g_accName[32] = "";
char g_accPass[72] = "";
char g_accPass2[72] = "";
char g_accCode[16] = "";
char g_accOld[72] = "";
char g_accNew[72] = "";
int g_confirmVersion = -1;

void wipe(char* buf, size_t n) { std::memset(buf, 0, n); }

void accountStatus() {
    if (account::statusLevel() >= 0) ui::status(account::statusLevel(), account::statusText().c_str(), "");
}

// the log in / create account / forgot password form (Account tab + the welcome window)
void accountForm(char const* idp) {
    static char const* const modes[] = {"Log in", "Create account", "Forgot password"};
    char id[64];
    std::snprintf(id, sizeof(id), "##accmode%s", idp);
    if (ui::segmented(id, &g_accMode, modes, 3)) account::clearStatus();
    bool busy = account::busy();
    char lbl[96];
    if (g_accMode == 0) {
        std::snprintf(lbl, sizeof(lbl), "Name##an%s", idp);
        ui::inputText(lbl, g_accName, sizeof(g_accName), "your account name");
        std::snprintf(lbl, sizeof(lbl), "Password##ap%s", idp);
        bool enter = ui::inputText(lbl, g_accPass, sizeof(g_accPass), "your password", true) && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        std::snprintf(lbl, sizeof(lbl), "%s##alogin%s", busy ? "Logging in..." : "Log in", idp);
        if ((ui::button(lbl, v2(-1.f, 0), true) || enter) && !busy) {
            account::logIn(g_accName, g_accPass);
            wipe(g_accPass, sizeof(g_accPass));
        }
        std::snprintf(lbl, sizeof(lbl), "Log in with Discord##adlogin%s", idp);
        if (ui::button(lbl, v2(-1.f, 0)) && !busy) account::logInWithDiscord();
        ui::note("\"Log in with Discord\" only works if you connected Discord to your account before.");
    } else if (g_accMode == 1) {
        std::snprintf(lbl, sizeof(lbl), "Name##cn%s", idp);
        ui::inputText(lbl, g_accName, sizeof(g_accName), "3-20 letters or numbers");
        std::snprintf(lbl, sizeof(lbl), "Password##cp%s", idp);
        ui::inputText(lbl, g_accPass, sizeof(g_accPass), "at least 6 characters", true);
        std::snprintf(lbl, sizeof(lbl), "Password again##cp2%s", idp);
        ui::inputText(lbl, g_accPass2, sizeof(g_accPass2), "type it again", true);
        std::snprintf(lbl, sizeof(lbl), "%s##acreate%s", busy ? "Making your account..." : "Create account", idp);
        if (ui::button(lbl, v2(-1.f, 0), true) && !busy) {
            if (std::strcmp(g_accPass, g_accPass2) != 0) {
                account::showStatus(0, "The two passwords don't match.");
            } else {
                account::signUp(g_accName, g_accPass);
                wipe(g_accPass, sizeof(g_accPass));
                wipe(g_accPass2, sizeof(g_accPass2));
            }
        }
        ui::note("Use a password you don't use anywhere else. sketch never sends your real password: it scrambles it first.");
    } else {
        ui::note("Connected Discord before? Log in with Discord, then set a new password.");
        std::snprintf(lbl, sizeof(lbl), "Log in with Discord##fdlogin%s", idp);
        if (ui::button(lbl, v2(-1.f, 0), true) && !busy) account::logInWithDiscord();
        ui::note("No Discord connected? Open a ticket in #support and ask a Creator for a reset code (8 numbers).");
        std::snprintf(lbl, sizeof(lbl), "Open the sketch Discord##fdisc%s", idp);
        if (ui::button(lbl, v2(-1.f, 0))) unlock::openDiscord();
        std::snprintf(lbl, sizeof(lbl), "Name##fn%s", idp);
        ui::inputText(lbl, g_accName, sizeof(g_accName), "your account name");
        std::snprintf(lbl, sizeof(lbl), "Reset code##fc%s", idp);
        ui::inputText(lbl, g_accCode, sizeof(g_accCode), "8 numbers from a Creator");
        std::snprintf(lbl, sizeof(lbl), "New password##fp%s", idp);
        ui::inputText(lbl, g_accPass, sizeof(g_accPass), "at least 6 characters", true);
        std::snprintf(lbl, sizeof(lbl), "%s##freset%s", busy ? "Checking..." : "Set new password", idp);
        if (ui::button(lbl, v2(-1.f, 0)) && !busy) {
            account::resetWithCode(g_accName, g_accCode, g_accPass);
            wipe(g_accPass, sizeof(g_accPass));
        }
    }
    if (account::discordWaiting()) {
        std::snprintf(lbl, sizeof(lbl), "Cancel Discord##adcancel%s", idp);
        if (ui::button(lbl, v2(-1.f, 0))) account::cancelDiscord();
    }
}

char const* perkText(account::Role r) {
    switch (r) {
        case account::Creator: return "Creator: everything is unlocked, plus the Versions tab (pick which sketch version to use).";
        case account::Moderator: return "Moderator: Black Hole theme and Dimension Rift, unlocked automatically.";
        case account::Sketcher: return "Sketcher: normal sketch. Special themes still need their codes from the sketch Discord.";
        default: return "Normal sketch. Connect Discord (and join the sketch server) to get things for your role.";
    }
}

void tabAccount() {
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    if (!account::ready()) {
        ui::section("Your account");
        ui::status(1, "Accounts are coming soon", "They'll switch on in a future update.");
        return;
    }

    if (!account::loggedIn()) {
        ui::section("Log in or make an account");
        ui::note("Free! You stay logged in on this PC. Connecting Discord is optional.");
        accountForm("tab");
        accountStatus();
        if (account::savedCount() > 0) {
            ui::section("Accounts on this PC");
            for (int i = 0; i < account::savedCount(); i++) {
                char lbl[96];
                bool in = account::savedLoggedIn(i);
                std::snprintf(lbl, sizeof(lbl), in ? "Switch to %s##sw%d" : "%s (log in again)##sw%d", account::savedName(i).c_str(), i);
                float bw = ImGui::GetContentRegionAvail().x - 90.f * s - gap;
                if (ui::button(lbl, v2(bw, 0), in)) {
                    if (in) account::switchTo(i);
                    else {
                        std::snprintf(g_accName, sizeof(g_accName), "%s", account::savedName(i).c_str());
                        g_accMode = 0;
                    }
                }
                ImGui::SameLine();
                std::snprintf(lbl, sizeof(lbl), "Remove##rm%d", i);
                if (ui::button(lbl, v2(-1.f, 0))) account::forget(i);
            }
        }
        return;
    }

    // logged in
    ui::section("Your account");
    std::string who = "Logged in as " + account::name();
    std::string roleLine = std::string("Role: ") + account::roleText() + (account::checkedOnline() ? "" : " (checking...)");
    ui::status(2, who.c_str(), roleLine.c_str());
    ui::note(perkText(account::role()));

    ui::section("Discord (optional)");
    if (account::discordLinked()) {
        std::string dn = "Connected as " + account::discordName();
        ui::status(account::inServer() ? 2 : 1, dn.c_str(),
                   account::inServer() ? "You're in the sketch server." : "You're not in the sketch server. Join it to get your role.");
        float bw = (ImGui::GetContentRegionAvail().x - gap) / 2.f;
        if (ui::button("Check my role again##accref", v2(bw, 0), true)) account::refresh();
        ImGui::SameLine();
        if (ui::button("Disconnect Discord##accunlink", v2(bw, 0))) account::disconnectDiscord();
        if (!account::inServer() && ui::button("Join the sketch Discord##accjoin", v2(-1.f, 0))) unlock::openDiscord();
    } else {
        ui::note("Connect your Discord to get things for your role in the sketch server: Moderators get Black Hole and "
                 "Dimension Rift, Creators get everything. sketch only sees your Discord name.");
        if (account::discordWaiting()) {
            ui::status(1, "Waiting for you in the browser...", "Press Authorize on the Discord page, then come back.");
            if (ui::button("Cancel##acccancel", v2(-1.f, 0))) account::cancelDiscord();
        } else if (ui::button("Connect Discord##acclink", v2(-1.f, 0), true)) {
            account::connectDiscord();
        }
    }

    ui::section("Password");
    if (account::canSkipOldPassword()) {
        ui::note("You logged in with Discord, so you can set a new password without the old one.");
    } else {
        ui::inputText("Old password##accold", g_accOld, sizeof(g_accOld), "your password now", true);
    }
    ui::inputText("New password##accnew", g_accNew, sizeof(g_accNew), "at least 6 characters", true);
    if (ui::button(account::busy() ? "Changing...##accpw" : "Change password##accpw", v2(-1.f, 0)) && !account::busy()) {
        account::changePassword(g_accOld, g_accNew);
        wipe(g_accOld, sizeof(g_accOld));
        wipe(g_accNew, sizeof(g_accNew));
    }
    accountStatus();

    ui::section("Switch accounts");
    for (int i = 0; i < account::savedCount(); i++) {
        if (i == account::activeIndex()) continue;
        char lbl[96];
        bool in = account::savedLoggedIn(i);
        std::snprintf(lbl, sizeof(lbl), in ? "Switch to %s##sw%d" : "%s (log in again)##sw%d", account::savedName(i).c_str(), i);
        float bw = ImGui::GetContentRegionAvail().x - 90.f * s - gap;
        if (ui::button(lbl, v2(bw, 0))) {
            if (in) {
                account::switchTo(i);
            } else {
                account::startAdding();
                std::snprintf(g_accName, sizeof(g_accName), "%s", account::savedName(i).c_str());
                g_accMode = 0;
            }
        }
        ImGui::SameLine();
        std::snprintf(lbl, sizeof(lbl), "Remove##rm%d", i);
        if (ui::button(lbl, v2(-1.f, 0))) account::forget(i);
    }
    float bw = (ImGui::GetContentRegionAvail().x - gap) / 2.f;
    if (ui::button("Add another account##accadd", v2(bw, 0))) {
        account::startAdding();
        g_accMode = 0;
        wipe(g_accName, sizeof(g_accName));
    }
    ImGui::SameLine();
    if (ui::button("Log out##accout", v2(bw, 0))) account::logOut();
}

// ---------------------------------------------------------------------------
//  Versions (Creators): pick which sketch version to use, then restart
// ---------------------------------------------------------------------------
void tabVersions() {
    if (!account::perkEverything()) return;
    if (!account::versionsLoaded() && !account::versionsBusy()) account::loadVersions();
    ui::section("Pick a sketch version");
    std::string now = "You're using " + account::currentVersion() + " right now.";
    ui::note(now.c_str());
    int st = account::installState();
    if (st == 2) {
        ui::status(2, account::installText().c_str(), "");
        if (ui::button("Restart Geometry Dash now##vrestart", v2(-1.f, 0), true)) account::restartGame();
        ui::note("Or keep playing and restart later yourself.");
    } else if (st == 1) {
        ui::status(1, account::installText().c_str(), "");
    } else if (st == 3) {
        ui::status(0, account::installText().c_str(), "");
    }
    if (ui::button(account::versionsBusy() ? "Looking...##vref" : "Refresh list##vref", v2(-1.f, 0)) && !account::versionsBusy()) {
        g_confirmVersion = -1;
        account::loadVersions();
    }
    if (account::versionsLevel() >= 0) ui::status(account::versionsLevel(), account::versionsText().c_str(), "");

    auto const& list = account::versions();
    for (int i = 0; i < static_cast<int>(list.size()); i++) {
        auto const& v = list[static_cast<size_t>(i)];
        std::string name = v.version.empty() ? v.file : v.version;
        bool current = !v.version.empty() && v.version == account::currentVersion();
        char lbl[200];
        if (current)
            std::snprintf(lbl, sizeof(lbl), "%s (you're using this)##ver%d", name.c_str(), i);
        else if (g_confirmVersion == i)
            std::snprintf(lbl, sizeof(lbl), "Click again to switch to %s##ver%d", name.c_str(), i);
        else
            std::snprintf(lbl, sizeof(lbl), "Use %s   (posted %s, %.1f MB)##ver%d", name.c_str(), v.posted.c_str(), v.size / 1048576.0, i);
        if (ui::button(lbl, v2(-1.f, 0), g_confirmVersion == i) && !current && st != 1) {
            if (g_confirmVersion == i) {
                g_confirmVersion = -1;
                account::install(i);
            } else {
                g_confirmVersion = i;
            }
        }
        if (!v.note.empty() && v.note != v.version) ui::note(v.note.c_str());
    }
    ui::section("Good to know");
    ui::note("Only .geode files posted in #archives show up here. sketch checks a version is made for your GD before "
             "switching, so it won't break your game.");
    ui::note("Versions before v1.45 don't have this tab. To come back, install a newer version from #archives or the website. "
             "The version you had is also saved as \"sketch before switching.geode\" in sketch's save folder.");
}

// ---------------------------------------------------------------------------
//  Find a setting: type a word, click a result, the right tab opens
// ---------------------------------------------------------------------------
char g_find[48] = "";

// ---------------------------------------------------------------------------
//  Tab: Practice (death map, ghost race, practice coach, daily streak)
// ---------------------------------------------------------------------------
std::string playTime(double secs) {
    int t = static_cast<int>(secs);
    char b[32];
    if (t >= 3600) std::snprintf(b, sizeof(b), "%dh %02dm", t / 3600, (t / 60) % 60);
    else std::snprintf(b, sizeof(b), "%dm %02ds", t / 60, t % 60);
    return b;
}

// a bar chart: 0% on the left, 100% on the right, taller = more deaths there
void deathChart(practice::Level const& l) {
    auto const& t = theme::live();
    float s = ui::sc();
    float w = ImGui::GetContentRegionAvail().x - 8.f * s;
    float h = 96.f * s, axis = 16.f * s;
    ImVec2 p = ImGui::GetCursorScreenPos();
    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 a(p.x + 4.f * s, p.y + 4.f * s), b(a.x + w, a.y + h);
    dl->AddRectFilled(a, b, theme::col(t.field), 6.f * s);
    auto xAt = [&](float pct) { return a.x + 4.f * s + (w - 8.f * s) * pct / 100.f; };
    int mx = 0;
    for (int d : l.deaths) mx = util::maxv(mx, d);
    practice::Part hp = practice::hardestPart(l);
    if (hp.from >= 0)
        dl->AddRectFilled(v2(xAt(static_cast<float>(hp.from)), a.y + 3.f * s), v2(xAt(static_cast<float>(hp.to + 1)), b.y - axis),
                          theme::col(t.accent, 0.22f), 3.f * s);
    float top = a.y + 8.f * s, bottom = b.y - axis;
    for (int i = 0; i < 100 && mx > 0; i++) {
        int d = l.deaths[i];
        if (d <= 0) continue;
        float f = static_cast<float>(d) / static_cast<float>(mx);
        float bh = util::maxv(2.f * s, (bottom - top) * f);
        ImU32 col = IM_COL32(255, static_cast<int>(217.f - 178.f * f), static_cast<int>(38.f * (1.f - f)), 255);
        dl->AddRectFilled(v2(xAt(static_cast<float>(i)) + 0.5f, bottom - bh), v2(xAt(static_cast<float>(i + 1)) - 0.5f, bottom), col);
    }
    dl->AddLine(v2(a.x + 4.f * s, bottom), v2(b.x - 4.f * s, bottom), theme::col(t.textDim), 1.f * s);
    float fs = 12.f * s;
    for (int k = 0; k <= 4; k++) {
        char lb[8];
        std::snprintf(lb, sizeof(lb), "%d%%", k * 25);
        ImVec2 ts = ui::textSize(lb, nullptr, fs);
        float x = util::clamp(xAt(static_cast<float>(k * 25)) - ts.x * 0.5f, a.x + 3.f * s, b.x - ts.x - 3.f * s);
        ui::text(dl, v2(x, bottom + 1.5f * s), theme::col(t.textDim), lb, nullptr, fs);
    }
    if (mx == 0) {
        char const* m = "No deaths counted yet";
        ImVec2 ts = ui::textSize(m, nullptr, fs * 1.15f);
        ui::text(dl, v2(a.x + (w - ts.x) * 0.5f, a.y + (h - axis - ts.y) * 0.5f), theme::col(t.textDim), m, nullptr, fs * 1.15f);
    }
    ui::sketchRect(dl, a, b, theme::col(t.outline), 1.6f * s, 6.f * s, 0xDEA7u);
    ImGui::Dummy(v2(w + 8.f * s, h + 8.f * s));
    if (ImGui::IsMouseHoveringRect(a, b) && mx > 0) {
        float mxp = (ImGui::GetIO().MousePos.x - (a.x + 4.f * s)) / (w - 8.f * s) * 100.f;
        int i = util::clamp(static_cast<int>(mxp), 0, 99);
        ImGui::SetTooltip("%d%%: %d death%s", i, l.deaths[i], l.deaths[i] == 1 ? "" : "s");
    }
}

void tabPractice() {
    auto& c = cfg();
    char b[320];

    ui::section("Frame Gaps");
    ui::toggle("Frame Gaps", &c.frameGaps,
               "Shows how much room you have. The level turns red, the green band is everywhere your hitbox can be "
               "and still get through (wide = easy, a thin sliver = almost frame perfect), and blue is the path you took.");
    if (ui::subBegin("##fgsub", c.frameGaps)) {
        ui::toggle("Show my path (blue)", &c.fgPath);
        ui::toggle("Show my hitbox as a blue square", &c.fgSquares, "Off = your normal icon shows instead.");
        ui::keybind("Frame Gaps on/off key", &c.frameGapsKey);
        ui::toggle("Make them from macros", &c.fgFromMacro,
                   "When a macro plays (sketch's bot or any other mod menu's bot), its run is recorded and the whole "
                   "level's frame gaps are made from it in the background. Then turn the macro off and play: the "
                   "band is already there for the whole level, and it follows the real game exactly where the macro went.");
        if (c.fgFromMacro) {
            std::string ms = framegaps::macroStatus();
            if (!ms.empty()) ui::status(framegaps::hasSaved() ? 2 : 1, ms.c_str(), "");
            if (framegaps::hasSaved()) {
                static double fgDelArmed = -100.0;
                bool sure = ImGui::GetTime() - fgDelArmed < 3.0;
                if (ui::button(sure ? "Click again to delete them##fgdel" : "Delete this level's made gaps##fgdel", v2(-1.f, 0))) {
                    if (sure) {
                        framegaps::deleteSaved();
                        fgDelArmed = -100.0;
                        overlay::toast("Deleted. Play a macro again to make new ones.", overlay::Good);
                    } else {
                        fgDelArmed = ImGui::GetTime();
                    }
                }
            }
        }
        std::string st = framegaps::status();
        ui::status(framegaps::platformerLevel() ? 1 : 2, st.c_str(), "");
        if (ui::button("Save a Frame Gaps report##fgrep", v2(-1.f, 0))) {
            std::string where;
            if (framegaps::saveReport(where)) {
                overlay::toast("Saved \"frame gaps report.txt\"", overlay::Good);
                render::openFolder(render::saveDirStr());
            } else {
                overlay::toast("Couldn't save the report", overlay::Bad);
            }
        }
        ui::note("If the band doesn't match how the game plays, play the part, then save a report and send the file. "
                 "It shows exactly where the physics copy is off.");
        static double fgArmed = -100.0;
        bool fgSure = ImGui::GetTime() - fgArmed < 3.0;
        if (ui::button(fgSure ? "Click again to forget it##fgforget" : "Forget the learned physics##fgforget", v2(-1.f, 0))) {
            if (fgSure) {
                framegaps::forgetPhysics();
                fgArmed = -100.0;
                overlay::toast("Frame Gaps will learn again from scratch", overlay::Good);
            } else {
                fgArmed = ImGui::GetTime();
            }
        }
        ui::note("Works out the gap with its own copy of the game's physics, and learns the exact numbers by watching you play. "
                 "Things that move (move triggers) and a few special objects (teleports, dash orbs) aren't predicted: "
                 "the band starts fresh after them.");
        ui::subEnd();
    }

    ui::section("Daily streak");
    int st = practice::streak();
    if (st > 0)
        std::snprintf(b, sizeof(b), "%d day%s in a row (best: %d)", st, st == 1 ? "" : "s", practice::bestStreak());
    else
        std::snprintf(b, sizeof(b), "No streak right now (best: %d day%s)", practice::bestStreak(), practice::bestStreak() == 1 ? "" : "s");
    ui::status(st > 0 ? 2 : 1, b, "");
    if (practice::doneToday()) {
        ui::note("Today counts! Come back tomorrow to keep it going.");
    } else {
        int left = static_cast<int>(std::ceil((practice::kStreakSeconds - practice::todaySeconds()) / 60.0));
        left = util::clamp(left, 1, 5);
        std::snprintf(b, sizeof(b), "Play any level for %d more minute%s today to %s your streak.", left, left == 1 ? "" : "s",
                      st > 0 ? "keep" : "start");
        ui::note(b);
    }

    practice::Level const* l = practice::current();
    ui::section(l && !practice::inLevel() ? "Practice coach (the level you played last)" : "Practice coach");
    if (!l) {
        ui::note("Play a level and come back here. The coach starts counting as soon as you play.");
    } else {
        ImGui::TextUnformatted(l->name.empty() ? "(level without a name)" : l->name.c_str());
        std::snprintf(b, sizeof(b), "Attempts: %d     Time played: %s", l->attempts, playTime(l->seconds).c_str());
        ui::note(b);
        if (!l->platformer) {
            if (l->completed) std::snprintf(b, sizeof(b), "Best: 100%% (beaten!)     Deaths counted: %d", practice::totalDeaths(*l));
            else std::snprintf(b, sizeof(b), "Best run from the start: %.0f%%     Deaths counted: %d", l->best, practice::totalDeaths(*l));
            ui::note(b);
        } else if (l->completed) {
            ui::note("Beaten!");
        }
        if (practice::inLevel()) {
            std::snprintf(b, sizeof(b), "This time: %s", playTime(practice::sessionSeconds()).c_str());
            ui::note(b);
        }
        for (auto const& tip : practice::tips(*l)) {
            std::string line = "Coach: " + tip;
            ui::note(line.c_str());
        }
        ui::note("Only runs from the start in normal mode with no hacks count toward your best and the coach's advice.");
    }

    ui::section("Death map");
    ui::toggle("Death map on the progress bar", &c.deathMap,
               "Red marks on the level's progress bar show where you die the most (yellow = a few deaths, "
               "red = lots). A little bracket points at your hardest part.");
    if (l && !l->platformer) {
        deathChart(*l);
        static double armed = -100.0;
        bool sure = ImGui::GetTime() - armed < 3.0;
        if (ui::button(sure ? "Click again to clear it##dmclear" : "Clear this level's death map##dmclear", v2(-1.f, 0))) {
            if (sure) {
                practice::clearDeaths();
                armed = -100.0;
                overlay::toast("Death map cleared", overlay::Good);
            } else {
                armed = ImGui::GetTime();
            }
        }
    } else if (l) {
        ui::note("Platformer levels have no percent, so they don't get a death map.");
    }

    ui::section("Ghost race");
    ui::toggle("Ghost race", &c.ghostOn,
               "Sketch keeps your best run on each level. Next time, a see-through copy of your icon plays it "
               "next to you, so you can race yourself.");
    if (ui::subBegin("##ghostsub", c.ghostOn)) {
        ui::sliderFloat("Ghost see-through", &c.ghostAlpha, 0.1f, 1.f, "%.2f");
        ui::toggle("Ghost in my icon's colors", &c.ghostMyColors, "Off = a pale white ghost.");
        ui::toggle("Show the ghost in practice mode", &c.ghostPractice);
        ui::toggle("Ahead / behind timer", &c.ghostRace,
                   "Shows how many seconds you're ahead of or behind your ghost, near the top of the screen.");
        if (ghost::has()) {
            if (ghost::bestCompleted()) std::snprintf(b, sizeof(b), "Ghost: beat the level in %.2f s", ghost::bestSeconds());
            else std::snprintf(b, sizeof(b), "Ghost: got to %.0f%%", ghost::bestPercent());
            ui::status(2, b, "");
            if (ui::button("Delete this level's ghost##ghostdel", v2(-1.f, 0))) {
                ghost::clear();
                overlay::toast("Ghost deleted", overlay::Good);
            }
        } else {
            ui::note("No ghost for this level yet. Play a run from the start (normal mode, no hacks) and it becomes your ghost.");
        }
        ui::note("A run only replaces your ghost if it gets further (or beats the level faster).");
        ui::subEnd();
    }

    ui::section("All your levels");
    auto const& all = practice::allLevels();
    if (all.empty()) {
        ui::note("Nothing yet. Every level you play shows up here.");
    } else {
        int shown = 0;
        for (auto const& lv : all) {
            if (lv.completed) std::snprintf(b, sizeof(b), "%s: %d attempts, %s, beaten", lv.name.c_str(), lv.attempts, playTime(lv.seconds).c_str());
            else if (lv.platformer) std::snprintf(b, sizeof(b), "%s: %d attempts, %s", lv.name.c_str(), lv.attempts, playTime(lv.seconds).c_str());
            else std::snprintf(b, sizeof(b), "%s: %d attempts, %s, best %.0f%%", lv.name.c_str(), lv.attempts, playTime(lv.seconds).c_str(), lv.best);
            ui::note(b);
            if (++shown >= 10) break;
        }
    }
}

struct Findable {
    char const* words;
    int tab;
};
Findable const kFind[] = {
    {"Macro bot, replay bot, record, play, save macros", 0}, {"Platformer macros", 0}, {"Frame stepper", 0},
    {"Play other bots' macros (Eclipse, Mega Hack, xdBot, zBot, Prism, yBot)", 0},
    {"Pathfinder: beats the level by itself", 1},
    {"Noclip", 2}, {"Safe mode", 2}, {"Respawn time", 2}, {"Jump hack", 2}, {"Auto clicker", 2}, {"No death effect", 2},
    {"No spawn effect", 2}, {"Hide player", 2}, {"Don't pause when I click away", 2},
    {"Sketch Vision (hand-drawn look, chalk, neon, pixel, manga, matrix...)", 3}, {"Dimension Rift", 3}, {"Hitboxes", 3},
    {"Hit borders", 3}, {"Rainbow icon", 3}, {"No wave trail", 3}, {"No ghost trail", 3}, {"No particles", 3}, {"Orb size", 3},
    {"Hide attempts, percent, progress bar", 3}, {"Death markers, click markers", 3},
    {"Speedhack", 4}, {"Slow motion", 4}, {"FPS unlock (FPS bypass)", 4}, {"Lock delta", 4},
    {"Video maker (render a macro to video)", 5}, {"Instant replay: record completions, save clips", 5}, {"FFmpeg", 5},
    {"Microphone in clips", 5},
    {"Labels: FPS, CPS, clock, attempts", 6}, {"Cheat indicator", 6}, {"Input display", 6}, {"FPS graph", 6}, {"Noclip accuracy", 6},
    {"Screenshots", 7}, {"Menu key", 7}, {"Unlock all icons and colors", 7}, {"Light mode (slower PCs)", 7}, {"Performance boost", 7},
    {"Free up memory", 7}, {"Auto song download", 7}, {"Delete songs after playing", 7}, {"Click Between Frames (CBF / CBS)", 7},
    {"Texture pack", 7}, {"Practice path (easy demon to extreme demon)", 7}, {"No screen fade", 7}, {"Mute when I click away", 7},
    {"Themes, colors, fonts, animations", 8}, {"Black Hole theme", 8},
    {"Account: log in, sign up, switch accounts", 9}, {"Connect Discord, roles", 9}, {"Forgot password", 9},
    {"Versions: switch sketch version (Creators)", 10},
    {"Death map: where you die the most", kTabPractice}, {"Ghost race: race your best run", kTabPractice},
    {"Practice coach: hardest part, attempts, time played", kTabPractice}, {"Daily practice streak", kTabPractice},
    {"Photo mode: freeze, zoom, save a big picture", 7}, {"Beat drawing: lines dance to the music", 3},
    {"Frame Gaps: see how much room you have (green band, frame perfect parts)", kTabPractice},
    {"Frame Gaps from a macro: make a whole level's gaps from a macro run", kTabPractice},
};

// true = results are showing (the tab itself is hidden until you pick one or clear the box)
bool findBar() {
    ui::inputText("Find a setting##find", g_find, sizeof(g_find), "type a word, like noclip or clips");
    std::string q = g_find;
    if (q.empty()) return false;
    auto low = [](std::string x) {
        for (char& ch : x) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return x;
    };
    q = low(q);
    int shown = 0;
    for (auto const& f : kFind) {
        if (f.tab == kTabVersions && !account::perkEverything()) continue;
        if (low(f.words).find(q) == std::string::npos) continue;
        char lbl[160];
        std::snprintf(lbl, sizeof(lbl), "%s   (%s tab)##find%d", f.words, kTabs[f.tab], shown);
        if (ui::button(lbl, v2(-1.f, 0))) {
            g_tab = f.tab;
            g_tabTime = ImGui::GetTime();
            g_find[0] = 0;
            if (f.tab == kTabAccount) account::refresh();
        }
        if (++shown >= 14) break;
    }
    if (shown == 0) ui::note("Nothing found. Try another word.");
    return true;
}

void tabThemes() {
    auto& c = cfg();
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    int total = theme::customIndex() + 1;

    ui::section("Pick a theme");
    float bw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap) / 2.f;
    if (ui::button("Surprise me!##randtheme", v2(bw, 0), true)) {
        static std::mt19937 rng(std::random_device{}());
        int n = theme::customIndex();  // not "Custom"
        if (n > 1) {
            int pick = c.themeIndex;
            for (int tries = 0; tries < 200 && (pick == c.themeIndex || theme::locked(pick)); tries++)
                pick = static_cast<int>(rng() % static_cast<unsigned>(n));
            c.themeIndex = pick;
            overlay::toast(std::string("Theme: ") + theme::nameOf(pick), overlay::Info);
        }
    }
    ImGui::SameLine();
    if (ui::button("Back to Sketch##deftheme", v2(bw, 0))) c.themeIndex = 0;

    int perRow = 4;
    float cw = (ImGui::GetContentRegionAvail().x - 8.f * s - gap * static_cast<float>(perRow - 1)) / static_cast<float>(perRow);
    float ch = cw * 0.8f;
    for (int i = 0; i < total; i++) {
        if (i % perRow) ImGui::SameLine();
        ImGui::PushID(i);
        if (themeCard("##theme", theme::nameOf(i), theme::colorsOf(i), c.themeIndex == i, cw, ch, i)) {
            if (theme::locked(i))
                g_bhPanel = true;  // show the Black Hole box below
            else
                c.themeIndex = i;
        }
        ImGui::PopID();
    }
    ui::note("The colors fade smoothly into the new theme.");
    if (g_bhPanel || unlock::previewing() || theme::blackHoleIndex() == c.themeIndex) blackHolePanel();

    ui::section("Make your own");
    if (ui::button("Copy the current theme into Custom##copytheme", v2(-1.f, 0))) {
        c.custom = theme::target();
        if (c.custom.patternKind == PatBlackHole && !unlock::blackHole()) c.custom.patternKind = PatStars;
        c.themeIndex = theme::customIndex();
    }
    if (ui::subBegin("##customsub", c.themeIndex == theme::customIndex())) {
        auto& t = c.custom;
        ui::colorEdit("Page (top)", &t.panel);
        ui::colorEdit("Page (bottom)", &t.panel2);
        ui::colorEdit("Paint behind the page", &t.blob);
        ui::colorEdit("Side tabs", &t.tab);
        ui::colorEdit("Picked tab", &t.tabActive);
        ui::colorEdit("Tab text", &t.tabText);
        ui::colorEdit("Marker lines", &t.outline);
        ui::colorEdit("Text", &t.text);
        ui::colorEdit("Hint text", &t.textDim);
        ui::colorEdit("Checkmarks & sliders", &t.accent);
        ui::colorEdit("Text on checkmarks", &t.accentText);
        ui::colorEdit("Boxes", &t.field);
        int kinds = unlock::blackHole() ? PatCount : PatCount - 1;  // "Black hole" comes with the unlock
        int pk = util::clamp(t.patternKind, 0, kinds - 1);
        if (ui::combo("Page pattern", &pk, theme::kPatternNames, kinds)) t.patternKind = pk;
        if (t.patternKind != PatNone) ui::colorEdit("Pattern color", &t.pattern);
        ui::toggle("Neon glow", &t.glow, "Lines glow a little, like neon signs.");
        ui::subEnd();
    } else {
        ui::note("Pick the Custom card above to edit its colors.");
    }

    ui::section("Look");
    ui::toggle("Hand-drawn lines", &c.sketchy, "Lines wobble a little, like your drawing.");
    if (ui::subBegin("##sketchsub", c.sketchy)) {
        ui::sliderFloat("Sketchiness", &c.sketchAmount, 0.2f, 2.5f, "%.2fx", "How wobbly and messy the pencil lines are.");
        ui::toggle("Double pencil lines", &c.doubleLines, "Every line is drawn twice, like a real sketch.");
        ui::toggle("Wiggly lines (cartoon boil)", &c.lineBoil, "Lines wiggle all the time, like an old cartoon.");
        ui::subEnd();
    }
    ui::toggle("Paint blob behind the page", &c.paintBlob);
    if (ui::subBegin("##blobsub", c.paintBlob)) {
        ui::toggle("Pencil shading on the paint", &c.pencilShading);
        ui::toggle("Little doodles", &c.doodles, "A star and a spiral drawn on the edges.");
        ui::subEnd();
    }
    ui::toggle("Tape on the corners", &c.tape);
    ui::sliderFloat("Marker thickness", &c.outline, 1.f, 6.f, "%.1f");
    ui::sliderFloat("Round corners", &c.rounding, 0.f, 16.f, "%.0f");
    int font = c.fontIndex;
    if (ui::combo("Font", &font, kFontNames, kFontCount)) {
        c.fontIndex = font;
        hacks::requestFontReload();
    }

    ui::section("Size & motion");
    ui::sliderFloat("Menu size", &c.uiScale, 0.6f, 2.f, "%.2fx");
    ui::sliderFloat("Animation speed", &c.animSpeed, 0.f, 3.f, "%.2fx", "0 = no animations");
    ui::sliderFloat("Bounciness", &c.bounce, 0.f, 2.f, "%.2f", "0 = smooth, 1 = bouncy, 2 = super bouncy!");
    ui::toggle("Rows slide in", &c.cascade, "When you open a tab, the rows slide in one after another.");
}

// ---------------------------------------------------------------------------
//  The notebook window
// ---------------------------------------------------------------------------
constexpr ImGuiID kOpenSpring = 0x5B0011u;
double g_openedAt = 0.0;

void smoothScroll() {
    auto& io = ImGui::GetIO();
    float s = ui::sc();
    float maxY = ImGui::GetScrollMaxY();
    float cur = ImGui::GetScrollY();
    if (std::fabs(cur - g_scrollCur) > 0.5f) {  // moved by the scrollbar
        g_scrollCur = cur;
        g_scrollTarget = cur;
    }
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && io.MouseWheel != 0.f) g_scrollTarget -= io.MouseWheel * 80.f * s;
    g_scrollTarget = util::clamp(g_scrollTarget, 0.f, maxY);
    float k = cfg().animSpeed <= 0.01f ? 1.f : 1.f - std::exp(-16.f * cfg().animSpeed * io.DeltaTime);
    g_scrollCur += (g_scrollTarget - g_scrollCur) * k;
    if (std::fabs(g_scrollTarget - g_scrollCur) < 0.5f) g_scrollCur = g_scrollTarget;
    ImGui::SetScrollY(g_scrollCur);
}

uint32_t hashU(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

// -1..1, stable per seed
float wob(uint32_t seed) { return static_cast<float>(hashU(seed) % 2001u) / 1000.f - 1.f; }

// Rounded page with a top -> bottom color fade.
void pageFill(ImDrawList* dl, ImVec2 a, ImVec2 b, Col const& top, Col const& bot, float r) {
    float h = b.y - a.y;
    r = util::clamp(r, 0.f, h * 0.45f);
    if (r < 1.f) {
        dl->AddRectFilledMultiColor(a, b, theme::col(top), theme::col(top), theme::col(bot), theme::col(bot));
        return;
    }
    float f0 = r / h, f1 = 1.f - r / h;
    Col c0 = theme::mix(top, bot, f0), c1 = theme::mix(top, bot, f1);
    dl->AddRectFilled(a, v2(b.x, a.y + r + 0.5f), theme::col(top), r, ImDrawFlags_RoundCornersTop);
    dl->AddRectFilledMultiColor(v2(a.x, a.y + r), v2(b.x, b.y - r), theme::col(c0), theme::col(c0), theme::col(c1), theme::col(c1));
    dl->AddRectFilled(v2(a.x, b.y - r - 0.5f), b, theme::col(bot), r, ImDrawFlags_RoundCornersBottom);
}

void drawMenu(float fade, float pop) {
    auto const& c = cfg();
    auto const& T = theme::live();
    float s = ui::sc();
    float sk = c.sketchy ? c.sketchAmount : 0.f;
    float now = static_cast<float>(ImGui::GetTime());
    float openAge = static_cast<float>(ImGui::GetTime() - g_openedAt) * util::maxv(c.animSpeed, 0.01f);
    if (c.animSpeed <= 0.01f) openAge = 10.f;

    ImVec2 size(780.f * s, 540.f * s);
    auto* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(v2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_FirstUseEver, v2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, util::clamp(fade, 0.f, 1.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, v2(0.f, 0.f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("##sketchbook", nullptr, flags);

    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos();
    float tabArea = 140.f * s;

    // the page bounces in: drops down a bit and grows from 90%
    float drop = (1.f - pop) * 40.f * s;
    float grow = (1.f - pop) * 0.10f;
    ImVec2 P0(wp.x + tabArea, wp.y + 14.f * s + drop);
    ImVec2 P1(wp.x + size.x - 16.f * s, wp.y + size.y - 14.f * s + drop);
    float gw = (P1.x - P0.x) * grow * 0.5f, gh = (P1.y - P0.y) * grow * 0.5f;
    P0 = v2(P0.x + gw, P0.y + gh);
    P1 = v2(P1.x - gw, P1.y - gh);
    float R = c.rounding * s;
    float OT = c.outline * s;
    float boil = c.lineBoil ? std::floor(now * 8.f) : 0.f;

    // 1) messy paint blob behind the page (like the grey scribble in the drawing)
    if (c.paintBlob) {
        ImVec2 b0(P0.x - 7.f * s, P0.y - 11.f * s), b1(P1.x + 12.f * s, P1.y + 10.f * s);
        dl->AddRectFilled(b0, b1, theme::col(T.blob), 30.f * s);
        dl->AddCircleFilled(v2(P1.x - 30.f * s, P0.y - 4.f * s), 26.f * s, theme::col(T.blob));
        dl->AddCircleFilled(v2(P0.x + 26.f * s, P1.y + 2.f * s), 22.f * s, theme::col(T.blob));
        dl->AddCircleFilled(v2(P1.x + 4.f * s, (P0.y + P1.y) * 0.55f), 20.f * s, theme::col(T.blob));
        if (c.pencilShading)
            ui::hatch(dl, v2(b0.x - 4.f * s, b0.y - 16.f * s), v2(b1.x + 14.f * s, b1.y + 14.f * s),
                      theme::col(T.outline, 0.16f), 7.f * s, 1.1f * s, 0x5AADu + static_cast<uint32_t>(boil));
    }

    // 2) side tabs: same size, spread evenly down the page
    float pageH = P1.y - P0.y;
    float tabGap = 7.f * s;
    int vis[kTabTotal];
    int kTabCount = visibleTabs(vis);
    int pickedPos = 0;
    for (int i = 0; i < kTabCount; i++)
        if (vis[i] == g_tab) pickedPos = i;
    if (vis[pickedPos] != g_tab) g_tab = kTabAccount;  // lost the Creator role while on Versions
    for (int i = 0; i < kTabCount; i++)
        if (vis[i] == g_tab) pickedPos = i;
    float tabH = util::clamp((pageH - 30.f * s - tabGap * static_cast<float>(kTabCount - 1)) / static_cast<float>(kTabCount),
                             24.f * s, 46.f * s);
    float stackH = tabH * kTabCount + tabGap * static_cast<float>(kTabCount - 1);
    float ty0 = P0.y + (pageH - stackH) * 0.5f;
    float fs = ImGui::GetFontSize();
    bool spaceTabs = (T.patternKind == PatBlackHole);  // Black Hole theme: special space buttons
    ImVec2 pickedA(0, 0), pickedB(0, 0);
    for (int i = 0; i < kTabCount; i++) {
        float y = ty0 + static_cast<float>(i) * (tabH + tabGap);
        ImGui::SetCursorScreenPos(v2(wp.x + 4.f * s, y));
        ImGui::PushID(i);
        bool clicked = ImGui::InvisibleButton("##tab", v2(P0.x - wp.x - 4.f * s, tabH));
        bool hov = ImGui::IsItemHovered();
        ImGuiID id = ImGui::GetID("##tab");
        ImGui::PopID();
        int tabId = vis[i];
        if (clicked && g_tab != tabId) {
            g_tab = tabId;
            if (tabId == kTabAccount) account::refresh();
            g_tabTime = ImGui::GetTime();
            g_scrollTarget = g_scrollCur = 0.f;
            ui::g_capturingKey = nullptr;
        }
        bool active = (g_tab == tabId);
        float out = ui::spring(id, active ? 1.f : (hov ? 0.45f : 0.f), 260.f, 13.f);  // picked tab pops out
        // tabs slide in one by one when the menu opens
        float enter = util::easeOutBack(util::clamp((openAge - 0.04f * static_cast<float>(i)) / 0.38f, 0.f, 1.f));
        float in = (1.f - enter) * 60.f * s;
        float wx = sk * 2.5f * s * wob(0x7AB0u + static_cast<uint32_t>(i));
        float x0 = wp.x + 20.f * s - out * 16.f * s + wx - in;
        ImVec2 a(x0, y), b(P0.x + 16.f * s, y + tabH);
        Col fill = theme::mix(T.tab, T.tabActive, util::clamp(out * 1.2f, 0.f, 1.f));
        dl->AddRectFilled(v2(a.x + 3.f * s, a.y + 4.f * s), v2(b.x, b.y + 4.f * s), theme::col(T.outline, 0.25f), R * 0.6f);
        if (spaceTabs) {
            float hv = util::clamp(ui::spring(id ^ 0x40B0u, hov ? 1.f : 0.f, 200.f, 16.f), 0.f, 1.f);
            ui::blackHoleTab(dl, a, b, T, s, now, util::clamp(out, 0.f, 1.f), hv, static_cast<uint32_t>(i), R * 0.6f);
        } else {
            dl->AddRectFilled(a, b, theme::col(fill), R * 0.6f);
        }
        ui::sketchRect(dl, a, b, theme::col(T.outline), OT * 0.85f, R * 0.6f, 0x7AB0u + static_cast<uint32_t>(i));
        float ir = util::minv(7.f * s, tabH * 0.22f);
        ImVec2 ic(a.x + 19.f * s, y + tabH * 0.5f);
        if (active) {
            pickedA = a;
            pickedB = b;
        }
        if (spaceTabs && active)
            ui::miniHole(dl, ic, ir * 0.62f, T, now);  // the picked button gets its own little black hole
        else
            drawIcon(dl, tabId, ic, ir * (1.f + 0.12f * util::clamp(out, 0.f, 1.2f)), theme::col(T.tabText), 1.8f * s);
        dl->PushClipRect(a, v2(P0.x, b.y), true);
        ui::text(dl, v2(a.x + 34.f * s + out * 3.f * s, y + (tabH - fs) * 0.5f), theme::col(T.tabText), kTabs[tabId]);
        dl->PopClipRect();
    }

    // 3) the page itself
    dl->AddRectFilled(v2(P0.x + 5.f * s, P0.y + 7.f * s), v2(P1.x + 5.f * s, P1.y + 7.f * s), theme::col(T.outline, 0.3f), R);
    pageFill(dl, P0, P1, T.panel, T.panel2, R);
    float inset = util::maxv(R * 0.4f, 2.f * s);
    ui::drawPattern(dl, v2(P0.x + inset, P0.y + inset), v2(P1.x - inset, P1.y - inset), T, s, 0xB00Bu);
    ui::sketchRect(dl, P0, P1, theme::col(T.outline), OT * 1.15f, R, 0xB00Cu);

    // bouncy marker on the page edge next to the picked tab
    // (springs in "tab slots" so it doesn't lag behind when the window moves)
    if (g_markerY < 0.f) {
        g_markerY = static_cast<float>(pickedPos);
        ui::springSet(0x3A3Au, g_markerY);
    }
    g_markerY = util::maxv(0.f, ui::spring(0x3A3Au, static_cast<float>(pickedPos), 180.f, 13.f));
    float my = ty0 + g_markerY * (tabH + tabGap) + tabH * 0.5f;
    if (spaceTabs) {
        // the marker is a little black hole that sucks sparks out of the picked button
        ui::blackHoleInflow(dl, pickedA, pickedB, v2(P0.x, my), T, s, now);
        ui::miniHole(dl, v2(P0.x, my), 5.5f * s, T, now);
    } else {
        dl->AddCircleFilled(v2(P0.x, my), 6.f * s, theme::col(T.accent));
        dl->AddCircle(v2(P0.x, my), 6.f * s, theme::col(T.outline), 0, 2.f * s);
    }

    // 4) header: title that "writes itself" + close button
    float titleSize = fs * 1.55f;
    ImVec2 tp(P0.x + 24.f * s, P0.y + 14.f * s);
    char const* title = kTabTitles[g_tab];
    ImVec2 tsz = ui::textSize(title, nullptr, titleSize);
    float tEnter = util::clamp(enterTime() * util::maxv(c.animSpeed, 0.01f) / 0.35f, 0.f, 1.f);
    if (c.animSpeed <= 0.01f) tEnter = 1.f;
    float tb = util::easeOutBack(tEnter);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * util::clamp(tEnter * 2.f, 0.f, 1.f));
    ui::text(dl, v2(tp.x - (1.f - tb) * 16.f * s, tp.y), theme::col(T.text), title, nullptr, titleSize);
    ImGui::PopStyleVar();
    float phase = c.lineBoil ? now * 3.f : 0.7f;
    float write = util::easeOutCubic(util::clamp((enterTime() * util::maxv(c.animSpeed, 0.01f) - 0.1f) / 0.45f, 0.f, 1.f));
    if (c.animSpeed <= 0.01f) write = 1.f;
    ui::squiggle(dl, v2(tp.x, tp.y + titleSize + 5.f * s), (tsz.x + 30.f * s) * write, theme::col(T.text), 2.6f * s,
                 2.6f * s * (0.5f + 0.5f * util::maxv(sk, 0.4f)), phase);

    std::string hint = util::keyName(c.menuKey) + " to close";
    ImVec2 hs = ui::textSize(hint.c_str());
    float closeSz = 26.f * s;
    ImVec2 cb0(P1.x - 20.f * s - closeSz, P0.y + 16.f * s), cb1(cb0.x + closeSz, cb0.y + closeSz);
    float hintX = cb0.x - 12.f * s - hs.x;
    if (hintX > tp.x + tsz.x + 40.f * s)  // only if it doesn't bump into the title
        ui::text(dl, v2(hintX, cb0.y + (closeSz - fs) * 0.5f), theme::col(T.textDim), hint.c_str());
    ImGui::SetCursorScreenPos(cb0);
    bool closeHit = ImGui::InvisibleButton("##close", v2(closeSz, closeSz));
    ImGuiID cid = ImGui::GetID("##close");
    float ch = ui::spring(cid, ImGui::IsItemHovered() ? 1.f : 0.f, 260.f, 12.f);
    float cg = closeSz * 0.08f * ch;
    ImVec2 cc0(cb0.x - cg, cb0.y - cg), cc1(cb1.x + cg, cb1.y + cg);
    dl->AddRectFilled(cc0, cc1, theme::col(theme::mix(T.field, rgb(230, 70, 70), util::clamp(ch, 0.f, 1.f))), R * 0.5f);
    ui::sketchRect(dl, cc0, cc1, theme::col(T.outline), OT * 0.8f, R * 0.5f, 0xC105Eu);
    ui::crossMark(dl, v2((cb0.x + cb1.x) * 0.5f, (cb0.y + cb1.y) * 0.5f), closeSz * (0.55f + 0.1f * ch), theme::col(T.text), 2.4f * s);
    if (closeHit) toggle();

    // 5) little extras: tape and doodles
    if (c.tape) {
        ui::tape(dl, v2(P0.x + 2.f * s, P0.y + 3.f * s), -0.75f + 0.08f * wob(11), 52.f * s, 17.f * s);
        ui::tape(dl, v2(P1.x - 1.f * s, P1.y - 2.f * s), -0.72f + 0.08f * wob(12), 52.f * s, 17.f * s);
    }
    if (c.doodles && c.paintBlob) {
        float spin = c.lineBoil ? std::sin(now * 2.f) * 0.15f : 0.f;
        float tw = 1.f + 0.06f * std::sin(now * 2.6f);
        ui::doodleStar(dl, v2(P1.x - 64.f * s, P0.y - 4.f * s + spin * 10.f * s), 8.f * s * tw, theme::col(T.text, 0.85f), 1.8f * s);
        ui::doodleSpiral(dl, v2(P0.x + 26.f * s, P1.y + 6.f * s), 8.f * s, theme::col(T.text, 0.8f), 1.6f * s);
        dl->AddCircleFilled(v2(P1.x + 7.f * s, P0.y + pageH * 0.55f), 2.2f * s, theme::col(T.text, 0.7f));
        dl->AddCircleFilled(v2(P1.x + 3.f * s, P0.y + pageH * 0.55f + 9.f * s), 1.6f * s, theme::col(T.text, 0.7f));
    }

    // 6) content, sliding in when you switch tabs
    float te = util::clamp(enterTime() * 5.f * util::maxv(c.animSpeed, 0.01f), 0.f, 1.f);
    if (c.animSpeed <= 0.01f) te = 1.f;
    float tc = util::easeOutCubic(te);
    ImVec2 cpos(P0.x + 18.f * s + (1.f - tc) * 24.f * s, P0.y + 64.f * s);
    ImVec2 csize(P1.x - P0.x - 26.f * s, P1.y - P0.y - 74.f * s);
    ImGui::SetCursorScreenPos(cpos);
    ui::setEnterTime(enterTime());
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * tc);
    ImGui::BeginChild("##content", csize, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse);
    smoothScroll();
    if (!findBar()) switch (g_tab) {
        case 0: tabBot(); break;
        case 1: tabPredict(); break;
        case 2: tabPlayer(); break;
        case 3: tabVisual(); break;
        case 4: tabSpeed(); break;
        case 5: tabRender(); break;
        case 6: tabLabels(); break;
        case 7: tabExtra(); break;
        case kTabAccount: tabAccount(); break;
        case kTabVersions: tabVersions(); break;
        case kTabPractice: tabPractice(); break;
        default: tabThemes(); break;
    }
    ui::spacing(14);
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::End();
    ImGui::PopStyleVar(2);
}

}  // namespace

// ---------------------------------------------------------------------------

void setup() {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    std::string path = fontPath(cfg().fontIndex);
    ImFont* font = nullptr;
    std::error_code ec;
    if (!path.empty() && std::filesystem::exists(path, ec)) font = io.Fonts->AddFontFromFileTTF(path.c_str(), 18.f);
    if (!font) font = io.Fonts->AddFontDefault();
    io.FontDefault = font;
    theme::snapToTarget();
}

void toggle() {
    g_open = !g_open;
    ui::g_capturingKey = nullptr;
    if (!g_open) {
        saveConfigIfChanged();
    } else {
        g_macrosDirty = true;
        if (g_openT <= 0.01f) {  // opening from fully closed: replay the bounce
            ui::springSet(kOpenSpring, 0.f);
            g_openedAt = ImGui::GetTime();
            g_tabTime = ImGui::GetTime();
        }
    }
}

bool isOpen() { return g_open; }

// ---------------------------------------------------------------------------
//  Pathfinder won: "Do you wanna save this to your library?"
//  Shows up even when the menu is closed. The level waits until you answer.
// ---------------------------------------------------------------------------
bool g_askNaming = false;
char g_askName[128] = "";

// The Ray style warning: shows once each time you pick Ray.
void rayWarning() {
    if (!g_rayWarn) return;
    auto& c = cfg();
    if (c.visionStyle != kRayStyle) {
        g_rayWarn = false;
        return;
    }
    auto const& t = theme::live();
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    auto* vp = ImGui::GetMainViewport();
    ImVec2 size(460.f * s, 178.f * s);
    ImGui::SetNextWindowPos(v2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.32f), ImGuiCond_Always, v2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowFocus();  // on top of the menu
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, v2(18.f * s, 16.f * s));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("##raywarning", nullptr, flags);
    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetWindowPos(), b(a.x + size.x, a.y + size.y);
    float R = c.rounding * s;
    dl->AddRectFilled(v2(a.x + 5.f * s, a.y + 7.f * s), v2(b.x + 5.f * s, b.y + 7.f * s), theme::col(t.outline, 0.35f), R);
    dl->AddRectFilledMultiColor(a, b, theme::col(t.panel), theme::col(t.panel), theme::col(t.panel2), theme::col(t.panel2));
    ui::sketchRect(dl, a, b, theme::col(t.outline), c.outline * s * 1.1f, R, 0xBA75u);

    float fs = ImGui::GetFontSize();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::text(dl, p, IM_COL32(232, 70, 60, 255), "WARNING", nullptr, fs * 1.45f);
    ImGui::Dummy(v2(1.f, fs * 1.55f));
    ImGui::PushTextWrapPos(0.f);  // wrap at the window edge
    ImGui::TextUnformatted("WARNING: may get very laggy, recommend using Bismuth");
    ImGui::PopTextWrapPos();
    ui::spacing(6);

    float bw = (ImGui::GetContentRegionAvail().x - gap) / 2.f;
    float bh = ui::rowH() * 1.25f;
    if (ui::button("OK##rayok", v2(bw, bh), true)) g_rayWarn = false;
    ImGui::SameLine();
    if (ui::button("Go back##rayback", v2(bw, bh))) {
        c.visionStyle = g_rayBefore == kRayStyle ? 0 : g_rayBefore;
        g_rayWarn = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void savePrompt() {
    if (!predictor::asking()) {
        g_askNaming = false;
        return;
    }
    auto& c = cfg();
    auto const& t = theme::live();
    float s = ui::sc();
    float gap = ImGui::GetStyle().ItemSpacing.x;
    auto* vp = ImGui::GetMainViewport();
    ImVec2 size(470.f * s, 200.f * s);
    ImGui::SetNextWindowPos(v2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.32f), ImGuiCond_Always, v2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowFocus();  // on top of the menu
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, v2(18.f * s, 16.f * s));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("##pathfinderask", nullptr, flags);
    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetWindowPos(), b(a.x + size.x, a.y + size.y);
    float R = c.rounding * s;
    dl->AddRectFilled(v2(a.x + 5.f * s, a.y + 7.f * s), v2(b.x + 5.f * s, b.y + 7.f * s), theme::col(t.outline, 0.35f), R);
    dl->AddRectFilledMultiColor(a, b, theme::col(t.panel), theme::col(t.panel), theme::col(t.panel2), theme::col(t.panel2));
    ui::sketchRect(dl, a, b, theme::col(t.outline), c.outline * s * 1.1f, R, 0xA5CEu);

    float fs = ImGui::GetFontSize();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::text(dl, p, theme::col(t.text), "Pathfinder beat the level!", nullptr, fs * 1.35f);
    ImGui::Dummy(v2(1.f, fs * 1.45f));
    ImGui::TextUnformatted("Do you wanna save this to your library?");
    ui::spacing(6);

    float bw = (ImGui::GetContentRegionAvail().x - gap) / 2.f;
    float bh = ui::rowH() * 1.3f;
    if (!g_askNaming) {
        if (ui::button("Yes##pfyes", v2(bw, bh), true)) {
            g_askNaming = true;
            std::snprintf(g_askName, sizeof(g_askName), "%s", predictor::defaultName().c_str());
        }
        ImGui::SameLine();
        if (ui::button("No##pfno", v2(bw, bh))) {
            std::string err;
            predictor::answer(false, "", err);
            overlay::toast("Not saved, but the bot is using it now.", overlay::Info);
        }
        ImGui::PushStyleColor(ImGuiCol_Text, theme::vec(t.textDim));
        ImGui::TextUnformatted("Either way, the bot plays the run for you next.");
        ImGui::PopStyleColor();
    } else {
        ui::inputText("Name##pfname", g_askName, sizeof(g_askName), predictor::defaultName().c_str());
        bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        if (ui::button("Save##pfsave", v2(bw, bh), true) || enter) {
            std::string name = g_askName[0] ? std::string(g_askName) : predictor::defaultName();
            std::string err;
            if (predictor::answer(true, name, err)) {
                g_macrosDirty = true;
                std::snprintf(c.macroName, sizeof(c.macroName), "%s", util::safeFileName(name).c_str());
                std::snprintf(c.predictName, sizeof(c.predictName), "%s", name.c_str());
                overlay::toast("Saved to your library! It's equipped and playing.", overlay::Good);
            } else {
                overlay::toast(err, overlay::Bad);
            }
        }
        ImGui::SameLine();
        if (ui::button("Back##pfback", v2(bw, bh))) g_askNaming = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// The first time sketch runs: "make an account or log in" (you can skip it).
void welcomeWindow() {
    if (!account::ready() || !account::showWelcome() || account::loggedIn()) return;
    auto& c = cfg();
    auto const& t = theme::live();
    float s = ui::sc();
    auto* vp = ImGui::GetMainViewport();
    ImVec2 size(540.f * s, util::minv(560.f * s, vp->Size.y * 0.9f));
    ImGui::SetNextWindowPos(v2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always, v2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowFocus();  // on top of the menu
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, v2(20.f * s, 16.f * s));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("##sketchwelcome", nullptr, flags);
    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetWindowPos(), b(a.x + size.x, a.y + size.y);
    float R = c.rounding * s;
    dl->AddRectFilled(v2(a.x + 5.f * s, a.y + 7.f * s), v2(b.x + 5.f * s, b.y + 7.f * s), theme::col(t.outline, 0.35f), R);
    dl->AddRectFilledMultiColor(a, b, theme::col(t.panel), theme::col(t.panel), theme::col(t.panel2), theme::col(t.panel2));
    ui::sketchRect(dl, a, b, theme::col(t.outline), c.outline * s * 1.1f, R, 0x5E1Cu);

    float fs = ImGui::GetFontSize();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::text(dl, p, theme::col(t.text), "Welcome to sketch!", nullptr, fs * 1.45f);
    ImGui::Dummy(v2(1.f, fs * 1.55f));
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextUnformatted("Make a free sketch account or log in. You'll stay logged in on this PC. Later you can connect "
                           "Discord (optional) to get stuff for your role in the sketch server.");
    ImGui::PopTextWrapPos();
    ui::spacing(4);
    accountForm("welcome");
    accountStatus();
    ui::spacing(4);
    if (ui::button("Not now##welcomeskip", v2(-1.f, ui::rowH() * 1.1f))) {
        account::closeWelcome();
        account::clearStatus();
        overlay::toast("No problem! You can log in any time in the Account tab.", overlay::Info);
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// The photo mode bar (bottom of the screen). H hides it.
void photoBar() {
    if (!photo::active()) return;
    auto& c = cfg();
    auto const& t = theme::live();
    float s = ui::sc();
    auto* vp = ImGui::GetMainViewport();
    if (photo::barHidden()) {
        auto* dl = ImGui::GetForegroundDrawList();
        char const* hint = "Photo mode   (H = show the photo bar)";
        float fs = 15.f * s;
        ImVec2 ts = ui::textSize(hint, nullptr, fs);
        ImVec2 p(vp->Pos.x + (vp->Size.x - ts.x) * 0.5f, vp->Pos.y + vp->Size.y - ts.y - 12.f * s);
        dl->AddRectFilled(v2(p.x - 8.f * s, p.y - 4.f * s), v2(p.x + ts.x + 8.f * s, p.y + ts.y + 4.f * s), IM_COL32(0, 0, 0, 130), 6.f * s);
        ui::text(dl, p, IM_COL32(255, 255, 255, 230), hint, nullptr, fs);
        return;
    }
    ImVec2 size(util::minv(620.f * s, vp->Size.x * 0.95f), 300.f * s);
    ImGui::SetNextWindowPos(v2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y - 10.f * s), ImGuiCond_Always, v2(0.5f, 1.f));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, v2(18.f * s, 12.f * s));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("##photobar", nullptr, flags);
    auto* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetWindowPos(), b(a.x + size.x, a.y + size.y);
    float R = c.rounding * s;
    dl->AddRectFilled(v2(a.x + 5.f * s, a.y + 7.f * s), v2(b.x + 5.f * s, b.y + 7.f * s), theme::col(t.outline, 0.35f), R);
    dl->AddRectFilledMultiColor(a, b, theme::col(t.panel), theme::col(t.panel), theme::col(t.panel2), theme::col(t.panel2));
    ui::sketchRect(dl, a, b, theme::col(t.outline), c.outline * s, R, 0x9407u);

    float fs = ImGui::GetFontSize();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::text(dl, p, theme::col(t.text), photo::saving() ? "Photo mode  (saving...)" : "Photo mode", nullptr, fs * 1.25f);
    ImGui::Dummy(v2(1.f, fs * 1.3f));

    ui::sliderFloat("Zoom##photozoom", photo::zoomTarget(), 1.f, 4.f, "%.1fx");
    // the look: normal game, what's on now, or any Sketch Vision style
    static char const* const looks[] = {"Normal game (no Sketch Vision)", "Keep what's on now", "Pencil", "Pen", "Crayon",
                                        "Static", "Metallic", "Hell", "Ray (heavy)", "Chalkboard", "Neon", "Watercolor",
                                        "Pixel", "Manga", "Glitch", "Underwater", "Matrix", "Dimension Rift"};
    int count = unlock::rift() ? 18 : 17;
    int* st = photo::style();
    int idx = util::clamp(*st + 2, 0, count - 1);
    if (ui::combo("Look##photolook", &idx, looks, count)) *st = idx - 2;
    static char const* const sizes[] = {"Screen size", "2x bigger", "4x bigger"};
    ui::segmented("##photosize2", &c.photoScale, sizes, 3);
    ui::toggle("Keep this look after photo mode", photo::keepStyle());

    float gap = ImGui::GetStyle().ItemSpacing.x;
    float bw = (ImGui::GetContentRegionAvail().x - gap * 2.f) / 3.f;
    if (ui::button("Save photo##photosave", v2(bw, 0), true)) photo::save();
    ImGui::SameLine();
    if (ui::button("Reset view##photoreset", v2(bw, 0))) photo::resetView();
    ImGui::SameLine();
    if (ui::button("Leave##photoleave", v2(bw, 0))) photo::leave();
    ui::note("Move: WASD / arrows or drag.  Zoom: wheel or Q / E.  Enter = save, H = hide this bar, Esc = leave.");
    ImGui::End();
    ImGui::PopStyleVar();
}

void draw() {
    auto& io = ImGui::GetIO();
    float dt = io.DeltaTime;
    ui::beginFrame(dt);
    theme::update(dt);
    theme::applyStyle();

    account::tick();
    overlay::draw(dt);
    photoBar();
    savePrompt();
    rayWarning();
    welcomeWindow();

    // fade: quick and simple. pop: a bouncy spring that overshoots a little.
    float target = g_open ? 1.f : 0.f;
    float sp = cfg().animSpeed;
    if (sp <= 0.01f) g_openT = target;
    else if (g_openT < target) g_openT = util::minv(target, g_openT + dt * 6.f * sp);
    else if (g_openT > target) g_openT = util::maxv(target, g_openT - dt * 7.f * sp);
    float pop = ui::spring(kOpenSpring, target, 170.f, 12.f);

    bool inLevel = hacks::playLayer() != nullptr;
    io.MouseDrawCursor = (g_openT > 0.f || predictor::asking()) && inLevel && cfg().softCursor;
    if (g_openT <= 0.f) return;

    drawMenu(g_openT, g_open ? pop : util::maxv(pop, 0.6f));

    g_saveTimer += dt;
    if (g_saveTimer > 4.f) {
        g_saveTimer = 0.f;
        saveConfigIfChanged();
    }
}

}  // namespace gui
