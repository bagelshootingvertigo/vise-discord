# vise-discord

[Deutsch](README.de.md) · **English**

Discord Rich Presence for the title as a **VISE plugin**. It runs with the game, no extra launcher needed.

What it looks like on Discord:

```
Playing <your application's name>
Mission: <name>            (or: Free roam)
Jason · Vice City · driving Pegassi Tempesta · Wanted ★★
⏱ 01:23:45
```

- **Character:** Jason or Lucia, optionally with its own small image
- **Region:** rough, for example Vice City, Vice Beach / Keys, Port Gellhorn, Leonida Highlands, South Coast
- **Vehicle:** name from VISE's vehicle catalog of 329 models; "on foot" when walking
- **Wanted level:** as stars
- **Mission:** detected automatically; you add the names yourself (see below)
- **Places:** for example "At the strip club", plus your own places
- **Languages:** English, German, Spanish, French, Italian, Russian
- **Timer:** since the game started or since the mission started

Everything goes only to the Discord app on your PC, through its local pipe. Nothing is sent to the internet.

---

## 1. Create a Discord application (once, free)

1. Open <https://discord.com/developers/applications>, click **New Application** and give it the title's name.
   Discord shows this name after "Playing".
2. Copy the **Application ID** (General Information).
3. Optional: under **Rich Presence → Art Assets**, upload images of at least 512×512 with these keys:
   - `title`: large image
   - `jason` and `lucia`: small image in the bottom right corner

   Without uploaded images Discord shows the app icon. New images can take a few minutes to appear.

## 2. Install

