// Game-side reading. The minimap draw (uIdMap00 0xa14a90) is hooked; after it runs, item units and item
// containers are projected with the game's own world-to-minimap function (0xa146c0) into a snapshot that
// the render thread draws. Item names come from the game's message data, so they follow the game language.
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdio>
#include "MinHook.h"
#include "geometry.h"
#include "map.h"
#include "rank.h"

static const uintptr_t kMapUpdate = 0xa16000, kMapDraw = 0xa14a90, kMapProject = 0xa146c0, kLayoutNode = 0x7c1560;
static const uintptr_t kUnitSystem = 0x12340b0, kIdSystem = 0x11b2334, kGameState = 0x11b2158;
// uOmCoin (only child uOm08fa, 30 placed in the story stages) is the shoot-to-collect BSAA emblem.
static const uintptr_t kCoinDti = 0x11f8648;
// Emblem table 0x10cb708 (count 0x10cb7bc), 6-byte entries in chapter order: u16 stage, u8 chapter, u8 set layer,
// u16 set index. An emblem object matches by stage and its +0xd50/+0xd54; its table index is the emblem number
// (0x7ba6b0). Found emblems are bits at game state + player * 0x8c74 + 0x1f8 (0x7b7890).
static const uintptr_t kEmblemTable = 0x10cb708, kEmblemCount = 0x10cb7bc;
static const unsigned kEmblemEntry = 6, kEmblemFound = 0x1f8, kRecordBlock = 0x8c74, kMaxEmblems = 64;
static const unsigned kChapterNumber = 0x273d0, kStageNumber = 0x273d8; // per-player block (cGameInfo mTempBase)
// cGameInfo mTempChap[player]: the chapter so far, both players' in each player's block (0x7b6a7d copies them,
// 0x716480 turns them into the results screen: accuracy = min(hits, shots) / shots). +0 deaths, +4 kills, +8 shots,
// +0xc hits, +0x10 play time (float), +0x14 play time counting.
static const unsigned kChapterStats = 0x273e8, kChapterStatsSize = 0x18;
// The entries go by character (0 Chris, 1 Sheva), not by player: playing Sheva alone, entry 0 is the AI Chris, who
// fires no counted shots (user report 2026-11-18). mTempBase.mStartChara (+0x273c4) is the character played.
static const unsigned kStartCharacter = 0x273c4;
// Chapter rank thresholds: 16 pointers (1-1 ... 6-3) at 0x10caf50, each to three RankRow (rank.h); time in whole seconds,
// capped at 359999 as the results screen does (0x9e83fc).
static const uintptr_t kChapterRankTables = 0x10caf50;
static const int kChapterCount = 16, kMaxRankSeconds = 359999;
// Game-mode info [[0x12340a4] + 0x1042c]: +0x58 mode (2 and 5 are The Mercenaries), +0x5cc 0 = alone, +0x79e a
// solo variant with its own table, +0x58c team kills, +0x6b8 score (+0x690 bonus added at the end, 0x7227e1). Rank tables at
// 0x10cbdd0, 6 scores each (SS, S, A, B, C, D): 0 alone (90000 60000 40000 20000 10000 0), 1 duo (150000 120000
// 80000 40000 20000 0), 2 the variant (400000 300000 150000 60000 30000 0); 0x722780 picks one, 0xc43240 ranks.
static const uintptr_t kModeHolder = 0x12340a4, kMerceRank = 0xc43240, kMerceRankTables = 0x10cbdd0;
static const unsigned kModeInfo = 0x1042c, kGameMode = 0x58, kMerceKills = 0x58c, kMerceDuo = 0x5cc, kMerceVariant = 0x79e,
                      kMerceScore = 0x6b8;
static const int kMerceRanks = 6;
typedef int(THISCALL *MerceRankFn)(BYTE *, int, int);
// Enemies: uEnemy (uCharacter) with HP at +0x1364 (s16); sAIWorld (0x11b1fcc) 0x7af9d0(unit) is the game's own check
// that a unit is in play (0xcb5dc0). Not enemies: uEmNpc and its children (Excella, Irving, Josh, BSAA soldiers,
// bystanders, corpses) and uEmAnimal's (em61-em71: chickens, bats, spiders and other wildlife, user report 2026-11-23).
static const uintptr_t kEnemyDti = 0x11f4f4c, kNpcDti = 0x11f4c10, kAnimalDti = 0x11f2ff4, kAIWorld = 0x11b1fcc, kAIKnowsUnit = 0x7af9d0;
static const unsigned kHealth = 0x1364, kRotation = 0x40; // rotation: quaternion x, y, z, w
static const uintptr_t kItemDti = 0x11f608c, kPlayerDti = 0x12031d8, kBreakDti = 0x11f7ff0, kSetInfoItemDti = 0x120bb84;
// sItem keeps the stage set list; 0x7f3dd0(layer) = count, 0x7f3d70(layer, i) = entry (+0x10 object).
static const uintptr_t kItemSystem = 0x11b2200, kSetCount = 0x7f3dd0, kSetEntry = 0x7f3d70;
// sMessage: message files at [+0x84] (0x3a0 bytes each, +0x2a8 loaded), message font rTexture at +0x2f630.
// 0x9e4380(id, &file, &msg) gives an item's name message; 0x7d6c80(message file, msg) its text.
static const uintptr_t kMessageSystem = 0x11b26f0, kItemMessage = 0x9e4380, kMessageText = 0x7d6c80;
static const unsigned kFontSets = 0x84, kFontSetSize = 0x3a0, kFontSetCount = 0x13, kFontSetLoaded = 0x2a8, kFontTexture = 0x2f630;
// sUnit: 32 move lines of 0x20 bytes, first unit at +0x2c; cUnit +0x8 next. uCoord: +0x18 parent, +0x30 position.
static const unsigned kMoveLines = 32, kLineHead = 0x2c, kLineStride = 0x20, kUnitNext = 0x8, kParent = 0x18, kPosition = 0x30;
// uItem: copy of its cItemSetInfo at +0x1a80 (ItemId +0x76), filled by 0x7be550.
static const unsigned kItemId = 0x1af6;
// cSetInfoItem: ItemId +0xe6 (its cItemSetInfo at +0x70), link to a container +0xee/+0xf0 (s16).
static const unsigned kSetItemId = 0xe6, kSetLinkA = 0xee, kSetLinkB = 0xf0;
// uOmBreak: link +0xd50/+0xd54; 0xa940a0 drops only when +0x19f4 != 0, +0xd78 == 1 and the type allows it.
static const unsigned kBreakLinkA = 0xd50, kBreakLinkB = 0xd54, kBreakDrops = 0x19f4, kBreakDropMode = 0xd78;
// uOmTreasureBox (opened with the action button; uOm088a-d, 08f0-2, 091f, 0921, 094b): same link pair as uOmBreak.
// It hides the uItem whose SetLotNo/SetNo (+0x1afe/+0x1b00) match its link (0xb43ac0) and shows it when opened
// (0xb43810). uOmCoopTreasure (two-player box) is a different class.
static const uintptr_t kTreasureBoxDti = 0x1202b18, kObjModelDti = 0x11f74cc;
// uOmUseItem: a spot that takes an item (slot, lock, crank socket); without the item it shows a message, so it also
// looks like an examine spot. Its UseItem list (MtArray +0x197c: count +0x1980, data +0x198c) holds entries with the
// item at +4 (key item low byte; 0x500 | id) and +0xa0 == 2 once satisfied (0xb45620 checks both).
static const uintptr_t kUseItemDti = 0x1202d58;
static const unsigned kUseItemCount = 0x1980, kUseItemList = 0x198c, kUseEntryItem = 0x4, kUseEntryState = 0xa0;
static const int kUseEntryDone = 2, kMaxUseEntries = 16;
// EventCheck (+0x19a0, message without the item) and EventOpen (+0x1a30, after using it) are UseEvent objects of
// 0x90 with mDo at +0x80 (0xb46da7 reads EventOpen's). With neither on, the spot does nothing: s117 keeps the 1-2
// incinerator door's Furnace key spot (0x503) that way, where only an event plays.
static const unsigned kUseCheckDo = 0x1a20, kUseOpenDo = 0x1ab0;
// Items 1 and 2 (0x501/0x502, unused "Punisher's key" entries) are door locks: one side says it is locked
// (mActType 1), the other opens it (mActType 2), or an event unlocks it. No key is taken, so they are not puzzles.
static const int kDoorLockItemMax = 2;
// Spots done together with the partner. Placed in the stages: uOmCoopDoorArea (uOmf300-f303, doors opened together,
// 35), uOmCoopJumpBroad (uOmf111/f112, boost or jump across, 19), uOmCoopBox (pushed together, 2), uOmAreaCoop and
// uOmCoopSwitch_S301 (1 each); the other classes are kept for stages read only at run time.
struct CoopClass { uintptr_t dti; const char *name; };
static const CoopClass kCoopClasses[] = {
    {0x11f8d84, "uOmCoopDoor"}, {0x11f9254, "uOmCoopJumpBroad"}, {0x11f87e4, "uOmCoopBox"}, {0x11f7580, "uOmAreaCoop"},
    {0x11f9404, "uOmCoopSwitch_S301"}, {0x11f8b84, "uOmCoopCardDoor"}, {0x11f9030, "uOmCoopGate"}, {0x11f98e4, "uOmCoopTwist"},
    {0x11f9644, "uOmCoopTreasure"}};
