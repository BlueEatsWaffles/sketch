#pragma once
#include <string>

// ---------------------------------------------------------------------------
//  Every setting of the menu lives here. Saved to <mod save dir>/config.txt
// ---------------------------------------------------------------------------

struct Col {
    float r = 1.f, g = 1.f, b = 1.f, a = 1.f;
};

inline Col rgb(int r, int g, int b, float a = 1.f) {
    return Col{r / 255.f, g / 255.f, b / 255.f, a};
}

// Page patterns
enum Pattern { PatNone = 0, PatRuled, PatGrid, PatDots, PatHatch, PatStars, PatScan, PatHalftone, PatBlackHole, PatCount };

struct ThemeColors {
    Col panel;       // notebook page (top)
    Col panel2;      // notebook page (bottom) - same as panel = no gradient
    Col blob;        // the messy "paint" behind the page
    Col tab;         // side tabs
    Col tabActive;   // selected side tab
    Col tabText;     // text on the tabs
    Col outline;     // thick marker lines
    Col text;        // normal text
    Col textDim;     // hints
    Col accent;      // checkmarks, slider fill
    Col accentText;  // text drawn on top of accent
    Col field;       // boxes / inputs
    Col pattern;     // color of the page pattern (alpha = how strong)
    int patternKind = PatNone;
    bool glow = false;  // neon glow around lines
};

// The default look, taken from your drawing: grey page, light grey tabs,
// thick black marker lines and white "scribble" text.
inline ThemeColors sketchColors() {
    ThemeColors t;
    t.panel = rgb(99, 99, 99);
    t.panel2 = rgb(92, 92, 92);
    t.blob = rgb(99, 99, 99);
    t.tab = rgb(190, 191, 186);
    t.tabActive = rgb(229, 230, 224);
    t.tabText = rgb(22, 22, 22);
    t.outline = rgb(0, 0, 0);
    t.text = rgb(255, 255, 255);
    t.textDim = rgb(210, 210, 205);
    t.accent = rgb(255, 255, 255);
    t.accentText = rgb(28, 28, 28);
    t.field = rgb(82, 82, 82);
    t.pattern = rgb(0, 0, 0, 0.10f);
    t.patternKind = PatNone;
    t.glow = false;
    return t;
}

struct MenuConfig {
    // ---- menu & look -----------------------------------------------------
    int menuKey = 0x09;  // Tab
    float uiScale = 1.0f;
    float animSpeed = 1.0f;
    int themeIndex = 0;
    int themePresets = 0;       // how many themes there were when saved (keeps "Custom" picked when new themes come)
    int fontIndex = 1;
    bool sketchy = true;
    float sketchAmount = 1.0f;  // how wobbly the pencil lines are
    bool doubleLines = true;    // draw lines twice, like a pencil sketch
    bool lineBoil = false;
    bool paintBlob = true;
    bool pencilShading = true;  // pencil hatching on the paint blob
    bool tape = true;           // tape on the page corners
    bool doodles = true;        // little doodles in the corners
    float bounce = 1.0f;        // how bouncy the animations are
    bool cascade = true;        // rows slide in one after another
    float outline = 3.0f;
    float rounding = 6.0f;
    bool softCursor = true;
    bool toasts = true;
    ThemeColors custom = sketchColors();
    char bhKey[96] = "";       // Black Hole theme: the code from the sketch Discord
    char bhProof[24] = "";     // Black Hole theme: saved once the code was right
    char riftCode[16] = "";    // Dimension Rift: the 8-digit code from #support
    char riftProof[24] = "";   // Dimension Rift: saved once the code server said yes (only works on this PC)
    char riftDevice[40] = "";  // Dimension Rift: a made-up id for this PC, only if Windows has none

    // ---- bot --------------------------------------------------------------
    int botMode = 1;  // 0 = macro (clicks only), 1 = replay (clicks + frame fixes)
    int fixInterval = 1;
    bool blockInputOnPlay = true;
    bool autoStopAtEnd = true;
    char macroName[64] = "my-macro";
    int importOffset = 0;        // move imported clicks earlier/later (ticks)
    char importDir[512] = "";    // extra folder to look for other bots' macros
    char importSearch[64] = "";
    bool frameStepper = false;
    int stepKey = 'C';
    int stepToggleKey = -1;