You need [VISE](https://github.com/letilav0/VISE) installed, so there is a `plugins\` folder next to your runner `.exe`.

Put these five files into **`plugins\`**:

```
vise-discord.asi
vise-discord.ini
vise-discord-missions.ini
vise-discord-story.txt
vise-discord-places.ini
```

Enter your ID in `vise-discord.ini`:

```ini
app_id = 123456789012345678
```

Start the game with Discord running. `vise.log` should show:

```
vise-discord: loaded 0.5.0, ...
vise-discord: connected to Discord
```

The presence appears once you are in the game. If Discord starts after the game, the plugin retries every 15 seconds.

In Discord's settings, **Activity Privacy → Share your detected activities with others** must be on.

## 3. Language

```ini
language = auto
```

`auto` follows the Windows display language. To fix one, use `en`, `de`, `es`, `fr`, `it` or `ru`. A language that does not exist falls back to English.

You can override any single text, for example `text_driving = cruising`. `text_*` entries left empty use the text of the chosen language.

## 4. Missions: detected automatically, named later

The game gives away no readable mission name. Neither the scripts nor the archives contain text, only hashes; openrage confirms this. Missions do run as scripts of their own, though, and the game files say which scripts belong to the story.

**`vise-discord-story.txt`** lists 720 story scripts. They were read with [OpenRAGE](https://github.com/Two-Play/openrage) v0.8.0 from `pack\story000\story000_script.rpf`, leaving out the 16 libraries that other scripts use. The plugin works like this:

1. Story scripts that run in the first 60 seconds after a save loads (`story_settle_seconds`) are control scripts and do not count. If such a script was learned as `?` earlier, the plugin changes it to `-` itself.
2. A story script that starts after that and runs for at least 20 seconds (`story_min_seconds`) makes Discord show **"Story mission"**.
3. With `auto_learn = 1` the plugin writes the script into `vise-discord-missions.ini` itself, with time and place:
   ```ini
   ; learned 2026-12-10 20:14  @ Vice City (-1102, 789, 5)
   0x8A1F03C2 = ?
   ```
4. Whenever you like, replace the `?` with the name. Discord then shows "Mission: name". A `-` instead of `?` means "not a mission", for example a side activity detected by mistake.

Some risk remains: smaller story content such as phone calls or side activities can also show as "Story mission". Mark those with `-`.

The list was made for game version `1.0.2.1`. Another build may change the scripts.

Mission names are plain text in the `.ini`, so a finished list can be shared with others, in any language.

### Finding a script by hand (optional)

If a script is not in the story list:

1. Set `log_scripts = 1` in `vise-discord.ini`.
2. Play. **Press Pause right after a mission starts.** This writes a marker into the log.
3. Look into `plugins\vise-discord-scripts.log`. The `+ start 0x...` lines just before or after `######## MARK` are the candidates:
   ```
   [2026-12-10 20:14:03] + start 0x8A1F03C2  @ Vice City (-1102, 789, 5)
   [2026-12-10 20:14:05] ######## MARK  @ Vice City (-1101, 790, 5)
   ```
   When the mission ends, the matching `- stop 0x8A1F03C2` line follows. That tells you the right script.
4. Add it to `vise-discord-missions.ini`:
   ```ini
   [missions]
   0x8A1F03C2 = Mission name
   ```
5. Restart the game or reload VISE. When the list is done, set `log_scripts = 0`.

If several listed scripts run at once, the line further up wins, so put main missions at the top.

## 5. Places (`vise-discord-places.ini`)

The plugin recognises some places by position. Out of the box it knows the three strip clubs (**NINE1NINE**, **Jack of Hearts**, **Delights Cabaret**), the four homes and the 15 garages from the game. Without a mission running, Discord shows for example:

```
At the strip club
Jason · Delights Cabaret, Port Gellhorn · on foot
```

During a mission the first line stays with the mission, and the place moves to the second line.

To add your own place, add a line to `vise-discord-places.ini`:

```ini
My place = -1102, 789, 30, @home
```

- The format is `Name = x, y, radius, text [, interior]`.
- `interior` means the place only counts while the game says you are inside, not on the street in front.
- As text you can write your own words, or use `@strip_club`, `@home`, `@garage`, `@bar` or `@club`, which follow the language setting.
- Positions of many shops, bars and buildings are in VISE's place catalog (`plugins/vise-menu/src/world_poi_catalog.hpp` in the VISE repository).

Then reload VISE or restart the game.

For the built-in places the position comes from VISE's place catalog and the radius is a guess. If one does not trigger, adjust its position or radius.

## 6. Settings (`vise-discord.ini`)

| Key | Default | Meaning |
|---|---|---|
| `enabled` | `1` | `0` turns the plugin off |
| `app_id` | empty | your Discord Application ID (required) |
| `update_seconds` | `15` | minimum time between updates (at least 5, Discord's limit) |
| `show_character` / `show_region` / `show_vehicle` / `show_wanted` | `1` | parts of the second line |
| `timer_per_mission` | `0` | `1` = the timer restarts with each mission |
| `language` | `auto` | `auto`, `en`, `de`, `es`, `fr`, `it`, `ru` |
| `text_*` | empty | your own texts; empty = the language's text |
| `story_detection` | `1` | treat story scripts from `vise-discord-story.txt` as missions |
| `auto_learn` | `1` | write detected mission scripts into `vise-discord-missions.ini` |
| `story_min_seconds` | `20` | how long a story script must run before it counts |
| `story_settle_seconds` | `60` | story scripts running this long after loading are control scripts |
| `large_image`, `small_image_jason`, `small_image_lucia` | `title`, `jason`, `lucia` | art asset keys, empty = no image |
| `show_places` | `1` | show places from `vise-discord-places.ini` |
| `log_scripts` | `0` | script log for building the mission list |
| `mark_key` | `0x13` (Pause) | key for the log marker ([virtual-key codes](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes)) |

## 7. Building

You need Visual Studio 2022 with "Desktop development with C++".

```
build.cmd              -> build\vise-discord.asi (+ the vise-discord-* files)
tests\run-tests.cmd    -> offline tests (Discord pipe against a fake server, INI, languages, UTF-8)
```

Or with CMake: `cmake -B out -A x64 && cmake --build out --config Release`.

The `.asi` links the C runtime statically and needs only `KERNEL32` and `USER32`.

To add a language, add a `Texts` block to `src/lang.hpp` and list it in `kLanguages`. Pull requests with new languages or better translations are welcome.

## Notes

- **Not tested in the game yet.** The build, the Discord protocol (against a fake Discord server), config parsing and the language tables are tested. Game data comes from VISE natives that VISE lists as verified for build `1.0.2.1`.
- **Regions are rough.** The split comes from VISE's trainer menu and uses coordinates only.
- **Hotkeys:** none. Pause only writes a marker into the script log, and only with `log_scripts = 1`.
- **Troubleshooting:** every message goes to `vise.log` with the prefix `vise-discord:`.

## License and sources

`vise-discord` is free software under the **GNU General Public License v3.0 or later** ([LICENSE](LICENSE)), with an **attribution term** (GPLv3 section 7(b)) in [NOTICE](NOTICE): every fork, modified version or work based on it must keep the NOTICE file and name this project as its basis in its README and in the notes of every release:

> Based on vise-discord by bagelshootingvertigo (https://github.com/bagelshootingvertigo/vise-discord)

Versions up to 0.5.0 (commit ac33927) were published under the MIT License. Third-party parts keep their own licenses:

- `third_party/vise-sdk/`: VISE SDK headers, MIT, © letilav0 (<https://github.com/letilav0/VISE>, commit in `COMMIT`)
- Vehicle names and region bounds come from VISE's `vise-menu` (MIT)
- The Discord IPC protocol follows Ignition's `DiscordPresence.cs` (MIT, <https://github.com/zro-zro-zro-zro/Ignition>)
- `vise-discord-story.txt`: hashes from the game files, read with OpenRAGE v0.8.0 (GPL-3.0, <https://github.com/Two-Play/openrage>; the header format comes from its `script6.rs`). It contains no game data other than these numbers.