static const int kCoopClassCount = sizeof kCoopClasses / sizeof *kCoopClasses;
static const float kUseSpotRange = 300; // world units: an examine area this close to a use-item spot is that spot's message
// uOmJoke (uOm091e, uOm0966, uOm0969; actions cActMove/cEventMove): an object moved by an event, such as the 6-3
// boulder (s512 OM0969, 2.2 m from its examine area). Drawn as an important interaction, like a use-item spot.
static const uintptr_t kJokeDti = 0x11fd1c4;
// uOmHourGlass (uOm0100; cActWait/cActBreak): the Mercenaries time bonus, broken to add time. It has no fields of its
// own (0x1980, like uOmCoin), so it is drawn while its unit exists.
static const uintptr_t kHourGlassDti = 0x11fcac0;
// uOmSwitch (uOm08bc, uOm08f3, uOm0944, uOm0927_Crane, uOmSwitch3, uOmSwitchPulley): switches and levers, some worked
// together with the partner (the 5-3 pair, user report 2026-11-22). Its actions include cActDisable (vtable 0x1011d0c);
// an object's current action is at +0x10f8 (seen on enemies and object code such as 0xb56423), so a disabled switch is
// not drawn. The action's vtable is shown to the developer for every object drawn as an important interaction.
static const uintptr_t kSwitchDti = 0x1202048, kSwitchDisabledAction = 0x1011d0c;
static const unsigned kCurrentAction = 0x10f8;
// A breakable object that gives no item (a door or barricade to destroy): an examine area this close to one is its
// "it won't open" message, so it is drawn as an important interaction (Desperate Escape).
// Doors (uOmDoor and its uOmDoorClassic children, uOm0202_Door): an examine area at one is the door's own message
// ("locked", "won't open from this side"), not something to examine, so it is not drawn.
static const uintptr_t kDoorDti = 0x11fb2fc, kDoor0202Dti = 0x12019c8;
// Elevators and lifts (uOmElevator and its uOm08b*/S203/S303/S309 children, uOm0892_Lift): the examine area at one is
// the ride or call button and shows no message (user report 2026-12-16), so it is skipped like a door's.
static const uintptr_t kElevatorDti = 0x11fbbd8, kLiftDti = 0x11ff2c8;
static const unsigned kItemLinkA = 0x1afe, kItemLinkB = 0x1b00, kItemSetType = 0x1afc;
// SetType 7: an item broken by a shot instead of picked up (0xa7a60b). Only the Lost in Nightmares score stars
// (0x428/0x429, 21 placed in s700-s706) use it; the achievement asks for 18.
static const uint16_t kSetTypeShoot = 7;
// SetType 5: an item hanging on a wall or ceiling until shot down (20 gems in the story stages and the s113 port key).
// It stays a hidden unit at its place until then (0x7c026a keeps SetType 4-7); fallen, it is shown like any item.
static const uint16_t kSetTypeShootDown = 5;
// SetType 4: an item a script shows later. The one treasure among them, the 4-1 Ruby (Pear) in a skeleton's hand, is
// taken by examining it (user report 2026-11-23); key items of this type appear only after their puzzle, so stay hidden.
static const uint16_t kSetTypeScripted = 4;
// Score stars and BSAA emblems hang high, some just under the ceiling, and a floor starts below the next storey's
// walking surface (mid-stair), so their own height reads as the floor above. Their floor is taken this far below.
// ponytail: fixed margin; one placed lower than this above an upper floor would read as the floor below.
static const float kHangingMargin = 200; // world units (cm)
// uItem shown state: [+0x1b20] + 0xc, written by 0xa75bb0 (show/hide 0xa783f0). The partner AI skips an item whose
// pointer is null or byte is 0 (0xcae209); hidden units are box contents and set variants not placed this time.
static const unsigned kItemShow = 0x1b20, kShowByte = 0xc;
// uIdMap00 fields read by its draw function; +0x6e8 floor table (geometry.h).
// +0x19b8: set by the update 0xa16000 in several states (the draw then returns early), so it is only reported to
// the developer overlay; it is not a reliable "GPS unavailable" signal.
static const unsigned kMapUnavailable = 0x19b8;
// +0x18 shown; +0x1c "GPS UNAVAILABLE" noise: the update animates the noise and returns before moving the map
// center or calling the draw (0xa16486), so markers are then placed relative to the player instead.
static const unsigned kMapShown = 0x18, kMapNoise = 0x1c;
static const unsigned kMapViewport = 0x30, kMapLayout = 0x24, kMapFloor = 0x19a0, kMapZoom = 0x6e0, kMapRotation = 0x604, kMapFloors = 0x6e8;
// Local player: game state +0x20 player number, pawn +0x2d9c its number.
static const unsigned kPlayerNumber = 0x20, kPawnNumber = 0x2d9c, kController = 0x2da8;
// sScenario [0x11e8660]: per task type t the loaded node is [+0xd4 + t*4] (0x7f08d8); node +8 count, +0x14 tasks.
// Task: +4 Param, +8 hit object (+0x14 Shape), +0xc Arg. Param: +4 type, +8 boot, +0x14 scenario number,
// +0x38 status. CHP/AreaJump Arg +0x38 scenario number. Box shape: corners +0x20/+0x30/+0x40/+0x50 (x, y, z).
// Current scenario number: game state + player * 0x5940 + 0x273e0 (0x803070).
static const uintptr_t kScenarioSystem = 0x11e8660;
static const unsigned kScenarioNodes = 0xd4, kNodeCount = 0x8, kNodeTasks = 0x14, kMaxTasks = 1024;
static const unsigned kTaskParam = 0x4, kTaskHit = 0x8, kHitShape = 0x14, kTaskArg = 0xc;
// The hit object is a cAreaHit (0x80, constructor 0xbe5b10): +0xc on (1 when made), +0x14 the shape. Story scripts
// switch areas off and on (cFSMOrder::ScenarioAreaHit by task type and number), so an examine spot the story has not
// opened yet is off; action-button areas that are off are not drawn (user report 2026-11-18).
static const unsigned kHitOn = 0xc;
// Param mSceNo on an action-button task: 99999 = any time; otherwise the scenario number it opens at (s117 #16 opens
// at 1540 and was shown at 1522 with nothing to press, user report 2026-11-18). Task +0x1c is cScenarioArg::mStatus
// at run time, shown to the developer while the 99999 spots that do nothing are worked out.
static const int kAnyScenario = 99999;
static const unsigned kTaskStatus = 0x1c;
// Task status bits (cScenarioArg accessors 0xcbf3c0-0xcbf447): it starts as Param mStatus (0xcbf0e0). 0x4 = off (the
// no-item areas 0x7bdbd6 and the hit test 0x97ece5 skip such a task; shared 5-2/5-3 places keep 5-2's examine spots
// with it, user report 2026-11-20), 0x2 = end asked, 0x20 = ended (0x7f0a11), 0x8 = already used (hit memory, 0x7f0070).
static const int kTaskOffBits = 0x2 | 0x4 | 0x8 | 0x20;
static const unsigned kParamType = 0x4, kParamBoot = 0x8, kParamSceNo = 0x14, kParamStatus = 0x38, kArgSceNo = 0x38;
static const unsigned kBoxCorners = 0x20, kBoxCornerStride = 0x10, kPlayerBlock = 0x5940, kScenarioNumber = 0x273e0;
enum TaskType { TaskEvent = 0, TaskDoor = 1, TaskMessage = 3, TaskCheckpoint = 5, TaskScript = 6 };
// mBootType 5 = started with the action button (every door task); message tasks booted so are examine spots,
// script (rAIFSM) tasks booted so are devices such as switches and puzzle slots.
static const int kBootActionButton = 5;
static const float kNearObjectRange = 2000; // world units (cm), developer object list only
static const int kMaxSetItems = 512, kNameIds = 0x800;
static const uint16_t kMessageControl = 0x400;

struct Anchor { uintptr_t address; unsigned size; const char *bytes; };
static const Anchor anchors[] = {
    {0xa14a90, 12, "\x55\x8b\xec\x83\xe4\xf0\x81\xec\x64\x01\x00\x00"},
    {0xa14aa0, 7, "\x80\xbe\xb8\x19\x00\x00\x00"},
    {0xa16000, 12, "\x55\x8b\xec\x83\xe4\xf0\x83\xec\x54\x53\x56\x8b"},
    {0xa1600d, 4, "\x80\x7e\x18\x00"},
    {0xa16486, 4, "\x80\x7e\x1c\x00"},
    {0x7ba71e, 6, "\x39\x35\xbc\xb7\x0c\x01"},
    {0xa16805, 12, "\x8b\x11\x8b\x52\x38\x6a\xff\x8d\x44\x24\x34\x50"},
    {0x7ba730, 4, "\x0f\xb7\x57\xfc"},
    {0x7ba73a, 4, "\x0f\xb6\x47\xff"},
    {0x7ba744, 3, "\x0f\xb7\x0f"},
    {0x7b78d5, 8, "\x85\xac\x86\xf8\x01\x00\x00\x74"},
    {0x7b7872, 5, "\xb9\x0a\xb7\x0c\x01"},
    {0xa99842, 12, "\x8b\x86\x54\x0d\x00\x00\x8b\x8e\x50\x0d\x00\x00"},
    {0xa146c0, 12, "\x55\x8b\xec\x83\xe4\xf0\x0f\x57\xd2\x83\xec\x64"},
    {0x7c1560, 12, "\x8b\x44\x24\x04\x83\xf8\x5c\x56\x73\x08\x8b\x74"},
    {0xa14ad1, 6, "\x8b\x0d\x34\x23\x1b\x01"},
    {0xa15859, 6, "\x8b\x83\xe8\x06\x00\x00"},
    {0x42857f, 5, "\xa1\xb0\x40\x23\x01"},
    {0x454f04, 5, "\xa1\xd4\x45\x23\x01"},
    {0x455015, 3, "\x8b\x43\x34"},
    {0xa940a0, 12, "\x80\xb9\xf4\x19\x00\x00\x00\x74\x2e\x83\xb9\x78"},
    {0x7f3dd0, 12, "\x8a\x44\x24\x04\x0f\xb6\xd0\x3b\x51\x60\x73\x1f"},
    {0x7f3d70, 12, "\x8a\x44\x24\x04\x0f\xb6\xd0\x3b\x51\x60\x56\x73"},
    {0x7bebcc, 17, "\x83\xbf\x50\x0d\x00\x00\x00\x7c\x1e\x83\xbf\x54\x0d\x00\x00\x00\x7c"},
    {0x7bec37, 7, "\x0f\xb7\x83\xe6\x00\x00\x00"},
    {0x7bec4f, 7, "\x0f\xbf\x8b\xee\x00\x00\x00"},
    {0x7bec62, 7, "\x0f\xbf\x93\xf0\x00\x00\x00"},
    {0x9e4380, 12, "\x8b\x44\x24\x04\x3d\x00\x10\x00\x00\x73\x40\x3d"},
    {0x7d6c80, 12, "\x56\x57\x8b\x7c\x24\x0c\x8b\xc7\xc1\xe8\x10\x74"},
    {0x7ddfcb, 15, "\x8b\x8d\x84\x00\x00\x00\x0f\xb6\xc2\x69\xc0\xa0\x03\x00\x00"},
    {0x7de1b3, 7, "\x80\xbe\xa8\x02\x00\x00\x01"},
    {0x727713, 12, "\x8b\x15\xf0\x26\x1b\x01\x89\x82\x30\xf6\x02\x00"},
    {0x7c0fc6, 7, "\x0f\xb6\x93\x9c\x2d\x00\x00"},
    {0x80309f, 7, "\x8b\x84\x01\xe0\x73\x02\x00"},
    {0x7f08d8, 7, "\x89\xb4\x88\xd4\x00\x00\x00"},
    {0x7efebe, 6, "\x89\x35\x60\x86\x1e\x01"},
    {0xcbf180, 4, "\x8b\x41\x04\xc3"},
    {0xcbf330, 4, "\x8b\x41\x0c\xc3"},
    {0xcbf210, 12, "\x8b\x41\x08\x85\xc0\x75\x01\xc3\x8b\x40\x14\xc3"},
    {0xbebb10, 8, "\x8b\x44\x24\x04\xd9\x41\x20\xd9"},
};
bool game_anchors_match() {
    for (const Anchor &a : anchors)
        if (!readable((void *)a.address, a.size) || memcmp((void *)a.address, a.bytes, a.size))
            return false;
    return true;
}

typedef void(THISCALL *MapDrawFn)(BYTE *);
static MapDrawFn originalMapUpdate;
typedef void(THISCALL *MapProjectFn)(BYTE *, float, float, float *, float *);
typedef BYTE *(THISCALL *LayoutNodeFn)(void *, int, int);
typedef int(THISCALL *SetCountFn)(void *, int);
typedef BYTE *(THISCALL *SetEntryFn)(void *, int, int);
typedef bool(__stdcall *ItemMessageFn)(int, int *, int *);
typedef const uint16_t *(THISCALL *MessageTextFn)(BYTE *, int);
static MapDrawFn originalMapDraw;

static SRWLOCK snapshotLock = SRWLOCK_INIT;
static Snapshot snapshot;
void read_snapshot(Snapshot &out) {
    AcquireSRWLockShared(&snapshotLock);
    out = snapshot;
    ReleaseSRWLockShared(&snapshotLock);
}

