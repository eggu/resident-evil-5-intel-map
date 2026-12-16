// Shared state of RE5 Intel Map. game.cpp reads the game on its update thread after each minimap draw,
// overlay.cpp draws on the render thread, main.cpp owns settings, input and the D3D9 hooks.
#pragma once
#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <cstring>
#include "geometry.h"
#include "items.h"

#define THISCALL __attribute__((thiscall))
extern const char *const kVersion;

// ---- Settings (main.cpp) ----
// Auto: Korean when Windows' UI language is Korean, else English. Korean also needs a Hangul font (korean_font()).
enum Language : uint8_t { LanguageAuto, LanguageEnglish, LanguageKorean };
// The values are the INI numbers: 0 off, 1 minimap only, 3 game view only, 5 both (2 is the old "both", read as 5).
enum MarkerDisplay : uint8_t { MarkerOff = 0, MarkerMap = 1, MarkerWorld = 3, MarkerBoth = 5 };
static const MarkerDisplay kMarkerChoices[] = {MarkerOff, MarkerMap, MarkerWorld, MarkerBoth}; // panel order
inline bool on_map(MarkerDisplay m) { return m == MarkerMap || m == MarkerBoth; }
inline bool in_world(MarkerDisplay m) { return m == MarkerBoth || m == MarkerWorld; }
enum TreasureHighlight { TreasuresOff, TreasuresNeverObtained, TreasuresNotHeld };
// Every marker group with its own display setting: the item categories, then the others. Indexes the per-group
// other-floor and close-up settings; the INI keys are those of [Categories] and [Areas].
enum Group { GroupMissingTreasure = CategoryCount, GroupRandomCrate, GroupEnemy, GroupEliteEnemy, GroupEmblem, GroupScoreStar,
             GroupTimeBonus, GroupComboBonus, GroupPartner, GroupExamine, GroupDevice, GroupCoop, GroupCount };
static const char *const groupKeys[GroupCount] = {"Weapon", "Ammo", "Recovery", "Treasure", "Key", "Special", "File", "Other",
                                                  "MissingTreasure", "RandomContainer", "Enemy", "EliteEnemy", "Emblem", "ScoreStar",
                                                  "TimeBonus", "ComboBonus", "ExtraPartner", "Examine", "Device", "Coop"};
// Parts of the chapter stats line under the minimap ([ChapterStats]); Mercenaries uses Kills and Rank.
enum StatPart { StatTime, StatAccuracy, StatKills, StatDeaths, StatRank, StatCount };
static const char *const statKeys[StatCount] = {"Time", "Accuracy", "Kills", "Deaths", "Rank"};
struct Settings {
    Settings() {
        for (int g = 0; g < GroupCount; g++)
            floorMap[g] = FloorFaded, floorWorld[g] = FloorShown, zoom[g] = g == GroupPartner;
        for (bool &part : stat)
            part = true;
    }
    // Other floors: minimap faded and game view shown, as before these settings. zoom: the game-view marker grows close up.
    FloorMode floorMap[GroupCount], floorWorld[GroupCount];
    bool zoom[GroupCount];
    float zoomDistance = 5, zoomMax = 3; // meters where the growth starts; size multiplier at 0 m
    float worldMarkerSize = 4, worldNameSize = 14, worldMarkerOpacity = 1, worldNameOpacity = 1; // game view
    bool stat[StatCount];
    // Game-view markers while the minimap is hidden (captured from the map update, only while the chapter clock runs).
    bool worldWithoutMap = false;
    bool worldNames = true; // game-view names (names: the minimap's)
    bool partnerHealthMap = true, partnerHealthWorld = true; // AI partner HP bars (the minimap one only once hurt)
    float partnerScaleMap = 1, partnerScaleWorld = 1; // AI partner arrow and HP bar size (x1: kPartnerBase times the marker size)
    bool enabled = true, names = true, offMap = true, developer = false;
    bool diagnosticLog = false; // log record changes and vanished items (finding where the game keeps treasure records)
    bool checkpoints = false, doors = false, events = false; // scenario area quads (developer settings)
    MarkerDisplay randomCrates = MarkerMap, emblems = MarkerBoth, scoreStars = MarkerBoth, missingTreasure = MarkerBoth;
    MarkerDisplay enemies = MarkerMap, eliteEnemies = MarkerMap, partners = MarkerBoth;
    MarkerDisplay timeBonus = MarkerMap, comboBonus = MarkerMap, examine = MarkerMap, devices = MarkerMap, coop = MarkerMap;
    float worldRange = 30;                   // meters
    TreasureHighlight newTreasures = TreasuresNotHeld; // treasure names in pink: kinds never obtained, or not held now
    bool fullMapMarkers = true, fullMapNames = false; // 3-1 full map (also while riding the boat): markers and their names
    bool chapterStats = true; // time, accuracy, kills and deaths of the chapter under the minimap
    bool otherFloorNames = true; // names of the faded markers on another floor (off: only this floor's names)
    bool gpsNoise = true; // keep markers while the minimap shows GPS UNAVAILABLE
    bool noiseRotate = true; // during the noise, turn the minimap so your facing points up
    float noiseZoom = 2.5f;  // minimap markers spread this much more around you during the noise
    float noiseCover = .85f; // opacity of the dark cover over the GPS UNAVAILABLE noise (0 none, 1 hides it)
    MarkerDisplay show[CategoryCount] = {MarkerMap, MarkerMap, MarkerMap, MarkerMap, MarkerMap, MarkerMap, MarkerMap, MarkerMap};
    bool show_world() const {
        for (auto mode : show)
            if (in_world(mode))
                return true;
        const MarkerDisplay others[] = {randomCrates, emblems, scoreStars, enemies, eliteEnemies, partners, missingTreasure, timeBonus,
                                        comboBonus, examine, devices, coop};
        for (auto mode : others)
            if (in_world(mode))
                return true;
        return false;
    }
    Language language = LanguageEnglish; // item names, the settings panel and the texts under the minimap
    float markerOpacity = 1, nameOpacity = 1; // minimap and in-world markers and their names (the player arrow stays opaque)
    float markerSize = 4, nameSize = 14, guiScale = 0; // guiScale 0 = the 1280x720 HUD layout at 16:9, centered like the game
};
static const float kMinMarker = 2, kMaxMarker = 20, kMinName = 8, kMaxName = 36, kMaxGuiScale = 10, kMinOpacity = .1f;
static const float kMinWorldRange = 5, kMaxWorldRange = 200; // meters
static const float kMaxNoiseZoom = 4;
static const float kMinPartnerScale = .5f, kMaxPartnerScale = 3, kPartnerBase = 2;
static const float kMinZoomDistance = 1, kMaxZoomDistance = 30, kMinZoomMax = 1, kMaxZoomMax = 5;
Settings current();
void set_settings(const Settings &s);
void save_settings();
void close_panel();
const char *panel_key_name();
void log_line(const char *line);
struct ImFont;
ImFont *korean_font(); // null when no Hangul font was found in the Windows Fonts folder
float overlay_frame_ms(); // render-thread cost of the last overlay frame
void back_buffer_size(int &width, int &height); // developer panel: compared with ImGui's display size