    // ---- predict (the bot that beats levels by itself) ---------------------
    int predictTiming = 1;       // 0 early, 1 normal, 2 late
    int predictMargin = 24;      // safety margin after a click (ticks)
    int predictBudget = 14;      // thinking time per frame (ms)
    bool predictVerify = true;   // double-check from the start
    bool predictShow = true;     // show the bot's progress in the level
    int predictFormat = 0;       // 0 = .gdr (other bots), 1 = .skm (this menu)
    char predictDir[512] = "";   // "save to folder"
    char predictName[128] = "";

    // ---- player -----------------------------------------------------------
    bool noclip = false;
    bool noclipP1 = true;
    bool noclipP2 = true;
    bool deathFlash = true;
    int noclipKey = -1;
    bool safeMode = false;
    bool autoSafe = true;
    bool customRespawn = false;
    float respawnDelay = 0.f;
    bool jumpHack = false;
    bool autoclicker = false;
    int acHold = 2;
    int acRelease = 2;
    bool acP2 = false;
    bool noDeathEffect = false;
    bool noSpawnEffect = false;
    bool hidePlayer = false;
    bool noUnfocusPause = false;
    bool noNewBest = false;

    // ---- visual -----------------------------------------------------------
    bool hitboxes = false;
    bool hitboxOnDeath = false;
    bool hitboxTrail = false;
    int trailLen = 60;
    bool hitBorders = false;     // player = dot, obstacles grow by the player's size
    int hitBordersKey = -1;
    bool hbPath = true;          // hit borders: line where the dot went
    int hbPathLen = 720;         // how long that line is (ticks)
    bool hbClicks = true;        // hit borders: rings where you clicked
    bool hbSolids = true;        // hit borders: blocks too (blue)
    bool hbSpecials = true;      // hit borders: orbs, pads, portals too (green)
    float hbBorderFill = 0.35f;  // hit borders: how see-through the filled shapes are
    bool hbCustom = false;       // custom colors for the normal hitboxes
    bool hbRainbow = false;
    bool hbOnlyPlayer = false;
    float borderWidth = 0.6f;
    bool hbFill = false;
    float hbFillAlpha = 0.25f;
    Col hbHazard = rgb(255, 70, 70);
    Col hbSolid = rgb(80, 150, 255);
    Col hbSpecial = rgb(90, 255, 120);
    Col hbOther = rgb(255, 255, 255);
    Col hbPlayer = rgb(255, 215, 60);
    bool playerBox = true;
    bool rainbow = false;
    float rainbowSpeed = 0.5f;
    bool rainbowTrail = true;
    bool noWaveTrail = false;
    bool solidWave = false;
    bool noTrail = false;
    bool hideAttempts = false;
    bool hidePercent = false;
    bool hideProgress = false;
    bool accuratePercent = false;
    int percentDecimals = 2;
    bool vision = false;         // Sketch Vision: the whole game looks hand-drawn
    bool visionWiggle = true;    // Sketch Vision lines wiggle 12 times a second
    int visionStyle = 0;         // 0 Pencil, 1 Pen, 2 Crayon, 3 Static, 4 Metallic, 5 Hell, 6 Ray, 7 Chalkboard,
                                 // 8 Neon, 9 Watercolor, 10 Pixel, 11 Manga, 12 Glitch, 13 Underwater, 14 Matrix,
                                 // 15 Dimension Rift (code only)
    int visionKey = -1;
    bool deathMarkers = false;
    bool clickMarkers = false;

    // ---- speed ------------------------------------------------------------
    bool speedhack = false;
    float speed = 1.f;
    bool speedAudio = true;
    bool speedOnlyInLevel = false;
    int speedKey = -1;
    bool fpsBypass = false;
    float fpsValue = 240.f;
    bool lockDelta = false;
    bool slowmo = false;        // hold a key for slow motion
    int slowmoKey = 0x10;       // Shift
    float slowmoSpeed = 0.3f;

    // ---- labels -----------------------------------------------------------
    bool lblFps = true;
    bool lblCps = false;
    bool lblNoclipAcc = true;
    bool lblNoclipDeaths = false;
    bool lblAttempts = false;
    bool lblBest = false;
    bool lblClock = false;
    bool lblTime = false;
    bool lblJumps = false;
    bool lblPlayer = false;
    bool lblBot = true;
    bool lblCheat = true;
    bool lblSpeed = true;
    bool lblLevel = false;
    bool lblDeaths = false;
    bool lblSession = false;
    bool fpsGraph = false;
    bool inputDisplay = false;
    float inputScale = 1.0f;
    int lblCorner = 0;
    float lblScale = 1.f;
    float lblAlpha = 0.9f;