// DTI from the class's getDTI (vtable slot 4: mov eax, imm32; ret).
static BYTE *object_dti(BYTE *object) {
    BYTE *vtable = get<BYTE *>(object, 0);
    if (!readable(vtable + 0x10, 4))
        return nullptr;
    BYTE *f = get<BYTE *>(vtable, 0x10);
    if (!readable(f, 6) || f[0] != 0xb8 || f[5] != 0xc3)
        return nullptr;
    BYTE *dti = get<BYTE *>(f, 1);
    return readable(dti, 0x24) ? dti : nullptr;
}
static bool derives_from(BYTE *dti, uintptr_t base) {
    for (int depth = 0; dti && depth < 24; depth++, dti = readable(dti, 0x14) ? get<BYTE *>(dti, 0x10) : nullptr)
        if ((uintptr_t)dti == base)
            return true;
    return false;
}
static const char *dti_name(BYTE *dti) {
    const char *name = get<const char *>(dti, 4);
    return readable(name, 8) ? name : "";
}

// ---- Item names ----
static ItemName names[kNameIds];
static volatile LONG nameState[kNameIds]; // 0 unknown, 1 ready, 2 no name
static DWORD nameRetry[kNameIds];         // game thread only: when to try again after the message data was not ready
enum NameLoad { NameReady, NameMissing, NameNotReady };
static const DWORD kNameRetryMs = 1000;
static BYTE *message_system() { return readable((void *)kMessageSystem, 4) ? *(BYTE **)kMessageSystem : nullptr; }
// Text of one message as glyph cells. Messages are 0x401, then (glyph code, advance) pairs. Code 0 with a value
// of 0x400 or more is a control (0x42c ends the text); code 0 with a smaller value is glyph cell 0, the digit "0".
static bool read_message(BYTE *file, int msg, ItemName &n) {
    const uint16_t *p = ((MessageTextFn)kMessageText)(file, msg & 0xffff);
    if (!readable(p, 4))
        return false;
    if (p[0] == 0x42c)
        p += 2;
    if (readable(p, 2) && p[0] == 0x401)
        p++;
    n.count = 0;
    for (; n.count < kNameGlyphs && readable(p, 4) && !(p[0] == 0 && p[1] >= kMessageControl); p += 2, n.count++) {
        n.cell[n.count] = p[0] >> 1;
        n.advance[n.count] = p[1] > 0xff ? 0xff : (uint8_t)p[1];
    }
    return n.count > 0;
}
// As the game draws an item name (0x9e4470): 0x9e4380 gives (file, msg); the message file is
// sMessage[+0x84] + file * 0x3a0 (loaded when +0x2a8 == 1), and 0x7d6c80(file object, msg) returns its text.
static NameLoad load_name(int id, ItemName &n) {
    int file = 0, msg = 0;
    BYTE *system = message_system();
    if (!readable(system, kFontSets + 4))
        return NameNotReady;
    if (!((ItemMessageFn)kItemMessage)(id, &file, &msg) || file < 0 || file >= (int)kFontSetCount)
        return NameMissing;
    BYTE *object = get<BYTE *>(system, kFontSets) + file * kFontSetSize;
    if (!readable(object, kFontSetSize) || get<BYTE>(object, kFontSetLoaded) != 1)
        return NameNotReady;
    return read_message(object, msg, n) ? NameReady : NameMissing;
}
static void cache_name(int id) {
    DWORD now = GetTickCount();
    if (id < 0 || id >= kNameIds || nameState[id] || (nameRetry[id] && (LONG)(now - nameRetry[id]) < 0))
        return;
    if (item_category(id) == CatFile) // ponytail: file titles are in mes_file, mapping not found yet; marker only
        return void(InterlockedExchange(&nameState[id], 2));
    NameLoad result = load_name(id, names[id]);
    if (result == NameNotReady)
        nameRetry[id] = now + kNameRetryMs;
    else
        InterlockedExchange(&nameState[id], result == NameReady ? 1 : 2);
}
bool item_name(int id, ItemName &out) {
    if (id < 0 || id >= kNameIds || nameState[id] != 1)
        return false;
    std::atomic_thread_fence(std::memory_order_acquire); // names[id] was written before its state was published
    out = names[id];
    return true;
}
BYTE *message_font_texture() {
    BYTE *system = message_system();
    return system && readable(system + kFontTexture, 4) ? get<BYTE *>(system, kFontTexture) : nullptr; // probe only the field
}

// ---- Capture ----
static void note_id(Snapshot &s, int id) {
    for (int i = 0; i < s.idCount; i++)
        if (s.ids[i] == id)
            return void(s.idCounts[i]++);
    if (s.idCount < kMaxIds) {
        s.ids[s.idCount] = id;
        s.idCounts[s.idCount++] = 1;
    }
}
static void log_new_id(int id, const char *name) {
    static bool seen[0x1000];
    if (id < 0 || id >= 0x1000 || seen[id])
        return;
    seen[id] = true;
    char line[96];
    snprintf(line, sizeof line, "Item %03x seen: class %s, category %s", id, name, categoryNames[item_category(id)]);
    log_line(line);
}

// ---- Developer: where does the game remember which treasures were ever taken? ----
// While the diagnostic log is on ([Debug] DiagnosticLog), each player's record block (game state + player * 0x8c74, the BSAA emblem bits
// are at +0x1f8 in it) and cGameInfo (+0x23210, 0x5940) are compared with the previous frame; changed dwords go to the
// log (at most 4 times per dword, so counters stop after a few lines), with the item units that vanished that frame.
static const unsigned kGameInfo = 0x23210, kGameInfoSize = 0x5940;
static const int kMaxDiffsPerWord = 4, kMaxDiffLines = 4000, kMaxWatchedItems = 512;
struct WatchedBlock {
    const char *name;
    unsigned size;
    uint32_t copy[kRecordBlock / 4];
    uint8_t changes[kRecordBlock / 4];
    const BYTE *source;
};
static WatchedBlock recordWatch{"record", kRecordBlock, {}, {}, nullptr}, infoWatch{"gameinfo", kGameInfoSize, {}, {}, nullptr};
static int diffLines;
static bool diff_block(WatchedBlock &w, const BYTE *at) {
    if (!readable(at, w.size))
        return false;
    if (w.source != at) { // first frame, or another player / block: start over
        w.source = at;
        memcpy(w.copy, at, w.size);
        memset(w.changes, 0, sizeof w.changes);
        return false;
    }
    if (!memcmp(w.copy, at, w.size))
        return false;
    bool logged = false;
    for (unsigned i = 0; i < w.size / 4; i++) {
        uint32_t now = get<uint32_t>(at, i * 4);
        if (now == w.copy[i])
            continue;
        if (w.changes[i] < kMaxDiffsPerWord && diffLines < kMaxDiffLines) {
            char line[96];
            snprintf(line, sizeof line, "diff %s+0x%x: %08x -> %08x (set %08x)", w.name, i * 4, w.copy[i], now, now & ~w.copy[i]);
            log_line(line);
            diffLines++, logged = true;
        }
        if (w.changes[i] < 255)
            w.changes[i]++;
        w.copy[i] = now;
    }
    return logged;
}
static BYTE *game_state();
struct WatchedItem { const BYTE *unit; int id; };
static WatchedItem watchedItems[kMaxWatchedItems], lastItems[kMaxWatchedItems];
static int watchedItemCount, lastItemCount;
static void watch_item(const BYTE *unit, int id) {
    if (watchedItemCount < kMaxWatchedItems)
        watchedItems[watchedItemCount++] = WatchedItem{unit, id};
}
static void record_diagnostics() {
    for (int i = 0; i < lastItemCount; i++) { // items gone since the last frame: picked up, or out of the loaded area
        bool still = false;
        for (int j = 0; j < watchedItemCount && !still; j++)
            still = watchedItems[j].unit == lastItems[i].unit;
        if (!still && diffLines < kMaxDiffLines) {
            char line[64];
            snprintf(line, sizeof line, "item gone: %03x", lastItems[i].id);
            log_line(line);
            diffLines++;
        }
    }
    memcpy(lastItems, watchedItems, watchedItemCount * sizeof *watchedItems);
    lastItemCount = watchedItemCount;
    watchedItemCount = 0;
    BYTE *state = game_state();
    if (!readable(state, kPlayerNumber + 4))
        return;
    int player = get<int>(state, kPlayerNumber);
    if (player < 0 || player > 1)
        return;
    diff_block(recordWatch, state + player * kRecordBlock);
    diff_block(infoWatch, state + player * kPlayerBlock + kGameInfo);
}

