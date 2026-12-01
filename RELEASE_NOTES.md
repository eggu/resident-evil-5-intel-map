# RE5 Intel Map 1.1.1

- Fixed a crash that could occur when a match or stage changed.

To update, replace `RE5.AnnotatedMap.asi` in the game folder. Your `RE5.AnnotatedMap.ini` settings can stay.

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