    // ---- extra ------------------------------------------------------------
    bool noTransition = false;
    bool unlockAll = false;
    int restartKey = 'R';
    int practiceKey = -1;
    int screenshotKey = 0x78;   // F9
    // instant replay: records in the background, the clip key saves the last bit as a video
    bool clipOn = false;
    int clipKeep = 2;           // 0 = 30 s, 1 = 1 min, 2 = 2 min, 3 = 5 min
    int clipKey = 0x7A;         // F11
    int clipRes = 1;            // 0 = 480p, 1 = 720p, 2 = 1080p
    int clipFps = 0;            // 0 = 30 FPS, 1 = 60 FPS
    bool clipGame = true;       // the game's sound
    bool clipMic = false;       // your microphone
    float clipGameVol = 1.f;
    float clipMicVol = 1.f;
    // Light mode: lighter on slower PCs (Sketch Vision drawn smaller, fewer menu effects)
    bool lightMode = false;
    bool lightChecked = false;  // sketch already checked once if this PC is a slower one
    // tweaks (ideas from the sketch Discord)
    bool autoSong = false;      // opening a level downloads its song
    bool deleteSongs = false;   // leaving a level deletes its downloaded song (saves space)
    bool noGhostTrail = false;
    bool noParticles = false;   // in levels
    float orbScale = 1.f;       // orb size (not 1 = counts as a hack)
    bool perfBoost = false;     // the game gets priority + smoother timer
    char texturePack[128] = ""; // folder name in "texture packs" ("" = none)
    bool visionIcon = false;    // Sketch Vision draws your icon in the style too
    // practice: death map, ghost race (the coach is always counting)
    bool deathMap = true;       // red marks on the progress bar where you die the most
    bool ghostOn = false;       // race a see-through copy of your best run
    float ghostAlpha = 0.45f;   // how solid the ghost is
    bool ghostMyColors = true;  // ghost in your icon's colors (off = white ghost)
    bool ghostPractice = true;  // show the ghost in practice mode too
    bool ghostRace = true;      // "Ghost: 0.42 s ahead" under the progress bar
    // photo mode
    int photoKey = 0x79;        // F10
    int photoScale = 1;         // 0 = screen size, 1 = 2x, 2 = 4x
    // beat drawing: Sketch Vision lines dance to the song
    bool beatDraw = false;
    float beatStrength = 1.f;
    // frame gaps (v1.51): red level, green = the room you have to survive, blue = your path
    bool frameGaps = false;
    int frameGapsKey = -1;      // -1 = no key
    bool fgPath = true;         // show the blue path you took
    bool fgSquares = true;      // show your hitbox as a blue square
    bool fgFromMacro = true;    // when a macro plays, make the whole level's gaps from its run
    bool muteUnfocused = false;

    // ---- render (video maker) --------------------------------------------
    int rEngine = 0;          // 0 = FFmpeg (best, needs install), 1 = built-in (fast, worse)
    int rBQuality = 1;        // built-in: 0 low, 1 medium, 2 high
    int rBFpsIdx = 1;         // built-in: 0..4 = 30/60/120/144/240 FPS
    bool rBRealtime = true;   // built-in: record while the game runs at normal speed
    char ffmpegPath[512] = "";
    char renderDir[512] = "";
    int rResIdx = 1;          // 0..3 = 720p/1080p/1440p/4K, 4 = custom, 5 = 5K, 6 = 8K
    int rW = 1920;
    int rH = 1080;
    int rFpsIdx = 1;          // 0..6 = 30/60/120/144/240/360/480 FPS, 7 = custom
    int rFpsCustom = 90;      // FPS when rFpsIdx = 7
    int rEncIdx = 0;
    int rQuality = 18;
    int rRateMode = 0;          // 0 = quality number, 1 = bitrate
    float rBitrate = 12.f;      // Mbps (megabits per second) when rRateMode = 1
    int rPresetIdx = 3;
    char rExtra[256] = "";
    bool rMusic = true;
    float rMusicOffset = 0.f;
    int rAudioMode = 0;       // 0 = the song file, 1 = record the game's sound (plays the macro again)
    float rRecDelay = 0.f;    // "Record the game": nudge the sound earlier/later (seconds)
    float rEndPad = 3.f;
    bool rRestart = true;
    bool rAutoWithBot = false;
    bool rCloseMenu = true;   // close the menu when a video starts
};

MenuConfig& cfg();
void loadConfig();
void saveConfig();
void saveConfigIfChanged();
void resetConfig();