// Viewport rectangle in 1280x720 layout units, as computed at the start of 0xa14a90.
static bool map_viewport(BYTE *map, Snapshot &s) {
    BYTE *view = get<BYTE *>(map, kMapViewport);
    void *ids = readable((void *)kIdSystem, 4) ? *(void **)kIdSystem : nullptr;
    if (!readable(view, 0x58) || !readable(ids, 4))
        return false;
    BYTE *node = ((LayoutNodeFn)kLayoutNode)(ids, get<int>(map, kMapLayout), 0x2a);
    if (!readable(node, 0x74))
        return false;
    float scale = get<float>(node, 0x70);
    int l = get<int>(view, 0x14), t = get<int>(view, 0x18), r = get<int>(view, 0x1c), b = get<int>(view, 0x20);
    s.layoutScale = scale;
    s.left = (l + get<float>(view, 0x50)) * scale + get<float>(node, 0x50);
    s.top = (t + get<float>(view, 0x54)) * scale + get<float>(node, 0x54);
    s.right = s.left + (r - l) * scale;
    s.bottom = s.top + (b - t) * scale;
    return std::isfinite(s.left) && std::isfinite(s.top) && s.right > s.left && s.bottom > s.top;
}
// World position as the minimap code reads it (0xa16805): virtual +0x38 (out, joint -1). For an object riding on
// another (the player on a boat) the coordinates at +0x30 are relative to the parent, so they are only a fallback.
typedef const float *(THISCALL *WorldPositionFn)(const BYTE *, float *, int);
static const unsigned kWorldPositionVirtual = 0x38;
static void world_position(const BYTE *unit, float out[3]) {
    const float *p = nullptr;
    BYTE *vtable = get<BYTE *>(unit, 0);
    if (readable(vtable + kWorldPositionVirtual, 4)) {
        void *fn = get<void *>(vtable, kWorldPositionVirtual);
        alignas(16) float buffer[4] = {};
        if (fn && (uintptr_t)fn >= 0x401000 && (uintptr_t)fn < 0xf4a000) // game code only
            p = ((WorldPositionFn)fn)(unit, buffer, -1);
        if (readable(p, 12) && std::isfinite(p[0]) && std::isfinite(p[2])) {
            out[0] = p[0], out[1] = p[1], out[2] = p[2];
            return;
        }
    }
    out[0] = get<float>(unit, kPosition), out[1] = get<float>(unit, kPosition + 4), out[2] = get<float>(unit, kPosition + 8);
}
// The full map (3-1 default view): the map update (0xa16000) leaves the background still and moves the player arrow to
// the floor's (+0x14, +0x18) offset plus the player's map pixel (0xa16723-0xa16737), so a point sits at that offset
// plus its own map pixel, with no turn and no recentering. The map pixel is the first half of 0xa146c0 (floor table
// entry at +0x6e8 + floor * 0x20: +0xc/+0x10 origin, +0x14/+0x18 size; floor object ints +0x24..+0x30 the pixel box).
// Mode +0x19b4 != 0 with +0x19b8 != 0 is that state; with +0x19b8 == 0 the arrow stays centered and the map turns.
static const unsigned kMapMode = 0x19b4, kFloorOffsetX = 0x14, kFloorOffsetY = 0x18, kFloorBox = 0x24;
static const int kStageSwamp = 5; // chapter 3-1
static bool full_map_point(BYTE *map, float wx, float wz, float &x, float &y) {
    int floor = get<int>(map, kMapFloor);
    BYTE *table = get<BYTE *>(map, kMapFloors), *object = floor >= 0 && floor < 8 ? get<BYTE *>(map, 0x6ec + floor * 4) : nullptr;
    float px = 0, py = 0;
    if (object && table) {
        if (!readable(object, kFloorBox + 16) || !readable(table + floor * 0x20, 0x20))
            return false;
        const BYTE *entry = table + floor * 0x20;
        float width = (float)(get<int>(object, kFloorBox + 8) - get<int>(object, kFloorBox)),
              height = (float)(get<int>(object, kFloorBox + 12) - get<int>(object, kFloorBox + 4));
        px = (wx - get<float>(entry, 0xc)) / get<float>(entry, 0x14) * width;
        py = (wz - get<float>(entry, 0x10)) / get<float>(entry, 0x18) * height;
    }
    if (object) {
        px += (float)get<int>(object, kFloorOffsetX);
        py += (float)get<int>(object, kFloorOffsetY);
    }
    x = px, y = py;
    return std::isfinite(x) && std::isfinite(y);
}
static void project_xz(BYTE *map, const Snapshot &s, float wx, float wz, float &x, float &y) {
    float dx = 0, dy = 0;
    if (s.mapHidden) { // no minimap to place on, and its projection is not called in a state it was never seen in
        x = y = 0;
        return;
    }
    if (s.fixedMap && full_map_point(map, wx, wz, dx, dy)) {
        x = (s.left + s.right) / 2 + dx * s.layoutScale;
        y = (s.top + s.bottom) / 2 + dy * s.layoutScale;
        return;
    }
    ((MapProjectFn)kMapProject)(map, wx, wz, &dx, &dy);
    x = (s.left + s.right) / 2 + (dx - s.originX) * s.layoutScale;
    y = (s.top + s.bottom) / 2 + (dy - s.originY) * s.layoutScale;
}
static void project(BYTE *map, const Snapshot &s, const BYTE *unit, float &x, float &y) {
    float w[3];
    world_position(unit, w);
    project_xz(map, s, w[0], w[2], x, y);
}
static constexpr MarkerKind enemy_marker_kind(uintptr_t dti) {
    switch (dti) {
    case 0x11eabc8: // uEm20: Executioner Majini
    case 0x11eaa18: // uEm21: heavy Majini variant
    case 0x11eb2ac: // uEm26: Executioner variant
    case 0x11eb2d0: // uEm27: Guardian of Insanity
    case 0x11eb2f4: // uEm22: Chainsaw Majini
    case 0x11ea9f4: // uEm23: Gatling Gun Majini
    case 0x11ea988: // uEm24: Giant Majini
    case 0x11ec8f8: // uEm34: Reaper
        return KindEliteEnemy;
    case 0x11ef6ac: // uEm62: chicken (uEmAnimal; the developer list beside two chickens, 1-1/1-2 village, 2026-12-03)
        return KindChicken;
    default:
        return KindEnemy;
    }
}
static_assert(enemy_marker_kind(0x11eabc8) == KindEliteEnemy && enemy_marker_kind(0x11eb2f4) == KindEliteEnemy &&
              enemy_marker_kind(0x11ea8d4) == KindEnemy && enemy_marker_kind(0) == KindEnemy &&
              enemy_marker_kind(0x11ef6ac) == KindChicken);

static bool enemy_alive(BYTE *unit, BYTE *dti, bool chicken) { // other wildlife stays off the map
    typedef bool(THISCALL * KnowsFn)(void *, BYTE *);
    BYTE *world = readable((void *)kAIWorld, 4) ? *(BYTE **)kAIWorld : nullptr;
    return world && !derives_from(dti, kNpcDti) && (chicken || !derives_from(dti, kAnimalDti)) && readable(unit + kHealth, 2) &&
           get<int16_t>(unit, kHealth) > 0 && ((KnowsFn)kAIKnowsUnit)(world, unit);
}
// A point 1 m ahead of the unit, projected: its facing is the local +Z axis turned by the rotation quaternion.
static void project_ahead(BYTE *map, const Snapshot &s, const BYTE *unit, float &x, float &y) {
    float w[3];
    world_position(unit, w);
    float qx = get<float>(unit, kRotation), qy = get<float>(unit, kRotation + 4), qz = get<float>(unit, kRotation + 8),
          qw = get<float>(unit, kRotation + 12);
    float fx, fz;
    facing_xz(qx, qy, qz, qw, fx, fz);
    project_xz(map, s, w[0] + fx * 100, w[2] + fz * 100, x, y);
}
// sCamera: viewport i at +0x30 + i * 0x5e0 with the view matrix at +0x130 and the projection at +0x170 (0x46ed18 ->
// 0x45f3d0). ponytail: viewport 0 only (single screen); split screen would need the player's viewport.
static const uintptr_t kCameraSystem = 0x123457c;
static const unsigned kViewport = 0x30, kViewMatrix = 0x130, kProjectionMatrix = 0x170;
static void read_view(Snapshot &s) {
    BYTE *camera = readable((void *)kCameraSystem, 4) ? *(BYTE **)kCameraSystem : nullptr;
    BYTE *view = camera ? camera + kViewport : nullptr;
    if (!readable(view + kViewMatrix, 0x80))
        return;
    multiply4((const float *)(view + kViewMatrix), (const float *)(view + kProjectionMatrix), s.viewProj);
    s.viewValid = true;
    for (float v : s.viewProj)
        s.viewValid &= std::isfinite(v);
}
static bool other_floor_at(BYTE *map, const Snapshot &s, float height) {
    BYTE *table = get<BYTE *>(map, kMapFloors);
    if (!readable(table, kFloorEntry * (kMaxFloors + 1)))
        return false;
    return floor_for_height(table, height) != s.floor;
}

// ---- Scenario areas ----
static BYTE *game_state() { return readable((void *)kGameState, 4) ? *(BYTE **)kGameState : nullptr; }
static int scenario_number() {
    BYTE *state = game_state();
    if (!readable(state, kPlayerNumber + 4))
        return -1;
    unsigned at = get<int>(state, kPlayerNumber) * kPlayerBlock + kScenarioNumber;
    return readable(state + at, 4) ? get<int>(state, at) : -1;
}
// Area shapes (class names AHShape*). AHShapeBox: four world corners at +0x20/+0x30/+0x40/+0x50.
// AHShapeBoxRotate: center +0x20, corners +0x30..+0x60 as offsets from the center, rotation (radians) +0x70,
// of which the Y angle (+0x74) turns the floor quad. Other shapes are not drawn; each class is logged once.
enum ShapeKind { ShapeOther, ShapeBox, ShapeBoxRotate };
static ShapeKind shape_kind(BYTE *shape) {
    BYTE *dti = object_dti(shape);
    const char *name = dti ? dti_name(dti) : "";
    static const char *logged[16];
    static int loggedCount;
    bool known = false;
    for (int i = 0; i < loggedCount; i++)
        known |= logged[i] == name;
    if (!known && loggedCount < 16) {
        logged[loggedCount++] = name;
        char line[96];
        snprintf(line, sizeof line, "Area shape class: %s", *name ? name : "(unknown)");
        log_line(line);
    }
    return !strcmp(name, "AHShapeBoxRotate") ? ShapeBoxRotate : !strcmp(name, "AHShapeBox") ? ShapeBox : ShapeOther;
}
static const unsigned kRotateCenter = 0x20, kRotateCorners = 0x30, kRotateAngleY = 0x74;
static const float kMaxAreaSide = 20000; // world units (cm); longer sides mean the shape was misread

