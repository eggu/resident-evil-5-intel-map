// Item categories for the minimap markers. Item IDs come from the item unit's ItemId field (game.cpp);
// the high byte groups them, confirmed against the game's item names (mes_item).
#pragma once
#include <cstdint>
#include <cstring>

enum Category { CatWeapon, CatAmmo, CatRecovery, CatTreasure, CatKey, CatSpecial, CatFile, CatOther, CategoryCount };
static const char *const categoryNames[CategoryCount] = {"Weapon", "Ammo", "Recovery", "Treasure", "Key", "Special", "File", "Other"};
static const char *const categoryHints[CategoryCount] = {
    "guns, knife, grenades", "ammunition", "herbs, spray, eggs", "coins, gems, gold bars",
    "keys, card keys", "armor, stone map", "documents", "unclassified"};
static const uint32_t categoryColors[CategoryCount] = { // ImGui ABGR
    0xffff9650, 0xff28a0ff, 0xff50dc50, 0xff00d7ff, 0xff4848ff, 0xffffff50, 0xffdc50ff, 0xffc8c8c8};
enum Shape { ShapeDiamond, ShapeTriangle, ShapePlus, ShapeCircle, ShapeHexagon, ShapeInvTriangle, ShapePage, ShapeDot };
static const Shape categoryShapes[CategoryCount] = {
    ShapeDiamond, ShapeTriangle, ShapePlus, ShapeCircle, ShapeHexagon, ShapeInvTriangle, ShapePage, ShapeDot};

static const int kComboBonus = 0x608; // The Mercenaries: picked up to extend combo time

// The 50 treasures of "They Belong in a Museum" (game table 0x10cb6a0). A pickup adds to the live treasure lists
// ([0x11b27dc] + 0x260 + slot * 0xd8, 0x7e9d80); checkpoints copy them to cGameInfo and the player's record (+0x3b00),
// and the first time a kind arrives there the game sets its bit at record +0x19c (0x7bb7d0), never cleared. The
// achievement itself (0x7b9a50) asks for all 50 held at once in the record list.
static const uint16_t kTreasureTypes[] = {
    0x417, 0x418, 0x419, 0x41a, 0x41b, 0x41c, 0x41d, 0x41e, 0x41f, 0x420, 0x421, 0x422, 0x423, 0x424, 0x425,
    0x450, 0x451, 0x452, 0x453, 0x454, 0x457, 0x458, 0x459, 0x45a, 0x45b, 0x45e, 0x45f, 0x460, 0x461, 0x462,
    0x465, 0x466, 0x467, 0x468, 0x469, 0x46c, 0x46d, 0x46e, 0x46f, 0x470, 0x473, 0x474, 0x475, 0x476, 0x477,
    0x47a, 0x47b, 0x47c, 0x47d, 0x47e};
static const int kTreasureTypeCount = sizeof kTreasureTypes / sizeof kTreasureTypes[0];
static const int kTreasureListEntries = 54; // {u16 id, u16 count}
inline int treasure_index(int id) {
    for (int i = 0; i < kTreasureTypeCount; i++)
        if (kTreasureTypes[i] == id)
            return i;
    return -1;
}
// Bits in kTreasureTypes order: does `bits` lack this treasure? False for anything that is not one of the 50.
inline bool treasure_missing(const uint32_t bits[2], int id) {
    int i = treasure_index(id);
    return i >= 0 && !(bits[i >> 5] >> (i & 31) & 1);
}
inline void add_treasure_list(const uint16_t *list, uint32_t bits[2]) {
    for (int k = 0; k < kTreasureListEntries; k++) {
        int i = treasure_index(list[k * 2]);
        if (i >= 0 && list[k * 2 + 1])
            bits[i >> 5] |= 1u << (i & 31);
    }
}

inline Category item_category(int id) {
    switch (id >> 8) {
    case 1: return CatWeapon;
    case 2: return CatAmmo;
    case 3: return CatRecovery;
    case 4: return CatTreasure;
    case 5: return CatKey;
    case 6: return CatSpecial;
    case 7: return CatFile;
    default: return CatOther;
    }
}

// Container types that give an item (0xa940a0 table: type-hash low byte 0, 2, 3, 5, 6, 9 or 10).
inline bool crate_type_drops(unsigned type) {
    static const unsigned char drops[11] = {1, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1};
    return type < 11 && drops[type];
}

// "uIt0301" -> 0x301, "uWp06" (a weapon) -> 0x106; anything else (uItem, uItemDC, uWeapon...) -> -1.
inline int item_id_from_class(const char *name) {
    bool weapon = !strncmp(name, "uWp", 3) && strlen(name) == 5;
    if (!weapon && (strncmp(name, "uIt", 3) || strlen(name) != 7))
        return -1;
    int id = weapon ? 1 : 0, end = weapon ? 5 : 7;
    for (int i = 3; i < end; i++) {
        char c = name[i];
        int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0)
            return -1;
        id = id * 16 + digit;
    }
    return id;
}