// ---- Memory access ----
bool readable(const void *p, size_t n);
template <typename T> static T get(const BYTE *base, unsigned offset) {
    T v;
    memcpy(&v, base + offset, sizeof v);
    return v;
}

// ---- Snapshot (game.cpp) ----
enum MarkerKind : uint8_t { KindItem, KindCrate, KindRandomCrate, KindEmblem, KindScoreStar, KindPuzzle, KindCoop, KindTimeBonus, KindEnemy, KindEliteEnemy, KindChicken };
// emblem: id = emblem number - 1 (-1 unknown); puzzle: id = the first item it still takes, more = how many others
// source: developer label for important interactions, the object's class name (game data, never freed)
struct Marker { float x, y, wx, wy, wz; int id; MarkerKind kind; bool otherFloor; uint8_t more; const char *source; uint32_t action; }; // action: developer, vtable
struct NearObject { const char *name; float distance, x, y; }; // developer list, to identify objects such as emblems
// Scenario areas (sScenario tasks): the next checkpoint, area doors and event triggers as floor quads; examine spots and
// devices (action-button message and script tasks) as icons.
enum AreaKind : uint8_t { AreaCheckpoint, AreaDoor, AreaEvent, AreaExamine, AreaDevice }; // the last two are drawn as icons
struct Area { float x[4], y[4], wx, wy, wz; AreaKind kind; bool otherFloor, besideBreakable, hitOn; int sceNo, argSceNo, boot, status, taskStatus; };
static const int kMaxMarkers = 384, kMaxObjects = 8, kMaxIds = 64, kMaxAreas = 160;
struct Snapshot {
    uint32_t captureSequence;
    float left, top, right, bottom, layoutScale, zoom, rotation; // minimap rectangle in 1280x720 HUD units
    int floor, units, markerCount, playerCount, setItemCount, hiddenCount, objectCount, idCount, areaCount, scenario, unavailable;
    float captureMs; // game-thread cost of building this snapshot
    bool mapHidden;           // captured from the map update with the minimap hidden: game-view markers only
    bool fixedMap;            // 3-1 full map: the background is fixed and only the native arrow moves (game.cpp fixed_map_state)
    bool noise;               // GPS UNAVAILABLE: markers are relative to the player
    float originX, originY;   // subtracted from minimap offsets (the player's offset while noise is shown)
    bool viewValid;           // viewProj: the camera's view * projection (geometry.h project_view)
    float viewProj[16], playerWorld[3];
    bool hasPlayer;           // developer: the local player as projected here
    float playerX, playerY, aheadX, aheadY; // aheadX/Y: a point in front of the player (facing, during GPS noise)
    int mapObjects;           // developer: distinct minimap objects drawing in the last second
    int chapter;              // 0 = 1-1, 1 = 1-2, ... (-1 unknown)
    int chapterEmblems, chapterFound, emblemTotal, emblemFoundTotal;
    int stage;                // sNNN number; BSAA emblems belong to the story stages (s1xx-s3xx, s5xx)
    int holderCount; // developer: objects with a link pair, matched to hidden container items
    int boxCount, boxesWithContent; // developer: treasure boxes, and those whose contents were read
    int scoreStars, scoreStarsHidden, scoreStarsParented; // Lost in Nightmares: shoot-to-collect score stars present here
    // The chapter so far (cGameInfo mTempChap), one entry per player; the local player's is shown.
    struct ChapterStats { bool valid, timing; int deaths, kills, shots, hits; float time; } stats[2];
    bool rankValid;           // the chapter rank so far by the game's own table (rank.h): 0 S ... 3 C, grades per category
    int rank, rankGrades[4];
    bool treasuresValid;      // treasure bits in items.h kTreasureTypes order: ever obtained (includes held), held now
    uint32_t treasuresObtained[2], treasuresHeld[2];
    int localPlayer, ownStats; // ownStats: the stats entry of the character played
    // The Mercenaries: score so far, its rank (0 = SS ... 5 = D) and the score the next rank needs (-1 at SS).
    struct Mercenaries { bool valid; int score, rank, next, kills; } merce;
    // AI partners in player slots 1-3 (slot 1: the game's own partner, whose minimap arrow the game draws; 2-3: Battle Buddy's).
    // hp <= 1 while Dying (HP +0x1364, max +0x1366, as Battle Buddy reads them).
    struct Partner { float x, y, aheadX, aheadY, world[3], head; int hp, maxHp; bool gameArrow; } partners[3]; // head: top, cm
    int partnerCount;
    Marker markers[kMaxMarkers];
    Area areas[kMaxAreas];
    NearObject objects[kMaxObjects];
    int ids[kMaxIds], idCounts[kMaxIds];
    BYTE *map;
};
inline bool treasure_is_missing(const Snapshot &s, const Settings &settings, int id) {
    const uint32_t *have = settings.newTreasures == TreasuresNotHeld ? s.treasuresHeld : s.treasuresObtained;
    return s.treasuresValid && treasure_missing(have, id);
}
inline MarkerDisplay marker_display(const Settings &s, const Snapshot &snapshot, const Marker &m) {
    switch (m.kind) {
    case KindRandomCrate: return s.randomCrates;
    case KindEmblem: return s.emblems;
    case KindScoreStar: return s.scoreStars;
    case KindPuzzle: return s.devices;
    case KindCoop: return s.coop;
    case KindTimeBonus: return s.timeBonus;
    case KindEnemy:
    case KindChicken: return s.enemies;
    case KindEliteEnemy: return s.eliteEnemies;
    case KindItem: if (m.id == kComboBonus) return s.comboBonus; break;
    case KindCrate: break;
    }
    return treasure_is_missing(snapshot, s, m.id) ? s.missingTreasure : s.show[item_category(m.id)];
}