// Floor quad of a task's box shape, projected; false when the task has no usable box.
static bool task_area(BYTE *map, const Snapshot &s, BYTE *task, Area &a, float &centerX, float &centerZ) {
    BYTE *hit = get<BYTE *>(task, kTaskHit), *shape = readable(hit, kHitShape + 4) ? get<BYTE *>(hit, kHitShape) : nullptr;
    if (!readable(shape, kRotateAngleY + 4))
        return false;
    ShapeKind kind = shape_kind(shape);
    if (kind == ShapeOther)
        return false;
    bool rotated = kind == ShapeBoxRotate;
    unsigned corners = rotated ? kRotateCorners : kBoxCorners;
    float cx = rotated ? get<float>(shape, kRotateCenter) : 0, cy = rotated ? get<float>(shape, kRotateCenter + 4) : 0,
          cz = rotated ? get<float>(shape, kRotateCenter + 8) : 0, angle = rotated ? get<float>(shape, kRotateAngleY) : 0;
    float c = std::cos(angle), sn = std::sin(angle), height = 0, px = 0, pz = 0;
    centerX = centerZ = 0;
    for (int i = 0; i < 4; i++) {
        const BYTE *corner = shape + corners + i * kBoxCornerStride;
        float lx = get<float>(corner, 0), ly = get<float>(corner, 4), lz = get<float>(corner, 8);
        float wx = cx + lx * c + lz * sn, wz = cz - lx * sn + lz * c, wy = cy + ly;
        if (!std::isfinite(wx) || !std::isfinite(wz) || std::fabs(wx) > 1e6f || std::fabs(wz) > 1e6f)
            return false;
        if (i && std::hypot(wx - px, wz - pz) > kMaxAreaSide)
            return false;
        px = wx, pz = wz;
        project_xz(map, s, wx, wz, a.x[i], a.y[i]);
        height += wy / 4;
        centerX += wx / 4, centerZ += wz / 4;
    }
    a.wx = centerX, a.wy = height, a.wz = centerZ;
    a.otherFloor = other_floor_at(map, s, height);
    return true;
}
// World x/z of objects that decide what an examine area next to them is (see capture_areas).
struct Spots {
    static const int kMax = 128;
    float xz[kMax][2];
    int count;
    void add(const BYTE *unit) {
        if (count >= kMax)
            return;
        float w[3];
        world_position(unit, w);
        xz[count][0] = w[0], xz[count++][1] = w[2];
    }
    bool close_to(float x, float z) const {
        for (int i = 0; i < count; i++)
            if (std::hypot(xz[i][0] - x, xz[i][1] - z) < kUseSpotRange)
                return true;
        return false;
    }
};
// use: use-item spots and moving objects (drawn as important); breaks: breakables giving no item; doors (and
// elevators); files:
// document items (the examine area beside one is its "read document" prompt, so only the document is drawn).
struct SpotSet { Spots use, breaks, doors, files; };
static void capture_areas(BYTE *map, Snapshot &s, const Settings &settings, const SpotSet &spots) {
    s.scenario = scenario_number();
    BYTE *system = readable((void *)kScenarioSystem, 4) ? *(BYTE **)kScenarioSystem : nullptr;
    if (!readable(system, kScenarioNodes + 9 * 4))
        return;
    struct Want { TaskType type; AreaKind kind; bool on, button; };
    const Want wants[] = {{TaskCheckpoint, AreaCheckpoint, settings.checkpoints, false}, {TaskDoor, AreaDoor, settings.doors, false},
                          {TaskMessage, AreaExamine, settings.examine || settings.devices, true},
                          {TaskScript, AreaDevice, settings.devices != MarkerOff, true},
                          {TaskEvent, AreaEvent, settings.events, false}}; // events last: they are the many
    int nextCheckpoint = INT_MAX; // the next checkpoint is the lowest scenario number above the current one
    for (const Want &want : wants) {
        BYTE *node = want.on ? get<BYTE *>(system, kScenarioNodes + want.type * 4) : nullptr;
        if (!readable(node, kNodeTasks + 4))
            continue;
        unsigned count = get<unsigned>(node, kNodeCount);
        BYTE *tasks = get<BYTE *>(node, kNodeTasks);
        if (count > kMaxTasks || !readable(tasks, count * 4))
            continue;
        for (unsigned i = 0; i < count && s.areaCount < kMaxAreas; i++) {
            BYTE *task = get<BYTE *>(tasks, i * 4);
            if (!readable(task, kTaskArg + 4))
                continue;
            BYTE *param = get<BYTE *>(task, kTaskParam), *arg = get<BYTE *>(task, kTaskArg);
            if (!readable(param, kParamStatus + 4) || get<int>(param, kParamType) != want.type)
                continue;
            Area &a = s.areas[s.areaCount];
            a.kind = want.kind;
            a.besideBreakable = false; // the slot may hold a skipped task's values
            a.sceNo = get<int>(param, kParamSceNo);
            a.boot = get<int>(param, kParamBoot);
            if (want.button && a.boot != kBootActionButton)
                continue;
            BYTE *hit = get<BYTE *>(task, kTaskHit);
            a.hitOn = readable(hit, kHitOn + 1) && get<BYTE>(hit, kHitOn);
            if (want.button && !a.hitOn)
                continue;
            if (want.button && a.sceNo != kAnyScenario && s.scenario < a.sceNo)
                continue; // the story has not reached it yet
            a.taskStatus = readable(task, kTaskStatus + 4) ? get<int>(task, kTaskStatus) : -1;
            if (want.button && a.taskStatus > 0 && (a.taskStatus & kTaskOffBits))
                continue;
            a.status = get<int>(param, kParamStatus);
            a.argSceNo = readable(arg, kArgSceNo + 4) ? get<int>(arg, kArgSceNo) : -1;
            if (want.kind == AreaCheckpoint && (a.argSceNo <= s.scenario || a.argSceNo > nextCheckpoint))
                continue;
            float centerX, centerZ;
            if (!task_area(map, s, task, a, centerX, centerZ))
                continue;
            if (want.kind == AreaExamine && (spots.use.close_to(centerX, centerZ) || spots.files.close_to(centerX, centerZ)))
                continue; // the use-item spot, moving object or document is drawn instead
            if (want.kind == AreaExamine && spots.breaks.close_to(centerX, centerZ))
                a.kind = AreaDevice, a.besideBreakable = true;
            else if (want.kind == AreaExamine && spots.doors.close_to(centerX, centerZ))
                continue;
            if (want.kind == AreaCheckpoint && a.argSceNo < nextCheckpoint) { // drop checkpoints after a nearer one
                nextCheckpoint = a.argSceNo;
                int kept = 0;
                for (int j = 0; j < s.areaCount; j++)
                    if (s.areas[j].kind != AreaCheckpoint)
                        s.areas[kept++] = s.areas[j];
                s.areas[kept] = a;
                s.areaCount = kept;
            }
            s.areaCount++;
        }
    }
}

// Stage set items linked to a container (0x7bebb0 matches them to the container's link pair).
struct SetItem { int a, b, id; };
static int linked_set_items(SetItem *out) {
    void *items = readable((void *)kItemSystem, 4) ? *(void **)kItemSystem : nullptr;
    if (!readable(items, 0x70))
        return 0;
    int n = 0, total = ((SetCountFn)kSetCount)(items, 0);
    for (int i = 0; i < total && n < kMaxSetItems; i++) {
        BYTE *entry = ((SetEntryFn)kSetEntry)(items, 0, i);
        BYTE *info = readable(entry, 0x14) ? get<BYTE *>(entry, 0x10) : nullptr;
        BYTE *dti = readable(info, kSetLinkB + 2) ? object_dti(info) : nullptr;
        if (!dti || !derives_from(dti, kSetInfoItemDti))
            continue;
        out[n++] = SetItem{get<int16_t>(info, kSetLinkA), get<int16_t>(info, kSetLinkB), get<uint16_t>(info, kSetItemId)};
    }
    return n;
}
static bool crate_drops(BYTE *unit, BYTE *dti) {
    if (!readable(unit, kBreakDrops + 1) || !get<BYTE>(unit, kBreakDrops) || get<int>(unit, kBreakDropMode) != 1)
        return false;
    return crate_type_drops(get<DWORD>(dti, 0x20) & 0xff);
}
static int crate_item(BYTE *unit, const SetItem *items, int count) {
    int a = get<int>(unit, kBreakLinkA), b = get<int>(unit, kBreakLinkB);
    if (a < 0 || b < 0)
        return -1;
    for (int i = 0; i < count; i++)
        if (items[i].a == a && items[i].b == b && items[i].id != 0 && items[i].id != 0xffff)
            return items[i].id;
    return -1;
}
// A broken container stops giving an item while the item it dropped lies there, then gives one again once that
// item is picked up, until the container is removed. So a container seen giving an item and later not is spent.
// Only containers present in the latest walk are remembered, so a reused address starts fresh.
struct CrateState { BYTE *unit; bool spent; };
static const int kMaxTrackedCrates = 256;
static CrateState crates[kMaxTrackedCrates], nextCrates[kMaxTrackedCrates];
static int crateCount, nextCrateCount;
static bool crate_visible(BYTE *unit, bool dropping) {
    CrateState state{unit, false};
    bool known = false;
    for (int i = 0; i < crateCount && !known; i++)
        if (crates[i].unit == unit)
            state = crates[i], known = true;
    if (!known && !dropping)
        return false;
    if (!dropping)
        state.spent = true;
    if (nextCrateCount < kMaxTrackedCrates)
        nextCrates[nextCrateCount++] = state;
    return dropping && !state.spent;
}
static void end_crate_walk() {
    memcpy(crates, nextCrates, nextCrateCount * sizeof *crates);
    crateCount = nextCrateCount;
    nextCrateCount = 0;
}

