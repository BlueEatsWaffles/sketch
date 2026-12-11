# sketch

by **BlueEatsWaffles**

A notebook-style mod menu for **Geometry Dash 2.2091** (Geode v6, Windows).
It looks like your drawing: a grey page, light grey side tabs, thick black marker lines.

Press **Tab** in game to open it. To change the key: in the menu go to **Extra** > **Open / close menu**,
or in Geode go to **Mods** > **sketch** > the **gear** (Settings) > **Menu key**.

---

## What's inside

**Sketch Vision** (new, Visual tab): makes the whole game look hand-drawn in a notebook - wobbly pencil lines,
colored-pencil colors, shading and lined paper. 15 styles: **Pencil**, **Pen** and **Crayon**, plus **Static** (old TV), **Metallic** (brushed steel), **Hell** (fire and embers), **Ray** (RTX-style light rays, shadows and reflections; very heavy), **Chalkboard**, **Neon**, **Watercolor**, **Pixel**, **Manga** (speed lines when you click), **Glitch**, **Underwater** and **Matrix**. And one secret style, **Dimension Rift**: you can only get it by opening a ticket in #support on the sketch Discord. Everyone gets their own 8-number code, and a code works for one person only.
Works everywhere (levels, editor, menus). The lines wiggle 12 times a
second (you can turn that off). Busy parts of a level keep only their main lines so they stay easy to read.
Bright, pale levels keep their colors too.
Your icon stays clear: it's drawn normally with a dark outline (no wiggle), and hit borders, hitboxes and markers
stay sharp on top.
When you die, your icon poofs into chalk dust (with any death effect) and a little eraser scrubs out the spot. When you beat a level, a gold star sticker slaps onto the page.
The Video Maker and the screenshot key keep the hand-drawn look too.
Set a key to flip it on and off. It only changes the look, so it doesn't touch safe mode.
The Sketch menu itself stays normal on top.

**Pathfinder** (was called Predict): press **Find the path!** and a bot finds a way through the level by itself.
It restarts the level, turns on practice mode (so nothing is saved), and never uses speedhack.
It tries, dies, goes back a bit (backtracking) and tries again until it wins. In spam parts (wave, fast clicks)
it takes the click that gets the furthest and fixes the next obstacle next. If it took a wrong turn (like
the wrong way at a fork) it goes back further and tries a different path. Then it plays the whole
run again from 0% to double-check it really works, and asks **"Do you wanna save this to your library?"**
Yes = name it and it's saved and equipped. No = not saved, but the bot still uses it. Either way it plays the run.
- **How should it click?** Early (as soon as it safely can), Normal (in the middle, safest) or Late (last moment).
- **Smarts**: look-ahead after a click, double-check from the start, show the bot thinking, thinking speed.
- **Save the run**: save it as a macro (Bot tab list), save it to your **Downloads**, or type your own folder.
  The file is named `<level name> - bot`. Pick **.gdr** (works in Mega Hack, xdBot, zBot, Prism, ToastyReplay)
  or **.skm** (sketch). You can also **Watch it** or **Make a video of it**.
- Works on normal and **2-player** levels (each player gets its own clicks). No platformer levels yet.
  Hard levels can take a few minutes.

**Bot**: Macro bot (saves your clicks), Replay bot (saves clicks + where the player is, so it never drifts),
save / load / delete macros, frame stepper (move 1 tick at a time), block my clicks while playing, auto-stop at the end.

