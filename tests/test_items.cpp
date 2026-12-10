// c++ -std=c++17 tests/test_items.cpp -o build/test_items && build/test_items
#include <cassert>
#include <cstring>
#include <cstdio>
#include "../src/geometry.h"
#include "../src/items.h"
#include "../src/map_fade.h"
#include "../src/re5_items.h"
#include "../src/rank.h"

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }
static void put_floor(unsigned char *table, int index, int id, float base) {
    memcpy(table + index * kFloorEntry, &id, 4);
    memcpy(table + index * kFloorEntry + 8, &base, 4);
}

int main() {
    assert(near(zoom_scale(10, 5, 3), 1) && near(zoom_scale(5, 5, 3), 1) && near(zoom_scale(0, 5, 3), 3));
    assert(near(zoom_scale(2.5f, 5, 3), 2) && near(zoom_scale(1, 0, 3), 1));
    assert(floor_alpha(false, FloorHidden, 0x60) == 0xff && floor_alpha(true, FloorHidden, 0x60) == 0);
    assert(floor_alpha(true, FloorFaded, 0x60) == 0x60 && floor_alpha(true, FloorShown, 0x60) == 0xff);
    MapFade fade;
    assert(fade.update(1000, false) == 0);
    assert(fade.update(1100, true) == 0);
    assert(fade.update(1160, true) == 60);
    assert(fade.update(1190, false) == 0); // hide immediately during fade-in
    assert(fade.update(1220, true) == 0);
    assert(fade.update(1280, true) == 60);
    assert(fade.update(1500, true) == MapFade::durationMs);
    assert(fade.update(2000, false) == 0);
    assert(fade.update(2180, false) == 0);
    assert(fade.update(2200, true, true) == MapFade::durationMs);
    assert(fade.update(2210, false, true) == 0);
    assert(fade.update(2220, true, true) == MapFade::durationMs);
    assert(fade.update(2230, false) == 0);

    assert(item_id_from_class("uIt0301") == 0x301);
    assert(item_id_from_class("uIt050A") == 0x50a);
    assert(item_id_from_class("uItem") == -1);
    assert(item_id_from_class("uWeapon") == -1);
    assert(item_id_from_class("uIt03g1") == -1);
    // Names in both languages for the overlay (re5_items.h); files have none and fall back to the game's text.
    assert(re5_item(0x608) && !strcmp(re5_item(0x608)->name_en, "Combo Bonus") && !strcmp(re5_item(0x608)->name_ko, "콤보 보너스"));
    assert(!re5_item(0x7ff));
    // Treasure bits (record +0x19c) follow the game's table order: Gold ring is bit 0, Diamond (Brilliant) bit 49.
    assert(kTreasureTypeCount == 50);
    const uint32_t none[2] = {0, 0}, ringAndBrilliant[2] = {1, 1u << 17};
    assert(treasure_missing(none, 0x417) && treasure_missing(none, 0x47e));
    assert(!treasure_missing(ringAndBrilliant, 0x417) && !treasure_missing(ringAndBrilliant, 0x47e));
    assert(treasure_missing(ringAndBrilliant, 0x418));
    assert(!treasure_missing(none, 0x401) && !treasure_missing(none, 0x426)); // gold and the unused beetle
    // A treasure list as logged in 2-1: {id, count} pairs; empty and zero-count entries and non-treasures add nothing.
    uint16_t list[kTreasureListEntries * 2] = {0x41a, 2, 0x420, 4, 0x474, 1, 0x403, 3, 0x450, 0};
    uint32_t held[2] = {0, 0};
    add_treasure_list(list, held);
    assert(!treasure_missing(held, 0x41a) && !treasure_missing(held, 0x420) && !treasure_missing(held, 0x474));
    assert(treasure_missing(held, 0x450) && treasure_missing(held, 0x417));
    // Facing: identity looks along +Z; a 90 degree turn about Y (q = (0, sin 45, 0, cos 45)) looks along +X.
    float fx, fz;
    facing_xz(0, 0, 0, 1, fx, fz);
    assert(fx == 0 && fz == 1);
    facing_xz(0, .70710678f, 0, .70710678f, fx, fz);
    assert(fx > .999f && fz < 1e-5f && fz > -1e-5f);
    // View projection: a camera at the origin looking down -Z (right-handed, 90 degree field, square) puts a point
    // straight ahead at the center, one to the right of center on the right edge, and refuses one behind it.
    const float view[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float projection[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, -1, 0, 0, -1, 0};
    float vp[16], u = -1, v = -1;
    multiply4(view, projection, vp);
    assert(project_view(vp, 0, 0, -500, u, v) && u == .5f && v == .5f);
    assert(project_view(vp, 500, 500, -500, u, v) && u == 1 && v == 0);
    assert(!project_view(vp, 0, 0, 500, u, v));
    const float moved[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -100, 0, 0, 1}; // camera 100 to the right
    multiply4(moved, projection, vp);
    assert(project_view(vp, 100, 0, -500, u, v) && u == .5f);
    // Minimap labels: right of the marker when they fit, else left, else right (clipped). Minimap spans 100..300.
    assert(label_x(150, 10, 50, 100, 300) == 160);  // room on the right
    assert(label_x(280, 10, 50, 100, 300) == 220);  // past the right edge: left of the marker
    assert(label_x(200, 10, 250, 100, 300) == 210); // too wide for either side: right
    assert(label_x(240, 10, 50, 100, 300) == 250);  // ends exactly on the edge: still right
    // Chapter rank (0xc435d0) with the 1-1 table read from the game (0x10cac50).
    const RankRow ch11[kRankRows] = {{70, 20, 0, 720}, {60, 15, 1, 1020}, {50, 10, 2, 1320}};
    int g[kRankCategories];
    assert(chapter_rank(ch11, 70, 20, 0, 720, g) == RankS && g[0] == 0 && g[3] == 0);  // every S threshold met exactly
    assert(chapter_rank(ch11, 69.9f, 20, 0, 721, g) == RankS && g[0] == 1 && g[3] == 1); // sum 2 is still S
    assert(chapter_rank(ch11, 55, 12, 2, 1300, g) == RankB && g[0] == 2 && g[1] == 2 && g[2] == 2 && g[3] == 2); // sum 8
    assert(chapter_rank(ch11, 40, 20, 0, 720, g) == RankA && g[0] == 3);            // sum 3: one category missed
    assert(chapter_rank(ch11, 60, 15, 1, 1320, g) == RankA);                        // 1+1+1+2 = 5
    assert(chapter_rank(ch11, 49, 9, 3, 1321, g) == RankC && g[0] == 3 && g[3] == 3); // nothing met: 12
    assert(chapter_rank(ch11, 49, 9, 2, 1020, g) == RankB);                         // 3+3+2+1 = 9
    assert(chapter_rank(ch11, 49, 9, 3, 1020, g) == RankB);                         // 3+3+3+1 = 10, still B
    assert(chapter_rank(ch11, 49, 9, 3, 1300, g) == RankC);                         // 3+3+3+2 = 11
    assert(rank_accuracy(0, 0) == 0 && rank_accuracy(4, 3) == 75 && rank_accuracy(2, 5) == 100); // hits capped at shots
    assert(item_id_from_class("uWp06") == 0x106); // weapons lying or locked away: uWp<low byte>
    assert(item_id_from_class("uWp1c") == 0x11c);
    assert(item_id_from_class("uWp1") == -1);
    assert(item_id_from_class("uWp1cX") == -1);
    assert(item_category(0x102) == CatWeapon);
    assert(item_category(0x201) == CatAmmo);
    assert(item_category(0x301) == CatRecovery);
    assert(item_category(0x401) == CatTreasure); // silver coin
    assert(item_category(0x502) == CatKey);
    assert(item_category(0x600) == CatSpecial);
    assert(item_category(0x709) == CatFile);
    assert(item_category(0) == CatOther);

    const unsigned dropping[] = {0, 2, 3, 5, 6, 9, 10}, silent[] = {1, 4, 7, 8, 11, 0xb5};
    for (unsigned t : dropping)
        assert(crate_type_drops(t));
    for (unsigned t : silent)
        assert(!crate_type_drops(t));

    // Three floors with bases 0, 500, 1000, then the end marker.
    unsigned char table[kFloorEntry * 10] = {};
    put_floor(table, 0, 0, -1e9f);
    put_floor(table, 1, 1, 500);
    put_floor(table, 2, 2, 1000);
    put_floor(table, 3, 0xffff, 0);
    assert(floor_for_height(table, -20) == 0);
    assert(floor_for_height(table, 499) == 0);
    assert(floor_for_height(table, 500) == 1);
    assert(floor_for_height(table, 2000) == 2);

    float x = 50, y = 50;
    assert(!clamp_to_rect(x, y, 0, 0, 100, 100, 5) && x == 50 && y == 50);
    x = 250, y = 50;
    assert(clamp_to_rect(x, y, 0, 0, 100, 100, 5) && near(x, 95) && near(y, 50));
    x = 50, y = -100;
    assert(clamp_to_rect(x, y, 0, 0, 100, 100, 5) && near(x, 50) && near(y, 5));
    x = 300, y = 300;
    assert(clamp_to_rect(x, y, 0, 0, 100, 100, 5) && near(x, 95) && near(y, 95));
    puts("items ok");
}