static bool add_marker(BYTE *map, Snapshot &s, const BYTE *unit, int id, MarkerKind kind);
static void add_hanging_marker(BYTE *map, Snapshot &s, const BYTE *unit, int id, MarkerKind kind) {
    if (!add_marker(map, s, unit, id, kind))
        return;
    float w[3];
    world_position(unit, w);
    s.markers[s.markerCount - 1].otherFloor = other_floor_at(map, s, w[1] - kHangingMargin);
}
static bool add_marker(BYTE *map, Snapshot &s, const BYTE *unit, int id, MarkerKind kind) {
    if (s.markerCount >= kMaxMarkers)
        return false;
    Marker &m = s.markers[s.markerCount++];
    m.id = id;
    m.kind = kind;
    float w[3];
    world_position(unit, w);
    m.wx = w[0], m.wy = w[1], m.wz = w[2];
    m.otherFloor = other_floor_at(map, s, w[1]);
    project_xz(map, s, w[0], w[2], m.x, m.y);
    if (id >= 0 && kind != KindEmblem) // an emblem's id is its emblem number
        cache_name(id);
    return true;
}
static void add_near_object(BYTE *map, Snapshot &s, const BYTE *unit, BYTE *dti, const BYTE *player) {
    float u[3], p[3];
    world_position(unit, u);
    world_position(player, p);
    float dx = u[0] - p[0], dy = u[1] - p[1], dz = u[2] - p[2], d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(d < kNearObjectRange))
        return;
    int slot = s.objectCount;
    if (slot < kMaxObjects)
        s.objectCount++;
    else { // full: replace the farthest if this one is nearer
        slot = 0;
        for (int i = 1; i < kMaxObjects; i++)
            if (s.objects[i].distance > s.objects[slot].distance)
                slot = i;
        if (s.objects[slot].distance <= d)
            return;
    }
    NearObject &o = s.objects[slot];
    o.name = dti_name(dti);
    o.distance = d;
    project(map, s, unit, o.x, o.y);
}
// ---- Emblems ----
static int player_field(unsigned offset) { // per-player game state field (block 0x5940), -1 when unreadable
    BYTE *state = game_state();
    if (!readable(state, kPlayerNumber + 4))
        return -1;
    unsigned at = get<int>(state, kPlayerNumber) * kPlayerBlock + offset;
    return readable(state + at, 4) ? get<int>(state, at) : -1;
}
static int emblem_count() {
    int n = readable((void *)kEmblemCount, 4) ? *(int *)kEmblemCount : 0;
    return n > 0 && n <= (int)kMaxEmblems && readable((void *)kEmblemTable, n * kEmblemEntry) ? n : 0;
}
static const BYTE *emblem_entry(int i) { return (const BYTE *)kEmblemTable + i * kEmblemEntry; }
static int emblem_number(const BYTE *unit, int stage) {
    if (!readable(unit, kBreakLinkB + 4))
        return -1;
    int layer = get<int>(unit, kBreakLinkA), index = get<int>(unit, kBreakLinkB);
    for (int i = 0, n = emblem_count(); i < n; i++) {
        const BYTE *e = emblem_entry(i);
        if (get<uint16_t>(e, 0) == stage && e[3] == layer && get<uint16_t>(e, 4) == index)
            return i;
    }
    return -1;
}
static bool emblem_found(int i) {
    BYTE *state = game_state();
    if (!readable(state, kPlayerNumber + 4))
        return false;
    unsigned at = get<int>(state, kPlayerNumber) * kRecordBlock + kEmblemFound + (i >> 5) * 4;
    return readable(state + at, 4) && (get<DWORD>(state, at) >> (i & 31) & 1);
}
static void count_emblems(Snapshot &s) {
    s.chapter = player_field(kChapterNumber);
    for (int i = 0, n = emblem_count(); i < n; i++) {
        bool found = emblem_found(i), here = emblem_entry(i)[2] == s.chapter;
        s.emblemTotal++;
        s.emblemFoundTotal += found;
        s.chapterEmblems += here;
        s.chapterFound += here && found;
    }
}
// Treasure records (items.h kTreasureTypes): ever-obtained bits and the saved list in the player's record, and the
// live lists a pickup adds to before the next checkpoint saves them.
static const unsigned kTreasuresObtained = 0x19c, kTreasureRecordList = 0x3b00, kLiveTreasureLists = 0x260;
static const unsigned kTreasureListSize = kTreasureListEntries * 4, kTreasureSlots = 4;
static const uintptr_t kLiveTreasures = 0x11b27dc;
static void read_treasures(Snapshot &s) {
    BYTE *state = game_state();
    if (!readable(state, kPlayerNumber + 4))
        return;
    BYTE *record = state + get<int>(state, kPlayerNumber) * kRecordBlock;
    if (!readable(record + kTreasuresObtained, 8) || !readable(record + kTreasureRecordList, kTreasureListSize))
        return;
    memcpy(s.treasuresObtained, record + kTreasuresObtained, 8);
    add_treasure_list((const uint16_t *)(record + kTreasureRecordList), s.treasuresHeld);
    BYTE *live = readable((void *)kLiveTreasures, 4) ? *(BYTE **)kLiveTreasures : nullptr;
    // ponytail: every slot, as pickups add to each active player's list; a stale co-op slot could hide a missing kind
    for (unsigned slot = 0; live && slot < kTreasureSlots; slot++) {
        BYTE *list = live + kLiveTreasureLists + slot * kTreasureListSize;
        if (readable(list, kTreasureListSize))
            add_treasure_list((const uint16_t *)list, s.treasuresHeld);
    }
    s.treasuresObtained[0] |= s.treasuresHeld[0];
    s.treasuresObtained[1] |= s.treasuresHeld[1];
    s.treasuresValid = true;
}
static void read_chapter_stats(Snapshot &s) {
    BYTE *state = game_state();
    s.localPlayer = readable(state, kPlayerNumber + 4) ? get<int>(state, kPlayerNumber) : -1;
    if (s.localPlayer < 0 || s.localPlayer > 1)
        return;
    BYTE *block = state + s.localPlayer * kPlayerBlock;
    int character = readable(block + kStartCharacter, 4) ? get<int>(block, kStartCharacter) : -1;
    s.ownStats = character == 0 || character == 1 ? character : s.localPlayer;
    for (int i = 0; i < 2; i++) {
        BYTE *at = state + s.localPlayer * kPlayerBlock + kChapterStats + i * kChapterStatsSize;
        Snapshot::ChapterStats &c = s.stats[i];
        if (!readable(at, kChapterStatsSize))
            continue;
        c = Snapshot::ChapterStats{true, get<BYTE>(at, 0x14) != 0, get<int>(at, 0), get<int>(at, 4), get<int>(at, 8), get<int>(at, 0xc),
                                   get<float>(at, 0x10)};
    }
    const Snapshot::ChapterStats &own = s.stats[s.ownStats];
    if (!own.valid || s.chapter < 0 || s.chapter >= kChapterCount || !readable((void *)(kChapterRankTables + s.chapter * 4), 4))
        return;
    const BYTE *rows = *(const BYTE **)(kChapterRankTables + s.chapter * 4);
    if (!readable(rows, sizeof(RankRow) * kRankRows))
        return;
    RankRow table[kRankRows];
    memcpy(table, rows, sizeof table);
    float time = std::isfinite(own.time) && own.time > 0 ? own.time : 0;
    uint32_t seconds = time >= kMaxRankSeconds ? kMaxRankSeconds : (uint32_t)time;
    s.rank = chapter_rank(table, rank_accuracy(own.shots, own.hits), own.kills > 0 ? own.kills : 0, own.deaths > 0 ? own.deaths : 0,
                          seconds, s.rankGrades);
    s.rankValid = true;
}
// Top of the head: the highest skeleton joint within 40 cm of the body's vertical axis (raised arms stay outside it).
// Joints: +0x318 array (0x90 each, world position at +0x80), +0x31c id -> index map (0xff none), as Battle Buddy reads them.
static float head_top(const BYTE *pawn, const float at[3]) {
    const BYTE *joints = readable(pawn + 0x318, 8) ? get<BYTE *>(pawn, 0x318) : nullptr, *map = joints ? get<BYTE *>(pawn, 0x31c) : nullptr;
    float top = at[1] + 170; // ponytail: standing height when the skeleton cannot be read
    if (!map || !readable(map, 0x100))
        return top;
    bool found = false;
    for (int id = 0; id < 0x100; id++) {
        const BYTE *entry = map[id] == 0xff ? nullptr : joints + map[id] * 0x90;
        if (!entry || !readable(entry + 0x80, 12))
            continue;
        float x = get<float>(entry, 0x80), y = get<float>(entry, 0x84), z = get<float>(entry, 0x88);
        if (std::isfinite(y) && std::hypot(x - at[0], z - at[2]) < 40 && (!found || y > top))
            top = y, found = true;
    }
    return top;
}
// AI partners (controller 1) in the game's player slots, read in Versus and Mercenaries only: the Mercenaries partner in slot 0 or 1 (playing Sheva may put
// Chris first), Battle Buddy's extra AI in slots 2 and 3. Versus (game mode 1): only your team (+0x2db0), none in a free-for-all.
static void read_partners(BYTE *map, Snapshot &s, bool versus) {
    static const uintptr_t kPlayerSlots = 0x11b27dc;
    static const unsigned kMaxHealth = 0x1366, kTeam = 0x2db0;
    BYTE *list = readable((void *)kPlayerSlots, 4) ? *(BYTE **)kPlayerSlots : nullptr;
    if (!readable(list, 0x34))
        return;
    BYTE *pawns[4];
    int team = -1;
    for (int slot = 0; slot <= 3; slot++) {
        BYTE *pawn = get<BYTE *>(list, 0x24 + 4 * slot);
        bool ok = readable(pawn, kRotation + 16) && readable(pawn + kHealth, 4) && readable(pawn + kPawnNumber, kTeam + 1 - kPawnNumber) &&
                  get<BYTE>(pawn, kPawnNumber) == slot && derives_from(object_dti(pawn), kPlayerDti);
        pawns[slot] = ok ? pawn : nullptr;
        if (ok && get<int>(pawn, kController) == 0) // you
            team = get<BYTE>(pawn, kTeam);
    }
    if (versus && team < 0)
        return;
    for (int slot = 0; slot <= 3 && s.partnerCount < 3; slot++) {
        BYTE *pawn = pawns[slot];
        if (!pawn || get<int>(pawn, kController) != 1 || (versus && get<BYTE>(pawn, kTeam) != team))
            continue;
        auto &at = s.partners[s.partnerCount];
        world_position(pawn, at.world);
        project_xz(map, s, at.world[0], at.world[2], at.x, at.y);
        if (!std::isfinite(at.x) || !std::isfinite(at.y))
            continue;
        project_ahead(map, s, pawn, at.aheadX, at.aheadY);
        at.head = head_top(pawn, at.world);
        at.hp = get<int16_t>(pawn, kHealth);
        at.maxHp = get<int16_t>(pawn, kMaxHealth);
        at.gameArrow = slot < 2; // the game draws its own minimap arrow for these
        s.partnerCount++;
    }
}
static int game_mode() { // 1 Versus, 2 and 5 Mercenaries; -1 unknown
    BYTE *holder = readable((void *)kModeHolder, 4) ? *(BYTE **)kModeHolder : nullptr;
    BYTE *info = holder && readable(holder + kModeInfo, 4) ? get<BYTE *>(holder, kModeInfo) : nullptr;
    return readable(info, kGameMode + 4) ? get<int>(info, kGameMode) : -1;
}
static void read_mercenaries(Snapshot &s) {
    BYTE *holder = readable((void *)kModeHolder, 4) ? *(BYTE **)kModeHolder : nullptr;
    BYTE *info = holder && readable(holder + kModeInfo, 4) ? get<BYTE *>(holder, kModeInfo) : nullptr;
    if (!readable(info, kMerceVariant + 1))
        return;
    int mode = get<int>(info, kGameMode);
    if (mode != 2 && mode != 5)
        return;
    bool alone = get<int>(info, kMerceDuo) == 0;
    int table = mode == 2 && alone && get<BYTE>(info, kMerceVariant) ? 2 : alone ? 0 : 1; // as 0x722780
    const int *scores = (const int *)(kMerceRankTables + table * kMerceRanks * 4);
    if (!readable((void *)scores, kMerceRanks * 4))
        return;
    int score = get<int>(info, kMerceScore), rank = ((MerceRankFn)kMerceRank)(info, table, score);
    if (rank < 0 || rank >= kMerceRanks)
        return;
    s.merce = Snapshot::Mercenaries{true, score, rank, rank > 0 ? scores[rank - 1] : -1, get<int>(info, kMerceKills)};
}
static bool class_named(uintptr_t dti, const char *name, int &ok) { // a class address is only trusted if it names that class
    if (ok < 0)
        ok = readable((void *)dti, 0x24) && !strcmp(dti_name((BYTE *)dti), name);
    return ok == 1;
}
static bool coin_class() {
    static int ok = -1;
    return class_named(kCoinDti, "uOmCoin", ok);
}
static bool use_item_class() {
    static int ok = -1;
    return class_named(kUseItemDti, "uOmUseItem", ok);
}
// A use-item spot still waiting for an item, with that item (the first one left) and how many more.
static bool add_use_spot(BYTE *map, Snapshot &s, BYTE *unit) {
    if (!readable(unit, kUseOpenDo + 1) || (!get<BYTE>(unit, kUseCheckDo) && !get<BYTE>(unit, kUseOpenDo)))
        return false;
    unsigned count = readable(unit, kUseItemList + 4) ? get<unsigned>(unit, kUseItemCount) : 0;
    BYTE *list = get<BYTE *>(unit, kUseItemList);
    if (!count || count > kMaxUseEntries || !readable(list, count * 4))
        return false;
    int id = -1, left = 0;
    for (unsigned i = 0; i < count; i++) {
        BYTE *entry = get<BYTE *>(list, i * 4);
        if (!readable(entry, kUseEntryState + 1) || get<BYTE>(entry, kUseEntryState) == kUseEntryDone)
            continue;
        int item = get<int>(entry, kUseEntryItem);
        if ((item & 0xff) <= kDoorLockItemMax)
            continue;
        if (left++ == 0)
            id = item < 0x100 ? 0x500 | item : item < kNameIds ? item : -1;
    }
    if (!left || !add_marker(map, s, unit, id, KindPuzzle))
        return false;
    s.markers[s.markerCount - 1].more = (uint8_t)(left - 1);
    s.markers[s.markerCount - 1].source = "uOmUseItem";
    return true;
}
static bool hourglass_class(BYTE *dti) {
    static int ok = -1;
    return class_named(kHourGlassDti, "uOmHourGlass", ok) && derives_from(dti, kHourGlassDti);
}
static bool switch_class(BYTE *dti) {
    static int ok = -1;
    return class_named(kSwitchDti, "uOmSwitch", ok) && derives_from(dti, kSwitchDti);
}
static uintptr_t current_action(BYTE *unit) {
    BYTE *action = unit && readable(unit + kCurrentAction, 4) ? get<BYTE *>(unit, kCurrentAction) : nullptr;
    return readable(action, 4) ? get<uintptr_t>(action, 0) : 0;
}
static bool joke_class(BYTE *dti) {
    static int ok = -1;
    return class_named(kJokeDti, "uOmJoke", ok) && derives_from(dti, kJokeDti);
}
static bool door_class(BYTE *dti) {
    static int ok = -1, ok0202 = -1;
    return (class_named(kDoorDti, "uOmDoor", ok) && derives_from(dti, kDoorDti)) ||
           (class_named(kDoor0202Dti, "uOm0202_Door", ok0202) && derives_from(dti, kDoor0202Dti));
}
static bool elevator_class(BYTE *dti) {
    static int ok = -1, okLift = -1;
    return (class_named(kElevatorDti, "uOmElevator", ok) && derives_from(dti, kElevatorDti)) ||
           (class_named(kLiftDti, "uOm0892_Lift", okLift) && derives_from(dti, kLiftDti));
}
static bool coop_spot(BYTE *dti) {
    static int ok[kCoopClassCount] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};
    for (int i = 0; i < kCoopClassCount; i++)
        if (class_named(kCoopClasses[i].dti, kCoopClasses[i].name, ok[i]) && derives_from(dti, kCoopClasses[i].dti))
            return true;
    return false;
}
static bool treasure_box_class() {
    static int ok = -1;
    return class_named(kTreasureBoxDti, "uOmTreasureBox", ok);
}
static bool item_shown(BYTE *unit) {
    BYTE *show = get<BYTE *>(unit, kItemShow);
    return readable(show, kShowByte + 1) && get<BYTE>(show, kShowByte);
}
// A treasure box holding a hidden item is drawn with that item; an opened box has shown it, so it has none.
struct Box { BYTE *unit; int a, b; };
// A hidden item unit: its link pair, id and SetType. SetType 3 is an item kept in a container (locker, safe, box) and
// 6 one inside an object that releases it (the 4-1 cave gems, 18 placed, all linked with SetLotNo 40; shown before
// 0.8.3 hid hidden units, user report 2026-11-21).
struct HiddenItem { BYTE *unit; int a, b, id, setType; bool inBox; };
static bool held_by_object(int setType) { return setType == 3 || setType == 6; }
static const int kMaxBoxes = 64, kMaxHidden = 256, kMaxHolders = 256;
// A treasure box keeps its contents from the start (0xb43ac0; 0xb43810 shows them when opened): +0x1994 the item unit's
// number in sItem (0x7be7a0 finds the unit), else the units in the MtArray at +0x1998 (count +0x199c, data +0x19a8).
// The 5-3 safe with a sapphire matched no hidden item by link pair (user report 2026-11-22), so this comes first.
static const unsigned kBoxItemNumber = 0x1994, kBoxItemCount = 0x199c, kBoxItemData = 0x19a8;
static const uintptr_t kFindItemUnit = 0x7be7a0;
typedef BYTE *(THISCALL *FindItemUnitFn)(void *, int);
static BYTE *box_content(BYTE *box) {
    if (!readable(box, kBoxItemData + 4))
        return nullptr;
    int number = get<int>(box, kBoxItemNumber);
    void *items = readable((void *)kItemSystem, 4) ? *(void **)kItemSystem : nullptr;
    if (number >= 0)
        return items ? ((FindItemUnitFn)kFindItemUnit)(items, number) : nullptr;
    unsigned count = get<unsigned>(box, kBoxItemCount);
    BYTE *data = get<BYTE *>(box, kBoxItemData);
    return count && count < 16 && readable(data, 4) ? get<BYTE *>(data, 0) : nullptr;
}
// A container's marker sits at the object's origin, often its base: a safe high on a wall put its gem on the floor in
// the 3D view (user report 2026-11-23). The item unit waiting inside gives the place when it is beside the container
// (35 of 42 placed container items are; others are stored elsewhere, and keep the container's place).
static const float kInsideRange = 300; // world units (cm), horizontal
static void place_inside(Snapshot &s, bool added, const BYTE *item) {
    if (!added)
        return;
    Marker &m = s.markers[s.markerCount - 1];
    float w[3];
    world_position(item, w);
    float dx = w[0] - m.wx, dz = w[2] - m.wz;
    if (dx * dx + dz * dz < kInsideRange * kInsideRange && std::isfinite(w[1]))
        m.wx = w[0], m.wy = w[1], m.wz = w[2];
}
static void add_boxes(BYTE *map, Snapshot &s, const Box *boxes, int boxCount, HiddenItem *hidden, int hiddenCount) {
    for (int i = 0; i < boxCount; i++) {
        BYTE *item = box_content(boxes[i].unit);
        BYTE *itemDti = readable(item, kItemShow + 4) ? object_dti(item) : nullptr;
        if (itemDti && derives_from(itemDti, kItemDti)) {
            s.boxesWithContent++;
            int id = get<uint16_t>(item, kItemId);
            if (!item_shown(item) && id != 0 && id != 0xffff) { // still inside; once opened the item is drawn by itself
                place_inside(s, add_marker(map, s, boxes[i].unit, id, KindCrate), item);
                for (int h = 0; h < hiddenCount; h++)
                    if (hidden[h].unit == item)
                        hidden[h].inBox = true;
            }
            continue;
        }
        for (int h = 0; h < hiddenCount && boxes[i].a >= 0 && boxes[i].b >= 0; h++)
            if (hidden[h].a == boxes[i].a && hidden[h].b == boxes[i].b) {
                place_inside(s, add_marker(map, s, boxes[i].unit, hidden[h].id, KindCrate), hidden[h].unit);
                hidden[h].inBox = true;
                break;
            }
    }
    s.boxCount = boxCount;
}
// Any other object holding a hidden item by the same link pair (the 5-3 safe with a diamond: its item unit waits
// outside the room, user report 2026-11-21) is drawn as that item's container. Without one, a gem set in an object
// (SetType 6) is drawn where its unit is; a container item (SetType 3) is not, its unit may be stored anywhere.
static void add_held_items(BYTE *map, Snapshot &s, const Box *holders, int holderCount, HiddenItem *hidden, int hiddenCount) {
    for (int h = 0; h < hiddenCount; h++) {
        HiddenItem &item = hidden[h];
        if (item.inBox || !held_by_object(item.setType))
            continue;
        const Box *holder = nullptr;
        for (int i = 0; i < holderCount && !holder && item.a >= 0 && item.b >= 0; i++)
            if (holders[i].a == item.a && holders[i].b == item.b)
                holder = &holders[i];
        if (holder)
            place_inside(s, add_marker(map, s, holder->unit, item.id, KindCrate), item.unit);
        else if (item.setType == 6)
            add_marker(map, s, item.unit, item.id, KindCrate);
    }
}
// The character you control: the pawn whose number is the input system's own ([0x1249c40] +0x614, read by 0x799af0)
// and that no AI drives (pawn +0x2da8 == 0), as the game's test 0xb5c4f0 does. That test also checks an input flag
// (+0x5f0) that turns with the controller, so it failed for everyone with a pad (user report 2026-11-23: on-screen
// markers vanished with the controller). Game state +0x20 alone matched Chris, the AI partner, while playing Sheva;
// it stays the fallback.
static const uintptr_t kInputSystem = 0x1249c40;
static const unsigned kLocalPawnNumber = 0x614;
static BYTE *local_player(BYTE *units) {
    BYTE *state = game_state(), *input = readable((void *)kInputSystem, 4) ? *(BYTE **)kInputSystem : nullptr;
    int number = readable(state, kPlayerNumber + 4) ? get<int>(state, kPlayerNumber) : -1;
    int own = readable(input, kLocalPawnNumber + 4) ? get<int>(input, kLocalPawnNumber) : -1;
    BYTE *byNumber = nullptr;
    for (unsigned line = 0; line < kMoveLines; line++) {
        BYTE *unit = get<BYTE *>(units, kLineHead + line * kLineStride);
        for (int guard = 0; unit && guard < 8192 && readable(unit, kPosition + 12); guard++, unit = get<BYTE *>(unit, kUnitNext)) {
            BYTE *dti = object_dti(unit);
            if (!dti || !derives_from(dti, kPlayerDti) || !readable(unit, kController + 4))
                continue;
            int pawn = get<BYTE>(unit, kPawnNumber);
            if (pawn == own && get<int>(unit, kController) == 0)
                return unit;
            if (!byNumber && pawn == number)
                byNumber = unit;
        }
    }
    return byNumber;
}