**Macros from other bots** (Bot tab): plays macros made with **Eclipse** (.gdr2), **Mega Hack, xdBot, zBot, Prism**
(.gdr / .gdr.json), **yBot 2** (.ybot) and **ToastyReplay** (.ttr / .ttr2 / .ttr3), plus old xdBot (.xd).
The menu finds them on your PC by itself (every Geode mod's folders and the Geometry Dash folders), or you can drop
the files into the `macros` folder. Pick one and press **Load & Play**. If a macro dies right away, change
**Frame offset** to -1 or +1 and load it again. Only the clicks are used (not other bots' position fixes),
and macros made with a TPS bypass (not 240) may not play perfectly.

**Video Maker** (Render tab), with 2 renderers you can pick from:

| | FFmpeg (best) | Built-in (fast) |
|---|---|---|
| Install something? | Yes, FFmpeg (free) | No |
| Size | 720p up to **8K** (or custom up to 8192 x 8192) | Size = your game window |
| Frame rate | 30 up to **480 FPS** (or custom up to 1000) | 30 up to **240 FPS** |
| Music | Yes, adds the level's song | No (silent video) |
| Speed | Game runs slow while rendering | Records while you play normally |
| Start | Restarts the level from the start (closes the pause menu too) | Same |
| GPU encoding | NVIDIA / AMD / Intel if you have them | Yes if Windows finds one |
| Quality | Pick a quality number **or an exact bitrate** (up to 1000 Mbps) | Low / Medium / High **or an exact bitrate** (up to 300 Mbps) |

**Sound in videos (FFmpeg):** pick **Song file** (fast; NONG songs from the Jukebox mod work too) or
**Record the game**: after the video is made, the macro plays the level once more at normal speed while sketch
records everything you'd hear (music, NONG songs, sound effects, clicks), then puts that sound into the video.
It needs a macro playing (Bot tab). Don't touch anything while it records, and keep your game volume up.
If the sound is a little early or late, use **Sound timing**.

**Hitboxes & Visuals**: show hitboxes, show on death, only my hitbox, highlight my box, hitbox trail, and
custom hitbox colors (thickness, rainbow, fill, colors for spikes, blocks, orbs/portals, other and player).

**Hit borders** (own checkbox, own key): your player becomes a small yellow dot and every spike, saw and block
grows by your player's size. The dot crashes exactly when it touches a red border, so tight gaps are easy to read.
Blocks are blue, orbs/pads/portals green, saws become rounded shapes. A yellow **path line** shows where the dot
went (with a dark outline so you can always see it), with rings where you clicked. Borders of the same color
that touch are **joined into one shape**: one even fill and one outline around the outside, no lines inside. You can change the colors,
fill strength, line thickness and path length.

**Markers**: an X where you died and a dot where you clicked (with a Clear button).
Also rainbow icon + trail, no wave trail, solid wave trail, no trail, hide player, hide attempts / percent /
progress bar, exact percentage with decimals.

**Speed**: speedhack (with presets and music pitch), **slow motion while you hold a key**, FPS unlock, lock delta.

**Player**: noclip (P1/P2, red flash), safe mode + auto safe mode, custom/instant respawn, no death effect,
no respawn effect, jump hack, auto clicker, don't pause on unfocus, no "New best" popup.

**Labels**: cheat indicator, FPS, CPS, noclip accuracy, noclip deaths, level name, attempts, deaths, best run,
attempt time, time played, jumps, clock, speed, bot status, player position, **FPS graph** and an
**input display** (lights up when you hold jump). Pick the corner, size and see-through.

**Extra**: no screen fade, unlock all icons & colors, **mute when you click away**, **screenshots** (F9, game only,
no menu), restart key, practice key, menu key, popups on/off.

**Themes**: 30 themes plus Custom: Sketch (your drawing), Paper, Midnight, Toast, Mint, Bubblegum, Neon, Lava,
Ocean, Blueprint, Chalkboard, Graph Paper, Sticky Note, Cardboard, Sakura, Matcha, Grape Soda, Sunset, Arctic,
Forest, Terminal, Vaporwave, Coffee, Bumblebee, Comic, Galaxy, Ink, Lavender, Rose Gold, and **Black Hole**.
Many have page patterns (lined paper, grid, dots, pencil hatching, twinkling stars, scanlines, comic dots),
color fades, and some glow like neon. **Surprise me!** picks a random one.
The Custom theme lets you pick every color, the pattern and the glow.

**Black Hole** (free, with a code from the sketch Discord): a real animated black hole on your menu page - stars
fall in and stretch, the disk spins, light bends over the top and comets get eaten with a flash. Click its card to
try it for 15 seconds, then tap **Join the Discord**, grab the Black Hole code there and type it in.

**Look**: hand-drawn pencil lines (with a **Sketchiness** slider), double pencil lines, wiggly "cartoon boil",
paint blob with pencil shading, tape on the corners, little doodles, marker thickness, round corners, 5 fonts.

**Animations**: the menu bounces in, tabs slide in one by one, the picked tab pops out, the marker dot bounces
between tabs, titles and underlines write themselves, rows slide in one after another, checkboxes pop and
squish, theme cards pop in, themes fade into each other. **Bounciness** slider: 0 = smooth, 2 = super bouncy.

**Instant replay** (new, Render tab): turn on "Record in the background" and sketch keeps the last 30 s / 1 / 2 / 5
minutes of the game on disk (Windows' own encoder, on the graphics chip when it can). Press **F11** (or your own key)
and that bit becomes one .mp4 in the Clips folder: real gameplay in real time, 480p / 720p / 1080p, 30 or 60 FPS,
game sound and your microphone. If a hack like noclip is on, the clip gets a red "CHEATS ON" stamp burned in.

**New in v1.50** (ideas from the sketch Discord):
- **Find a setting**: a search box at the top of every tab. Type "noclip" or "clips" and jump straight there.
- **Songs** (Extra): auto download a level's song when you open it; delete GD's downloaded songs when you leave a level (never NONGs).
- **Click Between Frames** (Extra): opens CBF's own settings to turn it (or Click on Steps) on and off, or helps you get it.
- **Level look** (Visual): no ghost trail, no particles in levels, orb size (anything but 1.00x counts as a hack).
- **Platformer macros** (Bot): left, right and jump are recorded; the replay bot also keeps your sideways speed exact.
- **Performance boost + Free up memory** (Extra): the game gets priority and a faster Windows timer; drop unused pictures.
- **Painted icon** (Visual, Sketch Vision): your icon gets the sketch style too.
- **Texture packs** (Extra): put pack folders in sketch's "texture packs" folder, pick one, restart.
- **Practice path** (Extra): famous levels from easy demon to extreme demon, in order. Click one to search for it.

**New in v1.501**:
- **Death map** (Practice tab): sketch counts where you die on each level. Red marks on the progress bar show the
  worst spots (yellow = a few deaths, red = lots), with a bracket over your hardest part. The Practice tab has a bar chart too.
- **Ghost race** (Practice tab): your best run from the start (normal mode, no hacks) becomes a see-through ghost of
  your icon that plays next to you. A timer shows how many seconds you're ahead or behind.
- **Practice coach** (Practice tab): attempts, time played, your best, your hardest part, whether your runs are
  getting longer, and tips. Plus a **daily streak**: play any level for 5 minutes a day to keep it going.
- **Photo mode** (Extra tab, **F10**): freezes the level and hides the game's buttons and bars. Zoom in and move
  around (only inside what was already on screen, so it can't be used to look ahead), pick any Sketch Vision look,
  and save a PNG up to 4x bigger than your screen to the "photos" folder.
- **Beat drawing** (Visual tab, Sketch Vision): sketch listens to the song and the lines jump, thicken and wobble on every beat.
- Screenshots (and photos) are now squeezed properly, so the PNG files are much smaller.

**New in v1.51**:
- **Frame Gaps** (Practice tab): shows how much room you have to survive. The level is washed red, a **green band**
  shows everywhere your hitbox can be and still get through (wide = forgiving, a razor-thin sliver = almost frame
  perfect), your real path is drawn in **blue**, and your hitbox is a **blue square** (two in dual).
  It works it out with its own copy of the game's physics (cube, ship, ball, UFO, wave, robot, spider, swing, with
  portals, pads and orbs), on its own thread so the game stays smooth, and it learns the exact numbers by watching you
  play. Moving objects (move triggers) and teleports / dash orbs aren't predicted: the band starts fresh after them.
  It learns the floor and ceiling of flying parts the first time you touch them, and keeps what it learned for
  next time. Not for platformer levels. Turn it on in the Practice tab or set a key. If the band ever doesn't match
  the game, **Save a Frame Gaps report** (Practice tab) and send the file: it shows exactly what to fix.
- **Frame Gaps from macros**: when a macro plays (sketch's bot, or the bot in Eclipse, Mega Hack, xdBot or any
  other mod menu), sketch notices (the clicks come with no real key or mouse press), records the run and makes the
  whole level's frame gaps from it in the background. When it says they're ready, turn the macro off and play:
  the band is already there for the whole level and follows the real game wherever the macro went. Saved per level.

**Light mode** (new, Extra tab): for slower PCs (like 4 GB of memory or a basic Intel graphics chip). sketch turns it on
by itself the first time on a PC like that: Sketch Vision draws at 2/3 size and gets stretched (much less work), the
heavy menu effects turn off, and clips stay at 720p, 30 FPS.

**Accounts** (new, Account tab): the first time sketch starts, it asks you to make a free account or log in
(or press **Not now**). You stay logged in on that PC, and you can keep several accounts and switch between them.
Your password never leaves your PC as-is: sketch scrambles it first. Connecting Discord is optional - if you do,
sketch looks at your role in the sketch server:
- **Sketcher**: normal sketch (special themes still need their codes)
- **Moderator**: Black Hole and Dimension Rift, unlocked automatically
- **Creator**: everything, plus the **Versions** tab: pick any sketch version posted in #archives, then restart GD

Forgot your password? Log in with Discord (if you connected it), or ask a Creator for a reset code in #support.
Accounts run on the Number Generator server (see its setup guide). Its address goes in `Server.hpp`.

Big updates (like v1.40 -> v1.50) are posted to #archives automatically by the build, if you set up the
`ARCHIVES_WEBHOOK` secret. `archive-this-update.txt` says whether this update is a big one (`yes`) or not (`no`).

---

## How to turn this into a mod (easy way, no coding tools)

You need a free GitHub account. GitHub's computers build the mod for you.
There are **no folders** to upload, just files.

1. Unzip the zip I sent (for example `sketch v1.51.zip`).
2. On github.com, tap **+** (top right), then **New repository**. Name it `sketchbook-menu`,
   tick **Add a README file**, and tap **Create repository**.
3. Tap **Add file**, then **Upload files**. Pick **all the files** from the unzipped folder
   (select them all at once). Tap **Commit changes**.
4. Open the **Actions** tab and tap **set up a workflow yourself**.
   Delete everything in the box, paste in everything from `build-workflow.txt`, then tap **Commit changes**.
5. The build starts by itself. Go back to the **Actions** tab and wait 5 to 10 minutes for the green tick.
6. Open the finished run, scroll down to **Artifacts**, and download **Build Output**.
7. Unzip it. Inside is `blueeatswaffles.sketch.geode`.
8. On your PC, put that file in your Geometry Dash folder, in `geode\mods`.
   **Updating from "Sketchbook Menu"?** Delete the old `sketchbook.sketchbook-menu.geode` from that folder,
   or you'll get two menus. Your settings and saved macros are copied over by themselves.
   (Steam: right-click Geometry Dash, then **Manage**, then **Browse local files**.)
9. Start the game and press **Tab**.

**If the build fails (red X):** open the run, tap the failed step, copy the red error text,
and send it to me. I'll fix it.

**Moving to GD 2.2091 (sketch v1.2.4 or newer)?** Your old build file still says Geode 5, so update it once:
open `.github/workflows` in your repository, tap the workflow file, tap the **pencil** (edit), delete
everything, paste in everything from the new `build-workflow.txt`, and tap **Commit changes**.
Your game also needs **Geode 6** (run the Geode installer again from geode-sdk.org).

---

## Installing FFmpeg (only for the FFmpeg renderer)

The Built-in renderer needs nothing. For the FFmpeg one:

1. In game, open the menu, go to **Render**, and press **Get FFmpeg**.
2. Pick a Windows build (gyan.dev or BtbN) and download the **essentials** .zip. Unzip it.
3. Press **Open mod folder** in the menu and copy `bin\ffmpeg.exe` into that folder.
   (Or paste the full path to `ffmpeg.exe` into the **FFmpeg path** box.)
4. Press **Check again**. The red X turns into a green tick when it's found.

The **Setup report** at the top of the Render tab always tells you what's working and what's missing.

---

## Building on your own PC (advanced)

Install the Geode SDK and CLI (docs.geode-sdk.org, "Getting Started"), Visual Studio 2022 with C++,
and CMake. Then in this folder:

```
geode build
```

The menu UI uses **gd-imgui-cocos**, which CMake downloads by itself.
For builds that never change, replace `#geode` in `CMakeLists.txt` with a commit hash from that repo.

---

## Good to know

- Speedhack, noclip, the bot and the other cheats turn on **auto safe mode**, so your progress and stars
  are not saved while they're on. The dot in the corner shows green (legit), yellow (cheats, safe) or red.
- Labels and the menu are not recorded in videos. Only the game is.
- Settings save by themselves to the mod's save folder (`config.txt`). Macros go in `macros\`, videos in `renders\`.
- Pathfinder's thinking was tested on a pretend game (2-player, long levels, wave spam, fast clicks and
  forks with a dead end), not inside real Geometry Dash yet. It always double-checks its run from the start before saying it won.
- This was written and checked with a compiler, but not yet run inside Geometry Dash.
  If something acts weird in game, tell me what happened and I'll fix it.
