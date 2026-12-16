# RE5 Intel Map — Resident Evil 5

English | [한국어](README.ko.md)

<img src="docs/logo.png" alt="RE5 Intel Map" width="320">

**RE5 Intel Map** — an ASI mod that shows nearby items and item containers on the minimap of Resident Evil 5 for PC (Steam).

- Items on the ground, and containers with their contents, are marked by category color and shape with the item name.
- Examine spots get a white `?`, and puzzles, devices and co-op actions an orange `!`.
- Emblems, score stars and missing collection treasures appear on the minimap and in the game view by default. Other marker categories default to the minimap.
- This chapter's time, accuracy, kills, deaths and rank under the minimap (The Mercenaries: team kills, score and rank).
- Markers stay while the minimap shows "GPS UNAVAILABLE": the noise is covered, and the minimap zooms in and turns with you.
- Works in the main story, Lost in Nightmares, Desperate Escape and The Mercenaries.

## Markers

| Shape | Category | Examples |
|---|---|---|
| ◆ blue | Weapon | guns, knife, grenades |
| ▲ orange | Ammo | ammunition |
| ✚ green | Recovery | herbs, first aid spray, eggs |
| ● gold | Treasure | gold and silver coins, gems, gold bars |
| ⬢ red | Key | keys, card keys |
| ▼ cyan | Special | armor, stone tablet map |
| `T` green | Time bonus | The Mercenaries: hourglass that adds time when broken |
| `C` yellow | Combo bonus | The Mercenaries: extends combo time |
| ▮ pink | File | documents |
| ✕ red | Enemy | ordinary enemies |
| ✕ white | Chicken | shown with enemies (`Enemy` setting) |
| ⊗ red | Elite enemy | e.g. Executioner, Chainsaw, Gatling Gun and Giant Majini, Guardian of Insanity, Reaper |
| ➤ pink | AI partners | Second and third Battle Buddy partners in The Mercenaries and The Mercenaries Reunion. In Versus only your team's. Not shown in the campaign. Every AI partner, including the game's own, gets an HP bar above its head: green, yellow, red, and a blinking red frame while dying. On the minimap it appears once the partner is hurt |
| □ colored square | Container (fixed item) | color and name of the item inside |
| □ white square | Container (random item) | decided when it breaks |
| ★ blue | BSAA emblem | emblems you shoot to collect; found counts appear under the minimap |
| ★ gold | Score star | Lost in Nightmares: stars you shoot to collect |

## Requirements