inline Group marker_group(const Settings &s, const Snapshot &snapshot, const Marker &m) {
    switch (m.kind) {
    case KindRandomCrate: return GroupRandomCrate;
    case KindEmblem: return GroupEmblem;
    case KindScoreStar: return GroupScoreStar;
    case KindPuzzle: return GroupDevice;
    case KindCoop: return GroupCoop;
    case KindTimeBonus: return GroupTimeBonus;
    case KindEnemy:
    case KindChicken: return GroupEnemy;
    case KindEliteEnemy: return GroupEliteEnemy;
    case KindItem: if (m.id == kComboBonus) return GroupComboBonus; break;
    case KindCrate: break;
    }
    return treasure_is_missing(snapshot, s, m.id) ? GroupMissingTreasure : (Group)item_category(m.id);
}

void read_snapshot(Snapshot &out);
enum CaptureProblem { CaptureNotCalled, CaptureOk, CaptureNoViewport, CaptureNoUnits, CaptureNoPlayer };
int capture_problem();

// Item names as cells of the game's message font, in whatever language the game is running.
static const int kNameGlyphs = 40;
struct ItemName { int count; uint16_t cell[kNameGlyphs]; uint8_t advance[kNameGlyphs]; };
bool item_name(int id, ItemName &out);
BYTE *message_font_texture(); // rTexture of the message font, or null

bool game_anchors_match();
bool install_map_hook();

// ---- Overlay (overlay.cpp); draw_overlay runs between ImGui::NewFrame and ImGui::Render ----
bool overlay_wanted(bool panelOpen);
void draw_overlay(IDirect3DDevice9 *device, bool panelOpen);

unsigned photo_hud_state();
