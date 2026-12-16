# RE5 Intel Map 1.3.0

- AI partners show an HP bar: green, yellow, red, and a blinking red frame while dying. This covers the game's own partner and the second and third partners added by Battle Buddy. In the game view the arrow and the bar sit above the partner's head and grow when close. On the minimap the bar appears once the partner is hurt. In Versus only your team's AI partners are shown. They are not shown in the campaign.
- AI partners are shown on the minimap and in the game view by default, with their own size setting.
- New settings panel layout with four tabs: **Markers**, **Minimap and game view**, **Info** and **Mod**. Every marker category is set in one table.
- Marker and name size and opacity can be set separately for the minimap and the game view, and names can be turned off for each.
- Markers on another floor can be hidden, faded or shown, separately for the minimap and the game view.
- Close-up zoom: game-view markers grow as you approach them, chosen per category.
- Game-view markers sit at the middle of their object instead of a fixed height.
- Game-view markers can also stay while the minimap is hidden.
- Each part of the chapter stats line can be turned off.
- Elevators no longer show an examine marker.

To update, replace `RE5.AnnotatedMap.asi` in the game folder. Your `RE5.AnnotatedMap.ini` settings can stay; new settings use their defaults.

# RE5 Intel Map 1.2.0

- New display option **Game view only** for every marker category, and **All markers at once** in **F7 → Map** to set every category together.
- Marker and name opacity settings.
- Chapter 3-1 (Swamp): markers stay in place on the full map instead of turning and moving with you, and are drawn smaller there. Names on the full map are hidden by default, and the full-map markers can be turned off.
- Chickens appear as a white X with the enemy markers.
- Examine and interaction icons in the game view are drawn about 1 m above the floor.
- The Map tab is reorganized; options for specific chapters (GPS UNAVAILABLE, the 3-1 full map) have their own section.
- Fixed a crash that could occur when a match or stage changed.

To update, replace `RE5.AnnotatedMap.asi` in the game folder. Your `RE5.AnnotatedMap.ini` settings can stay. In the INI, marker categories now use `3` for game view only and `5` for both; `2` from older versions still means both.

# RE5 Intel Map 1.1.0

- Choose each marker category’s display mode in **F7 → Map**: off, minimap only, or minimap and game view.
- BSAA emblems, score stars and missing collection treasures appear in both views by default. Missing treasures have their own setting.
- Elite enemies use a circled red X. Ordinary and elite enemies have separate display settings.
- The second and third AI partners added by Battle Buddy appear as pink arrows in The Mercenaries and The Mercenaries Reunion.
- The Mercenaries and The Mercenaries Reunion show the team’s running kill count next to the score and rank.
- Fixed an intermittent startup conflict that could leave the Intel Map overlay unavailable when several mods were installed.
- F7 opens and closes the panel. When the mouse is outside it, game controls remain available.

To update, replace `RE5.AnnotatedMap.asi` in the game folder and keep your existing INI. The display range is now configured per category in the Map tab.

# RE5 Intel Map 1.0.2

- Fixed large framerate drops on some Windows PCs.

To update, replace `RE5.AnnotatedMap.asi` in the game folder. Your `RE5.AnnotatedMap.ini` settings can stay.

# RE5 Intel Map 1.0.1

- Fixed the game sometimes closing at startup with a "Program integrity check failed" warning, which happened more often with several mods installed.
- Map markers now fade in smoothly when the minimap appears and disappear at the same moment the minimap does.

To update, replace `RE5.AnnotatedMap.asi` in the game folder. Your `RE5.AnnotatedMap.ini` settings can stay.

# RE5 Intel Map 1.0.0

First release. Shows nearby items, containers, BSAA emblems and chapter stats on the Resident Evil 5 minimap (Steam, DX9).

- Items on the ground and fixed container contents, by category color and shape with item names (English or Korean).
- Examine spots (`?`) and puzzles, devices and co-op actions (`!`).
- BSAA emblems and score stars on the minimap, and enemies (off by default); emblems and achievement treasures also at their on-screen position.
- Chapter time, accuracy, kills, deaths and rank under the minimap (The Mercenaries: score and rank).
- Pink names for treasure kinds you do not hold now.
- Markers stay while the minimap shows GPS UNAVAILABLE: the noise is covered, and the minimap zooms in and turns with you.
- F7 settings panel; changes are saved automatically.
- Main story, Lost in Nightmares, Desperate Escape and The Mercenaries.

Requires an ASI loader (`dinput8.dll`, e.g. Ultimate ASI Loader 32-bit). Copy `RE5.AnnotatedMap.asi` and `RE5.AnnotatedMap.ini` next to `re5dx9.exe`. See the English/Korean READMEs for installation and settings.

No game files or ASI loader are included.