- Resident Evil 5 on Steam PC
- An ASI loader (`dinput8.dll`) in the game folder. If you already use RE5Fix or another `.asi` mod, you have one; otherwise see [Installing the ASI loader](#installing-the-asi-loader).

## Installing the ASI loader

Skip this if the game folder already has a `dinput8.dll` (RE5Fix and other ASI mods install it).

1. Open the Ultimate ASI Loader releases page: https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases
2. Under the latest release, download **`Ultimate-ASI-Loader.zip`** (the 32-bit one; not the `_x64` file).
3. Open the zip and copy **`dinput8.dll`** into the game folder, next to `re5dx9.exe`.

## Installation

1. Exit the game.
2. In your Steam library, right-click Resident Evil 5 and choose **Manage → Browse local files** to open the game folder (the folder with `re5dx9.exe`).
3. Download `RE5-Intel-Map-<version>.zip` from [Releases](https://github.com/eggu/resident-evil-5-intel-map/releases/latest) (`Source code` is not the mod).
4. Copy `RE5.AnnotatedMap.asi` and `RE5.AnnotatedMap.ini` from the zip into the game folder.
5. Start the game. Press **F7** to open the settings panel.

## Uninstall

Exit the game and delete `RE5.AnnotatedMap.asi`, `RE5.AnnotatedMap.ini` and `RE5.AnnotatedMap.log`. The game's own files and saves are not modified.

## Usage

- **F7** opens and closes the settings panel. While it is open, the keyboard and mouse go to the panel only while the mouse is over it, or while you type in one of its text fields; otherwise they go to the game.

## Settings (`RE5.AnnotatedMap.ini`)

Edit the INI only while the game is closed.
In the Markers tab, marker categories use `0` for off, `1` for minimap only, `3` for the game view only, and `5` for both the minimap and the game view (`2` from older versions also means both). "All markers at once" sets every category together. Game-view markers can be seen through walls.

| Key | Default | Description |
|---|---|---|
| `Enabled` | `1` | Show markers |
| `ItemNames` | `1` | Minimap item names |
| `OtherFloorNames` | `1` | Names of the faded markers on another floor |
| `EdgeArrows` | `1` | Arrows on the minimap edge for items outside it |
| `DuringGpsNoise` | `1` | Keep markers while the minimap shows "GPS UNAVAILABLE"; you appear as a green arrow |
| `NoiseCover` | `85` | How much the "GPS UNAVAILABLE" noise is covered, in percent (`100` hides it) |
| `NoiseZoom` | `2.5` | Minimap zoom while "GPS UNAVAILABLE" is shown (1–4) |
| `NoiseRotate` | `1` | Turn the minimap with you while "GPS UNAVAILABLE" is shown (facing up) |
| `WorldRange` | `30` | Range of the on-screen markers (meters, 5–200) |
| `ChapterStats` | `1` | Chapter time, accuracy, kills, deaths and rank under the minimap (The Mercenaries: team kills, score and rank) |
| `[ChapterStats]` | `1` | Each part of that line: `Time`, `Accuracy`, `Kills`, `Deaths`, `Rank` (`0` hides it) |
| `FullMapMarkers` | `1` | Show markers on the 3-1 full map, which is also shown while riding the boat. Markers there are drawn smaller |
| `FullMapNames` | `0` | Show names on the 3-1 full map |
| `MarkerSize` | `4` | Marker size (pixels at 1080p, 2–20) |
| `NameSize` | `14` | Name size (pixels at 1080p, 8–36) |
| `MarkerOpacity` | `100` | Opacity of the minimap markers, in percent (10–100) |
| `NameOpacity` | `100` | Opacity of the minimap names, in percent (10–100) |
| `WorldMarkerSize`, `WorldNameSize` | `4`, `14` | Size of the game-view markers and names (missing keys use `MarkerSize` and `NameSize`) |
| `WorldMarkerOpacity`, `WorldNameOpacity` | `100` | Opacity of the game-view markers and names (missing keys use the minimap values) |
| `WorldNames` | `1` | Game-view names (a missing key uses `ItemNames`) |
| `PartnerHealthMap`, `PartnerHealthWorld` | `1` | AI partner HP bars on the minimap and in the game view |
| `PartnerSizeMap`, `PartnerSizeWorld` | `1` | Size multiplier of the AI partner arrow and HP bar on the minimap and in the game view (0.5–3) |
| `WorldWithoutMinimap` | `0` | Show game-view markers while the minimap is hidden. They appear only while the chapter clock runs |
| `ZoomDistance`, `ZoomMax` | `5`, `3` | Close-up zoom: game-view markers grow from this distance (meters, 1–30) up to this many times (1–5) at 0 m |
| `Language` | `en` | `en`, `ko`, or `auto` (Windows language). Korean needs a Hangul font in Windows |
| `GuiScale` | `0` | `0` fits the screen. Change it only if markers do not line up with the minimap |
| Item categories | `1` | `Weapon`, `Ammo`, `Recovery`, `Treasure`, `Key`, `Special`, `File`, `Other`. A container with fixed contents follows its item category |
| Other marker categories | `1` | `RandomContainer`, `Enemy`, `EliteEnemy`, `TimeBonus`, `ComboBonus` |
| `ExtraPartner` | `5` | AI partners (minimap and game view) |
| Collection markers | `5` | `Emblem`, `ScoreStar`, `MissingTreasure`. Missing treasures follow the collection rule selected under `NewTreasures` (never obtained when highlighting is off) |
| `[Areas]` marker categories | `1` | `Examine`, `Device`, `Coop` |
| `[OtherFloorMap]`, `[OtherFloorWorld]` | `1`, `2` | Markers on another floor, per category key above, on the minimap and in the game view: `0` hidden, `1` faded, `2` shown |
| `[Zoom]` | `0` (`ExtraPartner`: `1`) | `1` makes that category's game-view marker grow when close (per category key above) |
| `NewTreasures` | `2` | Treasure names in pink. `0` off, `1` kinds never obtained, `2` kinds not held now |
| `PanelKey` | `F7` | Settings panel key (`F1`–`F24`, a letter or a digit). Restart after changing |

## Known limitations

- Supports the Steam `re5dx9.exe` (2023 update) only.
- The item in a random container is decided when it breaks, so it cannot be shown in advance.
- Items dropped by defeated enemies appear once they have dropped.
- Many names can overlap on the small minimap. Turn names off or make them smaller in the settings panel.

## Support

Open an [issue](https://github.com/eggu/resident-evil-5-intel-map/issues) with the chapter and area, the game language and a screenshot. Attaching `RE5.AnnotatedMap.log` from the game folder helps.

## Build

Requires Python 3 and i686-w64-mingw32 GCC/G++. Dear ImGui and MinHook source is included.

```sh
python3 build.py
c++ -std=c++17 -I src -I build tests/test_items.cpp -o build/test_items && build/test_items
```

Output: `dist/` (ASI, INI and the release ZIP).

## Other map mods

- [RE0 Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-0-annotated-map) — Resident Evil 0 HD REMASTER
- [RE1 Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-annotated-map) — Resident Evil (1996)
- [RE1 HD Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-hd-annotated-map) — Resident Evil HD REMASTER
- [RE2 Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-2-annotated-map) — Resident Evil 2 (1998)
- [RE3 Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-3-annotated-map) — Resident Evil 3 (1999)

## Credits and license

Created by **커트씨**. This is an unofficial fan mod, unaffiliated with Capcom. Source code is under the [MIT License](LICENSE). The logo was created with AI image generation. Licenses of the bundled libraries (Dear ImGui, MinHook) are in [THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt).