// Distinct minimap objects whose draw ran in the last second (a second map would overwrite the snapshot).
static int count_map_objects(BYTE *map) {
    static BYTE *seen[4];
    static DWORD when[4];
    DWORD now = GetTickCount();
    int count = 0, slot = -1;
    for (int i = 0; i < 4 && slot < 0; i++) // this map's slot
        if (seen[i] == map)
            slot = i;
    for (int i = 0; i < 4 && slot < 0; i++) // else a free or expired one
        if (!seen[i] || now - when[i] > 1000)
            slot = i;
    if (slot >= 0) {
        seen[slot] = map;
        when[slot] = now;
    }
    for (int i = 0; i < 4; i++)
        count += seen[i] && now - when[i] <= 1000;
    return count;
}
// With the minimap hidden there is no draw to tell gameplay from a cutscene, menu or loading screen, so the hidden
// capture is kept only while the chapter clock (mTempChap play time counting) runs. ponytail: assumed to stop in
// those states, not yet checked in game; the log line shows when it switches.
static bool hidden_capture_wanted(const Snapshot &s) {
    const Snapshot::ChapterStats &own = s.stats[s.ownStats];
    bool wanted = s.localPlayer >= 0 && own.valid && own.timing;
    static int logged = -1;
    if (logged != (int)wanted) {
        logged = wanted;
        log_line(wanted ? "Minimap hidden: game-view markers shown (chapter clock running)"
                        : "Minimap hidden: game-view markers off (chapter clock stopped)");
    }
    return wanted;
}
static volatile LONG problem; // why the last capture stopped, for the developer overlay
int capture_problem() { return problem; }
// mapHidden: the minimap is not shown, so only the game-view markers are wanted (Settings::worldWithoutMap).
static void capture(BYTE *map, const Settings &settings, bool noise, bool mapHidden) {
    static Snapshot s; // game thread only
    memset(&s, 0, sizeof s);
    s.mapHidden = mapHidden;
    if (!mapHidden && !map_viewport(map, s))
        return void(InterlockedExchange(&problem, CaptureNoViewport));
    s.map = map;
    s.unavailable = get<BYTE>(map, kMapUnavailable);
    s.floor = get<int>(map, kMapFloor);
    s.zoom = get<float>(map, kMapZoom);
    s.rotation = get<float>(map, kMapRotation);
    static SetItem setItems[kMaxSetItems];
    s.setItemCount = linked_set_items(setItems);
    BYTE *units = readable((void *)kUnitSystem, 4) ? *(BYTE **)kUnitSystem : nullptr;
    if (!readable(units, kLineHead + kMoveLines * kLineStride))
        return void(InterlockedExchange(&problem, CaptureNoUnits));
    const bool worldMarkers = settings.show_world();
    BYTE *player = settings.developer || noise || worldMarkers ? local_player(units) : nullptr;
    int stage = player_field(kStageNumber);
    s.stage = stage;
    s.fixedMap = !noise && !mapHidden && player_field(kChapterNumber) == kStageSwamp && get<int>(map, kMapMode) != 0 && get<BYTE>(map, kMapUnavailable) != 0;
    {
        static bool lastFixed;
        if (s.fixedMap != lastFixed) {
            lastFixed = s.fixedMap;
            char line[160] = "Full map ended";
            BYTE *object = get<int>(map, kMapFloor) == 0 ? get<BYTE *>(map, 0x6ec) : nullptr;
            if (s.fixedMap && readable(object, kFloorBox + 16)) // the layout the markers are placed in, to check against the screen
                snprintf(line, sizeof line, "Full map: markers fixed to the map (floor 0 offset %d,%d box %d,%d-%d,%d)", get<int>(object, kFloorOffsetX),
                         get<int>(object, kFloorOffsetY), get<int>(object, kFloorBox), get<int>(object, kFloorBox + 4),
                         get<int>(object, kFloorBox + 8), get<int>(object, kFloorBox + 12));
            else if (s.fixedMap)
                snprintf(line, sizeof line, "Full map: markers fixed to the map");
            log_line(line);
        }
    }
    if (noise) { // the map center is not updated during the noise: put the player at the center
        if (!player)
            return void(InterlockedExchange(&problem, CaptureNoPlayer));
        s.noise = true;
        project(map, s, player, s.originX, s.originY); // with origin 0 this is the player's offset in HUD units
        s.originX = (s.originX - (s.left + s.right) / 2) / s.layoutScale;
        s.originY = (s.originY - (s.top + s.bottom) / 2) / s.layoutScale;
    }
    InterlockedExchange(&problem, CaptureOk);
    if (player) {
        s.hasPlayer = true;
        world_position(player, s.playerWorld);
        project(map, s, player, s.playerX, s.playerY);
        if (readable(player + kRotation, 16))
            project_ahead(map, s, player, s.aheadX, s.aheadY);
    }
    s.mapObjects = count_map_objects(map);
    nextCrateCount = 0;
    static Box boxes[kMaxBoxes], holders[kMaxHolders]; // holders: objects with a link pair (not crates)
    int holderCount = 0;
    static HiddenItem hidden[kMaxHidden];
    static SpotSet spots;
    spots.use.count = spots.breaks.count = spots.doors.count = spots.files.count = 0;
    int boxCount = 0;
    for (unsigned line = 0; line < kMoveLines; line++) {
        BYTE *unit = get<BYTE *>(units, kLineHead + line * kLineStride);
        for (int guard = 0; unit && guard < 8192 && readable(unit, kPosition + 12); guard++, unit = get<BYTE *>(unit, kUnitNext)) {
            s.units++;
            BYTE *dti = object_dti(unit);
            if (!dti)
                continue;
            if (derives_from(dti, kPlayerDti)) {
                s.playerCount++;
                continue;
            }
            if (derives_from(dti, kEnemyDti)) {
                MarkerKind kind = enemy_marker_kind((uintptr_t)dti);
                if ((kind == KindEliteEnemy ? settings.eliteEnemies : settings.enemies) && enemy_alive(unit, dti, kind == KindChicken))
                    add_marker(map, s, unit, -1, kind);
                continue;
            }
            if (coin_class() && derives_from(dti, kCoinDti)) {
                add_hanging_marker(map, s, unit, emblem_number(unit, stage), KindEmblem);
                continue;
            }
            if (holderCount < kMaxHolders && derives_from(dti, kObjModelDti) && !derives_from(dti, kBreakDti) &&
                readable(unit, kBreakLinkB + 4) && get<int>(unit, kBreakLinkA) >= 0 && get<int>(unit, kBreakLinkB) >= 0)
                holders[holderCount++] = Box{unit, get<int>(unit, kBreakLinkA), get<int>(unit, kBreakLinkB)};
            if (derives_from(dti, kBreakDti)) {
                bool drops = crate_drops(unit, dti);
                if (!drops)
                    spots.breaks.add(unit);
                if (crate_visible(unit, drops)) {
                    int id = crate_item(unit, setItems, s.setItemCount);
                    add_marker(map, s, unit, id, id < 0 ? KindRandomCrate : KindCrate);
                }
                continue;
            }
            if (use_item_class() && derives_from(dti, kUseItemDti)) {
                spots.use.add(unit);
                if (settings.devices)
                    add_use_spot(map, s, unit);
                continue;
            }
            if (hourglass_class(dti)) {
                if (settings.timeBonus)
                    add_marker(map, s, unit, -1, KindTimeBonus);
                continue;
            }
            if (switch_class(dti)) {
                uintptr_t action = current_action(unit);
                if (action != kSwitchDisabledAction) {
                    spots.use.add(unit);
                    if (settings.devices && add_marker(map, s, unit, -1, KindPuzzle))
                        s.markers[s.markerCount - 1].source = dti_name(dti), s.markers[s.markerCount - 1].action = (uint32_t)action;
                }
                continue;
            }
            if (joke_class(dti)) {
                spots.use.add(unit);
                if (settings.devices)
                    if (add_marker(map, s, unit, -1, KindPuzzle))
                        s.markers[s.markerCount - 1].source = dti_name(dti), s.markers[s.markerCount - 1].action = (uint32_t)current_action(unit);
                continue;
            }
            if (door_class(dti) || elevator_class(dti)) {
                spots.doors.add(unit);
                continue;
            }
            if (coop_spot(dti)) {
                if (settings.coop)
                    if (add_marker(map, s, unit, -1, KindCoop))
                        s.markers[s.markerCount - 1].source = dti_name(dti), s.markers[s.markerCount - 1].action = (uint32_t)current_action(unit);
                continue;
            }
            if (treasure_box_class() && derives_from(dti, kTreasureBoxDti)) {
                if (readable(unit, kBreakLinkB + 4) && boxCount < kMaxBoxes)
                    boxes[boxCount++] = Box{unit, get<int>(unit, kBreakLinkA), get<int>(unit, kBreakLinkB)};
                continue;
            }
            if (derives_from(dti, kItemDti)) {
                // Items carried by a character are attached to a parent; id 0 is an empty slot.
                const char *name = dti_name(dti);
                if (item_id_from_class(name) < 0 || !readable(unit, kItemShow + 4))
                    continue;
                int id = get<uint16_t>(unit, kItemId);
                if (id == 0 || id == 0xffff)
                    continue;
                // Score stars are drawn whatever their parent or shown state (0.9.1 filtered them all out in s700);
                // the developer overlay counts each state to tell which one applies.
                if (get<uint16_t>(unit, kItemSetType) == kSetTypeShoot) {
                    s.scoreStars++;
                    s.scoreStarsHidden += !item_shown(unit);
                    s.scoreStarsParented += get<BYTE *>(unit, kParent) != nullptr;
                    add_hanging_marker(map, s, unit, id, KindScoreStar);
                    continue;
                }
                bool parented = get<BYTE *>(unit, kParent) != nullptr;
                if (get<uint16_t>(unit, kItemSetType) == kSetTypeShootDown && (parented || !item_shown(unit))) {
                    add_hanging_marker(map, s, unit, id, KindItem);
                    continue;
                }
                if (get<uint16_t>(unit, kItemSetType) == kSetTypeScripted && item_category(id) == CatTreasure && (parented || !item_shown(unit))) {
                    add_marker(map, s, unit, id, KindItem);
                    continue;
                }
                if (parented)
                    continue;
                if (!item_shown(unit) && item_category(id) != CatFile) { // documents are kept even when hidden (Lost in Nightmares)
                    if (s.hiddenCount < kMaxHidden)
                        hidden[s.hiddenCount++] = HiddenItem{unit, get<int16_t>(unit, kItemLinkA), get<int16_t>(unit, kItemLinkB), id,
                                                             get<uint16_t>(unit, kItemSetType), false};
                    continue;
                }
                log_new_id(id, name);
                if (settings.diagnosticLog)
                    watch_item(unit, id);
                note_id(s, id);
                if (item_category(id) == CatFile)
                    spots.files.add(unit);
                add_marker(map, s, unit, id, KindItem);
                continue;
            }
            if (player && !strncmp(dti_name(dti), "uOm", 3)) // field objects only, to identify things such as emblems
                add_near_object(map, s, unit, dti, player);
        }
    }
    end_crate_walk();
    add_boxes(map, s, boxes, boxCount, hidden, s.hiddenCount);
    add_held_items(map, s, holders, holderCount, hidden, s.hiddenCount);
    s.holderCount = holderCount;
    capture_areas(map, s, settings, spots);
    count_emblems(s);
    read_treasures(s);
    if (worldMarkers)
        read_view(s);
    read_chapter_stats(s);
    int mode = settings.partners ? game_mode() : -1;
    if (mode == 1 || mode == 2 || mode == 5) // Versus and Mercenaries only; the campaign HUD already shows the partner
        read_partners(map, s, mode == 1);
    read_mercenaries(s);
    if (settings.diagnosticLog)
        record_diagnostics();
    if (mapHidden && !hidden_capture_wanted(s))
        return;
    AcquireSRWLockExclusive(&snapshotLock);
    s.captureSequence = snapshot.captureSequence + 1;
    snapshot = s;
    ReleaseSRWLockExclusive(&snapshotLock);
}
static void timed_capture(BYTE *map, const Settings &settings, bool noise, bool hidden = false) {
    LARGE_INTEGER start, end, frequency;
    QueryPerformanceCounter(&start);
    capture(map, settings, noise, hidden);
    QueryPerformanceCounter(&end);
    QueryPerformanceFrequency(&frequency);
    AcquireSRWLockExclusive(&snapshotLock);
    snapshot.captureMs = (float)(end.QuadPart - start.QuadPart) * 1000 / frequency.QuadPart;
    ReleaseSRWLockExclusive(&snapshotLock);
}
static void THISCALL map_draw_detour(BYTE *map) {
    if (photo_hud_state() & (2u | 4u)) return;
    originalMapDraw(map);
    static bool logged = false;
    if (!logged) {
        logged = true;
        log_line("Minimap draw seen");
    }
    Settings settings = current();
    if (settings.enabled)
        timed_capture(map, settings, false);
}
// One log line per change of the map state the update leaves, to tell a minimap hidden by the player from a HUD hidden
// by the game (cutscene, menu, loading) in a user's log. ponytail: not yet seen in game which fields differ.
static void log_map_state(BYTE *map) {
    static int last[4] = {-1, -1, -1, -1};
    int now[4] = {get<BYTE>(map, kMapShown), get<BYTE>(map, kMapNoise), get<int>(map, kMapMode), get<BYTE>(map, kMapUnavailable)};
    if (!memcmp(now, last, sizeof now))
        return;
    memcpy(last, now, sizeof now);
    char line[96];
    snprintf(line, sizeof line, "Map update: shown %d noise %d mode(+0x19b4) %d flag(+0x19b8) %d", now[0], now[1], now[2], now[3]);
    log_line(line);
}
// Normal frames are captured by the draw hook. The update captures while the noise hides the map, and (when asked)
// while the minimap is not shown at all, for the game-view markers.
static void THISCALL map_update_detour(BYTE *map) {
    originalMapUpdate(map);
    if (photo_hud_state() & 2u)
        return;
    Settings settings = current();
    if (settings.enabled && (settings.developer || settings.worldWithoutMap))
        log_map_state(map);
    if (!get<BYTE>(map, kMapShown)) {
        if (settings.enabled && settings.worldWithoutMap && settings.show_world())
            timed_capture(map, settings, false, true);
        return;
    }
    if (get<BYTE>(map, kMapNoise) && settings.enabled && settings.gpsNoise)
        timed_capture(map, settings, true);
}
bool install_map_hook() {
    if (MH_CreateHook((void *)kMapDraw, (void *)map_draw_detour, (void **)&originalMapDraw) != MH_OK ||
        MH_CreateHook((void *)kMapUpdate, (void *)map_update_detour, (void **)&originalMapUpdate) != MH_OK ||
        MH_EnableHook((void *)kMapDraw) != MH_OK || MH_EnableHook((void *)kMapUpdate) != MH_OK)
        return log_line("Minimap hook failed; disabled"), false;
    log_line("Minimap hook enabled");
    return true;
}
