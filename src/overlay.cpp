// Render-thread drawing: minimap markers, item names, the settings panel and the developer overlay.
// Names come from the item table in the chosen language (re5_items.h); without a usable name or Korean font they
// are drawn from the game's own message font texture, in the game's language.
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "imgui.h"
#include "geometry.h"
#include "map.h"
#include "map_fade.h"
#include "re5_items.h"

// ---- Language ----
// Every text is written as T(English, Korean). Korean needs the Hangul font (main.cpp); without it texts stay English.
static bool koreanText, koreanWanted; // render thread, this frame (koreanText: wanted and the font loaded)
static bool korean_wanted(const Settings &settings) {
    return settings.language == LanguageKorean ||
           (settings.language == LanguageAuto && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN);
}
static const char *T(const char *en, const char *ko) { return koreanText ? ko : en; }
static const char *const koCategoryNames[CategoryCount] = {"무기", "탄약", "회복", "보물", "열쇠", "특수", "파일", "기타"};
static const char *const koCategoryHints[CategoryCount] = {"총, 나이프, 수류탄", "탄약", "허브, 스프레이, 계란", "금화·은화, 보석, 금괴",
                                                           "열쇠, 카드 키", "아머, 석판 지도", "문서", "분류 없음"};

static const float kGuiWidth = 1280, kGuiHeight = 720; // layout space of the HUD
// The game keeps the HUD at 16:9 in its back buffer: one scale, centered (pillarboxed on wider screens, letterboxed
// on narrower ones). The back buffer is then stretched to the window, whose pixels ImGui works in (they differ under
// Wine: 3440x1440 buffer in a 3446x1472 window). A fixed GuiScale keeps the top left.
struct Hud {
    float scaleX, scaleY, x, y;
    // The minimap during GPS noise: HUD points spread by zoom and turned by (cosA, sinA) around (cx, cy).
    float zoom = 1, cx = 0, cy = 0, cosA = 1, sinA = 0;
    ImVec2 at(float hx, float hy) const {
        float dx = (hx - cx) * zoom, dy = (hy - cy) * zoom;
        return ImVec2(x + (cx + dx * cosA - dy * sinA) * scaleX, y + (cy + dx * sinA + dy * cosA) * scaleY);
    }
};
static Hud hud_transform(const Settings &settings) {
    ImVec2 size = ImGui::GetIO().DisplaySize;
    if (settings.guiScale > 0)
        return Hud{settings.guiScale, settings.guiScale, 0, 0};
    int backWidth, backHeight;
    back_buffer_size(backWidth, backHeight);
    float w = backWidth > 0 ? (float)backWidth : size.x, h = backHeight > 0 ? (float)backHeight : size.y;
    float scale = std::fmin(w / kGuiWidth, h / kGuiHeight), toX = size.x / w, toY = size.y / h;
    return Hud{scale * toX, scale * toY, (w - kGuiWidth * scale) / 2 * toX, (h - kGuiHeight * scale) / 2 * toY};
}
// Sizes are set as pixels at 1080p and grow with the HUD, so they keep their size next to the minimap on larger
// screens. ImGui's own text (labels, counts) is scaled the same way through these helpers.
static const float kReferenceHudScale = 1.5f; // 1080p
static float textScale = 1;                     // render thread, set by draw_map
static float ui_scale(const Settings &settings, const Hud &h) {
    return settings.guiScale > 0 ? 1 : h.scaleY / kReferenceHudScale;
}
static const float kBaseTextSize = 13; // ImGui's default font size; the Korean font is baked larger but drawn at this
static float text_height() { return kBaseTextSize * textScale; }
static ImVec2 text_size(const char *text) {
    ImVec2 size = ImGui::CalcTextSize(text);
    return ImVec2(size.x * textScale, size.y * textScale);
}
// Opacity: markers and names are drawn as usual, then their vertices are faded. While a fade is open, each name
// fades itself at once and keeps its vertex range so the marker pass skips it.
static struct {
    bool open;
    float names;
    ImVector<int> ranges; // start, end pairs in the draw list's vertex buffer, in drawing order
} fade;
static void fade_vertices(ImDrawList *d, int from, int to, float alpha) {
    for (int i = from; alpha < 1 && i < to; i++) {
        ImU32 &c = d->VtxBuffer[i].col;
        c = (c & 0x00ffffff) | (ImU32)((c >> 24) * alpha + .5f) << 24;
    }
}
static void name_drawn(ImDrawList *d, int from) {
    if (!fade.open)
        return;
    fade_vertices(d, from, d->VtxBuffer.Size, fade.names);
    fade.ranges.push_back(from);
    fade.ranges.push_back(d->VtxBuffer.Size);
}
static int begin_fade(ImDrawList *d, float names) {
    fade.open = true, fade.names = names;
    fade.ranges.resize(0);
    return d->VtxBuffer.Size;
}
static void end_fade(ImDrawList *d, int from, float markers) {
    for (int i = 0; i < fade.ranges.Size; i += 2) {
        fade_vertices(d, from, fade.ranges[i], markers);
        from = fade.ranges[i + 1];
    }
    fade_vertices(d, from, d->VtxBuffer.Size, markers);
    fade.open = false;
}
static void add_text(ImDrawList *d, ImVec2 at, ImU32 color, const char *text) {
    int from = d->VtxBuffer.Size;
    d->AddText(nullptr, text_height(), at, color, text);
    name_drawn(d, from);
}
// Message font: 36-pixel cells, glyph advance in units where 126 is a full cell.
static const float kCell = 36, kFullAdvance = 126;
static const ImU32 kOutline = 0xc0000000, kOtherFloorAlpha = 0x60;
static const ImU32 kNewTreasureColor = 0xffff66ff; // pink: a treasure kind still missing (Settings::newTreasures)
// ABGR: checkpoint green, door light blue, event violet.
static const ImU32 areaColors[] = {0xff50e050, 0xffffc040, 0xffff60c0, 0xfff0f0f0, 0xff40a0ff};
static const char *const areaNames[] = {"checkpoint", "door", "event", "examine", "device"};

// ---- Message font texture ----
// The rTexture of the message font holds an IDirect3DTexture9; it is found by comparing against the vtable
// of a texture created on the same device.
struct FontTexture { IDirect3DTexture9 *texture; float width, height; };
static HMODULE module_of(const void *address) {
    HMODULE module = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)address, &module);
    return module;
}
// A texture of this device: a COM object whose QueryInterface lives in the device's D3D9 module.
static bool as_texture(void *p, HMODULE d3d, FontTexture &out) {
    if (!readable(p, 4) || !readable(*(void **)p, 12) || module_of((*(void ***)p)[0]) != d3d)
        return false;
    IDirect3DTexture9 *texture = nullptr;
    if (FAILED(((IUnknown *)p)->QueryInterface(IID_IDirect3DTexture9, (void **)&texture)) || !texture)
        return false;
    D3DSURFACE_DESC desc;
    bool ok = SUCCEEDED(texture->GetLevelDesc(0, &desc)) && desc.Width >= kCell && desc.Height >= kCell;
    if (ok)
        out = FontTexture{texture, (float)desc.Width, (float)desc.Height};
    texture->Release(); // the game keeps its own reference for as long as the font is loaded
    return ok;
}
// Where the texture was found: pointer at resource + first, then (when second >= 0) at that object + second.
struct TexturePath { unsigned first; int second; };
static void *follow(BYTE *resource, TexturePath path) {
    void *p = readable(resource, path.first + 4) ? get<void *>(resource, path.first) : nullptr;
    if (path.second >= 0)
        p = readable(p, path.second + 4) ? get<void *>((BYTE *)p, path.second) : nullptr;
    return p;
}
static FontTexture font_texture(IDirect3DDevice9 *device) {
    static BYTE *lastResource;
    static TexturePath foundPath;
    static FontTexture found;
    HMODULE d3d = module_of((*(void ***)device)[0]);
    // The texture can be recreated inside the same resource (device reset, reload): check it every frame,
    // and look for it again at most once a second while it is missing.
    static DWORD lastScan;
    static void *logged = (void *)1;
    BYTE *resource = message_font_texture();
    if (found.texture && resource == lastResource && follow(resource, foundPath) == found.texture)
        return found;
    DWORD now = GetTickCount();
    if (!found.texture && resource == lastResource && now - lastScan < 1000)
        return found;
    lastScan = now;
    lastResource = resource;
    found = FontTexture{};
    static const unsigned kResourceSize = 0xe8, kInnerSize = 0x40;
    for (unsigned first = 0; !found.texture && readable(resource, kResourceSize) && first < kResourceSize; first += 4) {
        BYTE *p = get<BYTE *>(resource, first);
        if (as_texture(p, d3d, found)) {
            foundPath = TexturePath{first, -1};
            break;
        }
        for (int second = 0; readable(p, kInnerSize) && second < (int)kInnerSize; second += 4)
            if (as_texture(get<void *>(p, second), d3d, found)) {
                foundPath = TexturePath{first, second};
                break;
            }
    }
    if (found.texture == logged)
        return found;
    logged = found.texture;
    char line[96];
    if (found.texture)
        snprintf(line, sizeof line, "Message font texture %.0fx%.0f at +0x%x/%d", found.width, found.height, foundPath.first, foundPath.second);
    else
        snprintf(line, sizeof line, "Message font texture not found (resource %08lx)", (unsigned long)(uintptr_t)resource);
    log_line(line);
    return found;
}
static float name_width(const ItemName &name, float size) {
    float width = 0;
    for (int i = 0; i < name.count; i++)
        width += name.advance[i] * kCell / kFullAdvance * size / kCell;
    return width;
}
static void draw_name(ImDrawList *draw, const FontTexture &font, const ItemName &name, ImVec2 at, float size, ImU32 color) {
    float scale = size / kCell, x = at.x;
    int columns = (int)(font.width / kCell), from = draw->VtxBuffer.Size;
    draw->AddRectFilled(ImVec2(at.x - 2, at.y - 1), ImVec2(at.x + name_width(name, size) + 2, at.y + size + 1), 0x99000000, 2);
    for (int i = 0; i < name.count; i++) {
        float advance = name.advance[i] * kCell / kFullAdvance;
        float cx = (name.cell[i] % columns) * kCell, cy = (name.cell[i] / columns) * kCell;
        if (cy + kCell <= font.height) {
            // Glyphs sit at the left of their cell; never sample outside the cell.
            float shown = advance < kCell ? advance : kCell;
            float u0 = cx / font.width, v0 = cy / font.height, left = x;
            draw->AddImage((ImTextureID)(intptr_t)font.texture, ImVec2(left, at.y), ImVec2(left + shown * scale, at.y + size), ImVec2(u0, v0),
                           ImVec2(u0 + shown / font.width, v0 + kCell / font.height), color);
        }
        x += advance * scale;
    }
    name_drawn(draw, from);
}

// ---- Shapes ----
static void fill_shape(ImDrawList *d, Shape shape, ImVec2 p, float r, ImU32 color) {
    switch (shape) {
    case ShapeDiamond:
        d->AddQuadFilled(ImVec2(p.x, p.y - r * 1.2f), ImVec2(p.x + r, p.y), ImVec2(p.x, p.y + r * 1.2f), ImVec2(p.x - r, p.y), color);
        break;
    case ShapeTriangle:
        d->AddTriangleFilled(ImVec2(p.x, p.y - r * 1.1f), ImVec2(p.x + r, p.y + r * .8f), ImVec2(p.x - r, p.y + r * .8f), color);
        break;
    case ShapeInvTriangle:
        d->AddTriangleFilled(ImVec2(p.x - r, p.y - r * .8f), ImVec2(p.x + r, p.y - r * .8f), ImVec2(p.x, p.y + r * 1.1f), color);
        break;
    case ShapePlus: {
        float w = r * .42f;
        d->AddRectFilled(ImVec2(p.x - r, p.y - w), ImVec2(p.x + r, p.y + w), color);
        d->AddRectFilled(ImVec2(p.x - w, p.y - r), ImVec2(p.x + w, p.y + r), color);
        break;
    }
    case ShapeCircle: d->AddCircleFilled(p, r, color); break;
    case ShapeHexagon: d->AddNgonFilled(p, r * 1.1f, color, 6); break;
    case ShapePage: d->AddRectFilled(ImVec2(p.x - r * .75f, p.y - r), ImVec2(p.x + r * .75f, p.y + r), color); break;
    case ShapeDot: d->AddCircleFilled(p, r * .65f, color); break;
    }
}
static ImU32 with_alpha(ImU32 color, ImU32 alpha) { return (color & 0x00ffffff) | alpha << 24; }
static void draw_shape(ImDrawList *d, Shape shape, ImVec2 p, float r, ImU32 color) {
    fill_shape(d, shape, p, r + 1.5f, with_alpha(kOutline, color >> 24 == 0xff ? 0xc0 : 0x50));
    fill_shape(d, shape, p, r, color);
}
static void draw_crate(ImDrawList *d, ImVec2 p, float r, ImU32 color) {
    float s = r * 1.35f;
    d->AddRect(ImVec2(p.x - s, p.y - s), ImVec2(p.x + s, p.y + s), with_alpha(kOutline, color >> 24 == 0xff ? 0xc0 : 0x50), 0, 0, 4);
    d->AddRect(ImVec2(p.x - s, p.y - s), ImVec2(p.x + s, p.y + s), color, 0, 0, 2);
}
// An item's name in the chosen language from the item table, on a dark band; returns its width (with no draw list,
// only measures). Korean without the Hangul font, or an item the table has no name for (files), falls back to the
// game's own name in its font.
static float draw_item_label(ImDrawList *d, const FontTexture &font, int id, ImVec2 at, float size, ImU32 color) {
    const Re5Item *item = id >= 0 && id <= 0xffff ? re5_item((uint16_t)id) : nullptr;
    const char *text = item ? (koreanText ? item->name_ko : item->name_en) : nullptr;
    bool tableName = text && *text && (koreanText || !koreanWanted);
    if (tableName) {
        ImVec2 size2 = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, text);
        if (!d)
            return size2.x;
        int from = d->VtxBuffer.Size;
        d->AddRectFilled(ImVec2(at.x - 2, at.y - 1), ImVec2(at.x + size2.x + 2, at.y + size2.y + 1), 0x99000000, 2);
        d->AddText(nullptr, size, at, color, text);
        name_drawn(d, from);
        return size2.x;
    }
    ItemName name;
    if (!font.texture || !item_name(id, name))
        return 0;
    if (d)
        draw_name(d, font, name, at, size, color);
    return name_width(name, size);
}
// Examine spots ("?") and puzzles/devices ("!"): a ring with a glyph.
static void draw_action_icon(ImDrawList *d, ImVec2 p, float r, ImU32 color, const char *glyph) {
    d->AddCircleFilled(p, r * 1.3f, with_alpha(0xff000000, 0xa0));
    d->AddCircle(p, r * 1.3f, color, 0, 1.5f);
    ImVec2 size = text_size(glyph);
    d->AddText(nullptr, text_height(), ImVec2(p.x - size.x / 2, p.y - size.y / 2), color, glyph); // part of the marker, not a name
}
static void draw_edge_arrow(ImDrawList *d, ImVec2 p, ImVec2 from, float r, ImU32 color) {
    float dx = p.x - from.x, dy = p.y - from.y, length = std::sqrt(dx * dx + dy * dy);
    if (length < 1e-3f)
        return;
    dx /= length, dy /= length;
    ImVec2 tip(p.x + dx * r, p.y + dy * r), a(p.x - dx * r + dy * r * .8f, p.y - dy * r - dx * r * .8f), b(p.x - dx * r - dy * r * .8f, p.y - dy * r + dx * r * .8f);
    d->AddTriangleFilled(tip, a, b, color);
    d->AddTriangle(tip, a, b, kOutline, 1.5f);
}

// ---- Enemies and, during GPS noise, the player (green arrow) ----
static const ImU32 kEnemyColor = 0xff3030ff, kPlayerArrowColor = 0xff40e040;
static const ImU32 kChickenColor = 0xffffffff;
static void draw_enemy_glyph(ImDrawList *d, ImVec2 p, float r, bool elite, ImU32 alpha, ImU32 color = kEnemyColor) {
    float cross = elite ? r * .43f : r;
    for (int pass = 0; pass < 2; pass++) {
        ImU32 c = pass ? with_alpha(color, alpha) : kOutline;
        float width = pass ? 2.f : 4.f;
        if (elite)
            d->AddCircle(p, r, c, 0, width);
        d->AddLine(ImVec2(p.x - cross, p.y - cross), ImVec2(p.x + cross, p.y + cross), c, width);
        d->AddLine(ImVec2(p.x - cross, p.y + cross), ImVec2(p.x + cross, p.y - cross), c, width);
    }
}
static void draw_enemy(ImDrawList *d, const Marker &m, const Settings &settings, const Hud &h, ImVec2 a, ImVec2 b) {
    ImVec2 p = h.at(m.x, m.y);
    const bool elite = m.kind == KindEliteEnemy;
    float r = elite ? fmaxf(5.5f, settings.markerSize * 1.4f) : settings.markerSize * .7f;
    if (p.x < a.x - r || p.x > b.x + r || p.y < a.y - r || p.y > b.y + r) // ponytail: no edge arrows, enemies are many
        return;
    draw_enemy_glyph(d, p, r, elite, m.otherFloor ? kOtherFloorAlpha : 0xff, m.kind == KindChicken ? kChickenColor : kEnemyColor);
}
static void draw_player_arrow(ImDrawList *d, const Snapshot &s, const Settings &settings, const Hud &h) {
    ImVec2 p = h.at(s.playerX, s.playerY), ahead = h.at(s.aheadX, s.aheadY);
    draw_edge_arrow(d, p, ImVec2(2 * p.x - ahead.x, 2 * p.y - ahead.y), settings.markerSize * 1.3f, kPlayerArrowColor);
}
static void draw_partner_arrow(ImDrawList *d, ImVec2 p, ImVec2 ahead, float r, ImU32 color) {
    float dx = ahead.x - p.x, dy = ahead.y - p.y;
    float length = std::hypot(dx, dy);
    if (std::isfinite(length) && length > 1e-3f) {
        dx /= length;
        dy /= length;
    } else {
        dx = 0;
        dy = -1;
    }
    const ImVec2 points[] = {
        {p.x + dx * r, p.y + dy * r},
        {p.x - (dx + dy) * r * .8f, p.y - (dy - dx) * r * .8f},
        {p.x - dx * r * .35f, p.y - dy * r * .35f},
        {p.x - (dx - dy) * r * .8f, p.y - (dy + dx) * r * .8f},
    };
    d->AddConcavePolyFilled(points, 4, color);
    d->AddPolyline(points, 4, kOutline, ImDrawFlags_Closed, 1.f);
}

// ---- BSAA emblem: five-pointed star ----
static const ImU32 kEmblemColor = 0xfff0c050; // ABGR light blue
static void fill_star(ImDrawList *d, ImVec2 p, float r, ImU32 color) {
    ImVec2 points[10];
    for (int i = 0; i < 10; i++) {
        float angle = -1.5707963f + i * 0.6283185f, radius = i % 2 ? r * .45f : r;
        points[i] = ImVec2(p.x + std::cos(angle) * radius, p.y + std::sin(angle) * radius);
    }
    for (int i = 0; i < 10; i++) // triangles from the center keep the concave star correct
        d->AddTriangleFilled(p, points[i], points[(i + 1) % 10], color);
}
static const ImU32 kScoreStarColor = 0xff40d0ff; // ABGR gold
// BSAA emblems (light blue) and Lost in Nightmares score stars (gold) share the star marker.
static void draw_emblem(ImDrawList *d, const Marker &m, const Settings &settings, const Hud &h, ImVec2 a, ImVec2 b, ImVec2 center) {
    bool scoreStar = m.kind == KindScoreStar;
    ImU32 base = scoreStar ? kScoreStarColor : kEmblemColor;
    ImU32 color = m.otherFloor ? with_alpha(base, kOtherFloorAlpha) : base;
    ImVec2 at = h.at(m.x, m.y);
    float r = settings.markerSize * 1.4f, x = at.x, y = at.y;
    if (clamp_to_rect(x, y, a.x, a.y, b.x, b.y, r * 1.2f)) {
        if (settings.offMap)
            draw_edge_arrow(d, ImVec2(x, y), center, settings.markerSize, color);
        return;
    }
    fill_star(d, ImVec2(x, y), r + 1.5f, with_alpha(kOutline, color >> 24 == 0xff ? 0xc0 : 0x50));
    fill_star(d, ImVec2(x, y), r, color);
    if (settings.names && (settings.otherFloorNames || !m.otherFloor)) {
        char label[32];
        if (scoreStar)
            snprintf(label, sizeof label, "%s", T("Score star", "스코어 스타"));
        else if (m.id >= 0)
            snprintf(label, sizeof label, "BSAA %d", m.id + 1); // game order: 1 is the first emblem of chapter 1-2
        else
            snprintf(label, sizeof label, "BSAA");
        add_text(d, ImVec2(label_x(x, r + 3, text_size(label).x, a.x, b.x), y - text_height() / 2), color, label);
    }
}
// ---- Markers projected into the game view ----
static const ImU32 kTimeBonusColor = 0xff60e060, kComboBonusColor = 0xff30d0ff;
static const ImU32 kPartnerColor = IM_COL32(232, 145, 194, 255);

static bool world_screen_point(const Snapshot &s, const Settings &settings, float x, float y, float z, ImVec2 &p, float &meters) {
    float dx = x - s.playerWorld[0], dy = y - s.playerWorld[1], dz = z - s.playerWorld[2];
    float u, v;
    meters = std::sqrt(dx * dx + dy * dy + dz * dz) / 100;
    if (!std::isfinite(meters) || meters > settings.worldRange || !project_view(s.viewProj, x, y, z, u, v) ||
        u < 0 || u > 1 || v < 0 || v > 1)
        return false;
    ImVec2 size = ImGui::GetIO().DisplaySize;
    p = ImVec2(u * size.x, v * size.y);
    return true;
}
static float banded_text(ImDrawList *d, ImVec2 at, float size, ImU32 color, const char *text) {
    ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, text);
    int from = d->VtxBuffer.Size;
    d->AddRectFilled(ImVec2(at.x - 2, at.y - 1), ImVec2(at.x + extent.x + 2, at.y + extent.y + 1), 0x99000000, 2);
    d->AddText(nullptr, size, at, color, text);
    name_drawn(d, from);
    return extent.x;
}
// Examine spots, devices and co-op points sit on the floor; their game-view icons are drawn this high (cm) above it.
static const float kActionLift = 90;
static void draw_world_marker(ImDrawList *d, const Snapshot &s, const Settings &settings, const FontTexture &font, const Marker &m) {
    ImVec2 p;
    float meters, lift = m.kind == KindPuzzle || m.kind == KindCoop ? kActionLift : 0;
    if (!in_world(marker_display(settings, s, m)) || !world_screen_point(s, settings, m.wx, m.wy + lift, m.wz, p, meters))
        return;
    float r = settings.markerSize * 1.4f;
    ImU32 color = 0xffffffff;
    const char *label = nullptr;
    char emblem[24];
    int item = -1;
    switch (m.kind) {
    case KindEnemy:
    case KindEliteEnemy:
    case KindChicken:
        draw_enemy_glyph(d, p, r, m.kind == KindEliteEnemy, 0xff, m.kind == KindChicken ? kChickenColor : kEnemyColor);
        return;
    case KindEmblem:
    case KindScoreStar:
        color = m.kind == KindScoreStar ? kScoreStarColor : kEmblemColor;
        fill_star(d, p, r + 3.5f, 0xe0000000);
        fill_star(d, p, r + 1.5f, 0xffffffff);
        fill_star(d, p, r, color);
        if (m.kind == KindScoreStar)
            label = T("Score star", "스코어 스타");
        else if (m.id >= 0) {
            snprintf(emblem, sizeof emblem, "BSAA %d", m.id + 1);
            label = emblem;
        } else
            label = "BSAA";
        break;
    case KindPuzzle:
    case KindCoop:
        color = areaColors[AreaDevice];
        draw_action_icon(d, p, r, color, "!");
        if (m.kind == KindCoop)
            label = T("Co-op", "협력");
        else
            item = m.id;
        break;
    case KindTimeBonus:
        color = kTimeBonusColor;
        draw_action_icon(d, p, r, color, "T");
        label = T("Time bonus", "시간 보너스");
        break;
    case KindRandomCrate:
        draw_crate(d, p, r, color);
        break;
    case KindItem:
    case KindCrate:
        item = m.id;
        if (m.kind == KindItem && m.id == kComboBonus) {
            color = kComboBonusColor;
            draw_action_icon(d, p, r, color, "C");
        } else {
            Category cat = item_category(m.id);
            color = categoryColors[cat];
            if (m.kind == KindCrate)
                draw_crate(d, p, r, color);
            draw_shape(d, categoryShapes[cat], p, m.kind == KindCrate ? r * .6f : r, color);
        }
        break;
    }
    if (!settings.names)
        return;
    float textX = p.x + r + 4, nameY = p.y - settings.nameSize / 2;
    if (label)
        textX += banded_text(d, ImVec2(textX, nameY), settings.nameSize, color, label) + 4;
    if (item >= 0) {
        bool missing = settings.newTreasures != TreasuresOff && treasure_is_missing(s, settings, item);
        textX += draw_item_label(d, font, item, ImVec2(textX, nameY), settings.nameSize, missing ? kNewTreasureColor : 0xffffffff) + 4;
    }
    char distance[16];
    snprintf(distance, sizeof distance, "%.0f m", meters);
    banded_text(d, ImVec2(textX, nameY), settings.nameSize, 0xffd0d0d0, distance);
}
static void draw_world(const Snapshot &s, const Settings &settings, const FontTexture &font) {
    if (!s.viewValid || !s.hasPlayer)
        return;
    ImDrawList *d = ImGui::GetBackgroundDrawList();
    for (int i = 0; i < s.markerCount; i++)
        draw_world_marker(d, s, settings, font, s.markers[i]);
    for (int i = 0; i < s.areaCount; i++) {
        const Area &a = s.areas[i];
        MarkerDisplay mode = a.kind == AreaExamine ? settings.examine : a.kind == AreaDevice ? settings.devices : MarkerOff;
        ImVec2 p;
        float meters;
        if (in_world(mode) && world_screen_point(s, settings, a.wx, a.wy + kActionLift, a.wz, p, meters))
            draw_action_icon(d, p, settings.markerSize * 1.4f, areaColors[a.kind], a.kind == AreaExamine ? "?" : "!");
    }
    if (in_world(settings.partners))
        for (int i = 0; i < s.extraPartnerCount; i++) {
            const float *w = s.extraPartners[i].world;
            ImVec2 p;
            float meters;
            if (world_screen_point(s, settings, w[0], w[1], w[2], p, meters))
                draw_partner_arrow(d, p, ImVec2(p.x, p.y - 1), settings.markerSize * 1.7f, kPartnerColor);
        }
    float u, v;
    if (settings.developer && project_view(s.viewProj, s.playerWorld[0], s.playerWorld[1], s.playerWorld[2], u, v)) {
        ImVec2 size = ImGui::GetIO().DisplaySize, p(u * size.x, v * size.y);
        d->AddLine(ImVec2(p.x - 10, p.y), ImVec2(p.x + 10, p.y), 0xffffffff, 2);
        d->AddLine(ImVec2(p.x, p.y - 10), ImVec2(p.x, p.y + 10), 0xffffffff, 2);
    }
}

// Below the minimap: emblems found in this chapter and overall, from the game's own record.
static const char *const chapterNames[] = {"1-1", "1-2", "2-1", "2-2", "2-3", "3-1", "3-2", "3-3",
                                           "4-1", "4-2", "5-1", "5-2", "5-3", "6-1", "6-2", "6-3"};
static bool story_stage(int stage) {
    int area = stage / 100;
    return area >= 1 && area <= 5 && area != 4; // s4xx are The Mercenaries and Versus, s6xx and up the extra episodes
}
static void draw_emblem_count(ImDrawList *d, const Snapshot &s, ImVec2 a, ImVec2 b) {
    char text[64];
    ImU32 color = kEmblemColor, textColor = kEmblemColor;
    if (s.stage / 100 == 7) { // Lost in Nightmares: no record known, so the stars still standing here
        color = textColor = kScoreStarColor;
        snprintf(text, sizeof text, T("Score stars here: %d", "이 구역 스코어 스타: %d"), s.scoreStars);
    } else if (!story_stage(s.stage) || s.emblemTotal <= 0 || s.emblemFoundTotal >= s.emblemTotal || s.chapter < 0 ||
               s.chapter >= (int)(sizeof chapterNames / sizeof *chapterNames)) {
        return; // all emblems found: nothing left to track
    } else if (s.chapterEmblems > 0)
        snprintf(text, sizeof text, T("BSAA %s: %d/%d   total %d/%d", "BSAA %s: %d/%d   전체 %d/%d"), chapterNames[s.chapter], s.chapterFound,
                 s.chapterEmblems,
                 s.emblemFoundTotal, s.emblemTotal);
    else
        snprintf(text, sizeof text, T("BSAA %s: none   total %d/%d", "BSAA %s: 없음   전체 %d/%d"), chapterNames[s.chapter], s.emblemFoundTotal,
                 s.emblemTotal);
    ImVec2 size = text_size(text), at(a.x, b.y + 4);
    d->AddRectFilled(ImVec2(at.x - 3, at.y - 2), ImVec2(at.x + size.x + 3, at.y + size.y + 2), 0xa0000000, 3);
    if (color == kEmblemColor && s.chapterEmblems > 0 && s.chapterFound == s.chapterEmblems)
        textColor = 0xff80ff80;
    fill_star(d, ImVec2(at.x - 10 * textScale, at.y + size.y / 2), 5 * textScale, color);
    add_text(d, at, textColor, text);
}
// The Mercenaries, under the minimap at its right edge (the emblem line is on the left): score, its rank and what the next rank needs (the game's own table).
static void draw_mercenaries(ImDrawList *d, const Snapshot &s, float right, float y) {
    static const char *const ranks[] = {"SS", "S", "A", "B", "C", "D"};
    char text[96];
    if (s.merce.next >= 0)
        snprintf(text, sizeof text, T("Kills %d   Score %d   Rank %s   %s at %d", "처치 %d   점수 %d   랭크 %s   %s까지 %d"),
                 s.merce.kills, s.merce.score, ranks[s.merce.rank], ranks[s.merce.rank - 1], s.merce.next);
    else
        snprintf(text, sizeof text, T("Kills %d   Score %d   Rank %s", "처치 %d   점수 %d   랭크 %s"),
                 s.merce.kills, s.merce.score, ranks[s.merce.rank]);
    ImVec2 size = text_size(text), at(right - size.x, y);
    d->AddRectFilled(ImVec2(at.x - 3, at.y - 2), ImVec2(at.x + size.x + 3, at.y + size.y + 2), 0xa0000000, 3);
    add_text(d, at, 0xff80e0ff, text);
}
// Under the minimap at its right edge (the emblem line is on the left): the chapter so far, from the game's own count for the results screen.
static void draw_chapter_stats(ImDrawList *d, const Snapshot &s, float right, float y) {
    if (s.localPlayer < 0 || s.localPlayer > 1 || !s.stats[s.ownStats].valid)
        return;
    const Snapshot::ChapterStats &c = s.stats[s.ownStats];
    int seconds = std::isfinite(c.time) && c.time > 0 ? (int)c.time : 0;
    char time[16], accuracy[32], text[128];
    if (seconds >= 3600)
        snprintf(time, sizeof time, "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    else
        snprintf(time, sizeof time, "%d:%02d", seconds / 60, seconds % 60);
    int hits = c.hits < c.shots ? c.hits : c.shots; // as the results screen counts it (0x716480)
    if (c.shots > 0)
        snprintf(accuracy, sizeof accuracy, "%d%%", hits * 100 / c.shots);
    else
        snprintf(accuracy, sizeof accuracy, "--");
    static const char *const ranks[] = {"S", "A", "B", "C"};
    if (s.rankValid && story_stage(s.stage)) // the table is for the story chapters
        snprintf(text, sizeof text, T("Time %s   Accuracy %s   Kills %d   Deaths %d   Rank %s", "시간 %s   명중률 %s   처치 %d   사망 %d   랭크 %s"),
                 time, accuracy, c.kills, c.deaths, ranks[s.rank]);
    else
        snprintf(text, sizeof text, T("Time %s   Accuracy %s   Kills %d   Deaths %d", "시간 %s   명중률 %s   처치 %d   사망 %d"), time,
                 accuracy, c.kills, c.deaths);
    ImVec2 size = text_size(text), at(right - size.x, y);
    d->AddRectFilled(ImVec2(at.x - 3, at.y - 2), ImVec2(at.x + size.x + 3, at.y + size.y + 2), 0xa0000000, 3);
    add_text(d, at, 0xffe0e0e0, text);
}

// ---- Scenario areas ----
static void draw_areas(ImDrawList *draw, const Snapshot &s, const Settings &settings, const Hud &h, ImVec2 a, ImVec2 b) {
    ImVec2 center((a.x + b.x) / 2, (a.y + b.y) / 2);
    for (int i = 0; i < s.areaCount; i++) {
        const Area &area = s.areas[i];
        if ((area.kind == AreaExamine && !on_map(settings.examine)) || (area.kind == AreaDevice && !on_map(settings.devices)))
            continue;
        ImU32 color = areaColors[area.kind];
        if (area.otherFloor)
            color = with_alpha(color, kOtherFloorAlpha);
        ImVec2 quad[4];
        float cx = 0, cy = 0;
        for (int k = 0; k < 4; k++) {
            quad[k] = h.at(area.x[k], area.y[k]);
            cx += quad[k].x / 4, cy += quad[k].y / 4;
        }
        if (area.kind == AreaExamine || area.kind == AreaDevice) { // small boxes: an icon at the center
            draw_action_icon(draw, ImVec2(cx, cy), settings.markerSize, color, area.kind == AreaExamine ? "?" : "!");
        } else {
            draw->AddConvexPolyFilled(quad, 4, with_alpha(color, area.otherFloor ? 0x18 : 0x40));
            draw->AddPolyline(quad, 4, color, ImDrawFlags_Closed, 2);
        }
        float ex = cx, ey = cy;
        if (area.kind == AreaCheckpoint && settings.offMap && clamp_to_rect(ex, ey, a.x, a.y, b.x, b.y, settings.markerSize * 1.6f))
            draw_edge_arrow(draw, ImVec2(ex, ey), center, settings.markerSize, color);
        if (settings.developer) {
            char label[48];
            snprintf(label, sizeof label, "%s %d/%d b%d s%d h%d t%d", area.besideBreakable ? "examine@break" : areaNames[area.kind],
                     area.sceNo, area.argSceNo, area.boot, area.status, area.hitOn, area.taskStatus);
            add_text(draw, ImVec2(cx, cy), color, label);
        }
    }
}

// Important interaction: a use-item spot with the item it still takes (and "+N" when it takes more), or a co-op spot.
// The Mercenaries bonuses: the time bonus hourglass (green "T") and the combo bonus item (yellow "C", game name).
static void draw_bonus(ImDrawList *d, const FontTexture &font, const Marker &m, const Settings &settings, const Hud &h, ImVec2 a,
                       ImVec2 b, ImVec2 center) {
    bool time = m.kind == KindTimeBonus;
    ImU32 color = time ? kTimeBonusColor : kComboBonusColor;
    if (m.otherFloor)
        color = with_alpha(color, kOtherFloorAlpha);
    ImVec2 at = h.at(m.x, m.y);
    float r = settings.markerSize, x = at.x, y = at.y;
    if (clamp_to_rect(x, y, a.x, a.y, b.x, b.y, r * 1.6f)) {
        if (settings.offMap)
            draw_edge_arrow(d, ImVec2(x, y), center, r, color);
        return;
    }
    draw_action_icon(d, ImVec2(x, y), r, color, time ? "T" : "C");
    if (!settings.names || (m.otherFloor && !settings.otherFloorNames))
        return;
    const char *timeLabel = T("Time bonus", "시간 보너스");
    float width = time ? text_size(timeLabel).x : draw_item_label(nullptr, font, m.id, ImVec2(), settings.nameSize, color);
    float textX = label_x(x, r * 1.6f + 2, width, a.x, b.x);
    if (time)
        add_text(d, ImVec2(textX, y - text_height() / 2), color, timeLabel);
    else
        draw_item_label(d, font, m.id, ImVec2(textX, y - settings.nameSize / 2), settings.nameSize, color);
}
static void draw_puzzle(ImDrawList *d, const FontTexture &font, const Marker &m, const Settings &settings, const Hud &h, ImVec2 a,
                        ImVec2 b, ImVec2 center) {
    ImU32 color = m.otherFloor ? with_alpha(areaColors[AreaDevice], kOtherFloorAlpha) : areaColors[AreaDevice];
    ImVec2 at = h.at(m.x, m.y);
    float r = settings.markerSize, x = at.x, y = at.y;
    if (clamp_to_rect(x, y, a.x, a.y, b.x, b.y, r * 1.6f)) {
        if (settings.offMap)
            draw_edge_arrow(d, ImVec2(x, y), center, r, color);
        return;
    }
    draw_action_icon(d, ImVec2(x, y), r, color, "!");
    if (settings.names && (settings.otherFloorNames || !m.otherFloor)) {
        const char *coop = T("Co-op", "협력");
        char more[8] = "";
        if (m.more)
            snprintf(more, sizeof more, "+%d", m.more);
        bool coopLabel = m.kind == KindCoop, item = !coopLabel && m.id >= 0;
        float nameWidth = coopLabel ? text_size(coop).x : item ? draw_item_label(nullptr, font, m.id, ImVec2(), settings.nameSize, color) : 0;
        float moreWidth = *more ? 2 + text_size(more).x : 0;
        float textX = label_x(x, r * 1.6f + 2, nameWidth + moreWidth, a.x, b.x);
        if (coopLabel)
            add_text(d, ImVec2(textX, y - text_height() / 2), color, coop);
        else if (item)
            draw_item_label(d, font, m.id, ImVec2(textX, y - settings.nameSize / 2), settings.nameSize, color);
        if (*more)
            add_text(d, ImVec2(textX + nameWidth + 2, y - text_height() / 2), color, more);
    }
    if (settings.developer) {
        char label[48];
        snprintf(label, sizeof label, "%s %03x a%x", m.source ? m.source : "?", m.id < 0 ? 0 : m.id, m.action);
        add_text(d, ImVec2(x - r, y + r + 1), color, label);
    }
}

// ---- Minimap ----
static void draw_map(const Snapshot &s, const Settings &base, const FontTexture &font) {
    Hud h = hud_transform(base);
    Settings settings = base; // marker and name sizes in pixels on this screen
    textScale = ui_scale(base, h);
    settings.markerSize *= textScale;
    settings.nameSize *= textScale;
    ImVec2 a = h.at(s.left, s.top), b = h.at(s.right, s.bottom), center((a.x + b.x) / 2, (a.y + b.y) / 2);
    if (s.noise) { // you are at the center then; the game's map is hidden by the noise, so its scale does not matter
        h.zoom = settings.noiseZoom, h.cx = (s.left + s.right) / 2, h.cy = (s.top + s.bottom) / 2;
        float fx = s.aheadX - s.playerX, fy = s.aheadY - s.playerY;
        if (settings.noiseRotate && s.hasPlayer && fx * fx + fy * fy > 1e-6f) { // your facing points up
            float turn = -1.5707963f - std::atan2(fy, fx);
            h.cosA = std::cos(turn), h.sinA = std::sin(turn);
        }
    }
    ImDrawList *draw = ImGui::GetBackgroundDrawList();
    int faded = begin_fade(draw, settings.nameOpacity);
    draw_world(s, settings, font);
    end_fade(draw, faded, settings.markerOpacity);
    if (settings.developer)
        draw->AddRect(a, b, 0xff00ff00);
    if (s.stage / 100 == 7 ? settings.scoreStars : settings.emblems) // outside the clip: one line under the minimap, emblems on the left, rank on the right
        draw_emblem_count(draw, s, a, b);
    if (settings.chapterStats && s.merce.valid)
        draw_mercenaries(draw, s, b.x, b.y + 4);
    else if (settings.chapterStats && (story_stage(s.stage) || s.stage / 100 == 7 || s.stage / 100 == 8))
        draw_chapter_stats(draw, s, b.x, b.y + 4);
    if (s.noise && settings.noiseCover > 0) // dim the game's GPS UNAVAILABLE noise and text under the markers
        draw->AddRectFilled(a, b, IM_COL32(0, 0, 0, (int)(settings.noiseCover * 255 + .5f)));
    if (s.fixedMap) { // 3-1 full map: the whole swamp in one view, so the markers and names inside it are smaller
        settings.markerSize *= .65f;
        settings.nameSize *= .8f;
        textScale *= .8f;
        settings.names = settings.names && settings.fullMapNames;
    }
    draw->PushClipRect(a, b, true);
    const bool hideAnnotations = s.fixedMap && !settings.fullMapMarkers; // the player arrow below and the in-world markers above stay
    faded = begin_fade(draw, settings.nameOpacity);
    if (!hideAnnotations)
        draw_areas(draw, s, settings, h, a, b);
    float r = settings.markerSize;
    for (int pass = 0; pass < 2; pass++) // other floors first, so the current floor stays on top
        for (int i = 0; !hideAnnotations && i < s.markerCount; i++) {
            const Marker &m = s.markers[i];
            if (m.otherFloor != (pass == 0) || !on_map(marker_display(settings, s, m)))
                continue;
            if (m.kind == KindEnemy || m.kind == KindEliteEnemy || m.kind == KindChicken) {
                draw_enemy(draw, m, settings, h, a, b);
                continue;
            }
            if (m.kind == KindTimeBonus || (m.kind == KindItem && m.id == kComboBonus)) {
                draw_bonus(draw, font, m, settings, h, a, b, center);
                continue;
            }
            if (m.kind == KindPuzzle || m.kind == KindCoop) {
                draw_puzzle(draw, font, m, settings, h, a, b, center);
                continue;
            }
            if (m.kind == KindEmblem || m.kind == KindScoreStar) {
                draw_emblem(draw, m, settings, h, a, b, center);
                continue;
            }
            bool random = m.kind == KindRandomCrate;
            Category category = random ? CatOther : item_category(m.id);
            ImU32 color = random ? 0xffffffff : categoryColors[category];
            if (m.otherFloor)
                color = with_alpha(color, kOtherFloorAlpha);
            ImVec2 at = h.at(m.x, m.y);
            float x = at.x, y = at.y;
            if (clamp_to_rect(x, y, a.x, a.y, b.x, b.y, r * 1.6f)) {
                if (settings.offMap)
                    draw_edge_arrow(draw, ImVec2(x, y), center, r, color);
                continue;
            }
            ImVec2 p(x, y);
            if (m.kind != KindItem)
                draw_crate(draw, p, r, color);
            if (!random)
                draw_shape(draw, categoryShapes[category], p, m.kind == KindItem ? r : r * .6f, color);
            if (settings.names && !random && (settings.otherFloorNames || !m.otherFloor)) {
                bool fresh = settings.newTreasures != TreasuresOff && treasure_is_missing(s, settings, m.id);
                ImU32 name = fresh ? kNewTreasureColor : 0xffffffff;
                if (m.otherFloor)
                    name = with_alpha(name, 0x90);
                float width = draw_item_label(nullptr, font, m.id, ImVec2(), settings.nameSize, name);
                draw_item_label(draw, font, m.id, ImVec2(label_x(p.x, r * 1.6f + 2, width, a.x, b.x), p.y - settings.nameSize / 2),
                                settings.nameSize, name);
            }
            if (settings.developer) {
                char label[16];
                snprintf(label, sizeof label, "%03x", m.id < 0 ? 0 : m.id);
                add_text(draw, ImVec2(p.x - r, p.y + r + 1), color, label);
            }
        }
    for (int i = 0; !hideAnnotations && on_map(settings.partners) && i < s.extraPartnerCount; i++) {
        const auto &partner = s.extraPartners[i];
        ImVec2 p = h.at(partner.x, partner.y);
        float arrowSize = r * 1.3f;
        if (clamp_to_rect(p.x, p.y, a.x, a.y, b.x, b.y, arrowSize + 1)) {
            if (settings.offMap)
                draw_edge_arrow(draw, p, center, r, kPartnerColor);
        } else {
            draw_partner_arrow(draw, p, h.at(partner.aheadX, partner.aheadY), arrowSize, kPartnerColor);
        }
    }
    end_fade(draw, faded, settings.markerOpacity); // the player arrow below stays opaque
    if (s.noise && s.hasPlayer) // the game hides its own arrow during the noise
        draw_player_arrow(draw, s, settings, h);
    if (settings.developer && s.hasPlayer) { // where the mod puts the player, to compare with the game's arrow
        ImVec2 p = h.at(s.playerX, s.playerY);
        draw->AddLine(ImVec2(p.x - 6, p.y), ImVec2(p.x + 6, p.y), 0xffffffff, 2);
        draw->AddLine(ImVec2(p.x, p.y - 6), ImVec2(p.x, p.y + 6), 0xffffffff, 2);
    }
    draw->PopClipRect();
}

// ---- Windows ----
static void shape_icon(Category c) {
    ImVec2 at = ImGui::GetCursorScreenPos();
    float h = ImGui::GetFrameHeight();
    draw_shape(ImGui::GetWindowDrawList(), categoryShapes[c], ImVec2(at.x + h / 2, at.y + h / 2), h * .3f, categoryColors[c]);
    ImGui::Dummy(ImVec2(h, h));
    ImGui::SameLine();
}
// The marker each panel option draws, in front of its row like the category shapes.
enum PanelIcon { IconRandomCrate, IconPinkName, IconExamine, IconInteraction, IconEnemy, IconEliteEnemy,
                 IconEmblem, IconScoreStar, IconTimeBonus, IconComboBonus, IconPartner,
                 IconEdgeArrow, IconPlayerArrow };
static void panel_glyph(ImDrawList *d, ImVec2 p, float r, ImU32 color, const char *glyph) { // ring and letter at panel size
    d->AddCircleFilled(p, r, with_alpha(0xff000000, 0xa0));
    d->AddCircle(p, r, color, 0, 1.5f);
    ImVec2 size = ImGui::CalcTextSize(glyph);
    d->AddText(ImVec2(p.x - size.x / 2, p.y - size.y / 2), color, glyph);
}
static void panel_icon(PanelIcon icon) {
    ImVec2 at = ImGui::GetCursorScreenPos();
    float h = ImGui::GetFrameHeight(), r = h * .3f;
    ImVec2 c(at.x + h / 2, at.y + h / 2);
    ImDrawList *d = ImGui::GetWindowDrawList();
    switch (icon) {
    case IconRandomCrate: draw_crate(d, c, r * .8f, 0xffffffff); break;
    case IconEnemy: draw_enemy_glyph(d, c, r * .65f, false, 0xff); break;
    case IconEliteEnemy: draw_enemy_glyph(d, c, r, true, 0xff); break;
    case IconEmblem: fill_star(d, c, r, kEmblemColor); break;
    case IconScoreStar: fill_star(d, c, r, kScoreStarColor); break;
    case IconTimeBonus: panel_glyph(d, c, r * 1.1f, kTimeBonusColor, "T"); break;
    case IconComboBonus: panel_glyph(d, c, r * 1.1f, kComboBonusColor, "C"); break;
    case IconPartner: draw_partner_arrow(d, c, ImVec2(c.x, c.y - 1), r, kPartnerColor); break;
    case IconPinkName: draw_shape(d, ShapeCircle, c, r, kNewTreasureColor); break;
    case IconExamine: panel_glyph(d, c, r * 1.3f, areaColors[AreaExamine], "?"); break;
    case IconInteraction: panel_glyph(d, c, r * 1.3f, areaColors[AreaDevice], "!"); break;
    case IconEdgeArrow: draw_edge_arrow(d, ImVec2(c.x + r * .5f, c.y), ImVec2(c.x - r, c.y), r, 0xffffffff); break;
    case IconPlayerArrow: draw_edge_arrow(d, ImVec2(c.x, c.y - r * .3f), ImVec2(c.x, c.y + r), r, kPlayerArrowColor); break;
    }
    ImGui::Dummy(ImVec2(h, h));
    ImGui::SameLine();
}
// Settings panel: what the map shows (Map tab) and how the mod runs (Settings tab: language, scale, developer tools).
static const char *const *marker_choices() { // in kMarkerChoices order
    static const char *choices[4];
    choices[0] = T("Off", "끔"), choices[1] = T("Minimap only", "미니맵만");
    choices[2] = T("Game view only", "실제 위치만"), choices[3] = T("Minimap + game view", "미니맵 + 실제 위치");
    return choices;
}
static int choice_index(MarkerDisplay mode) {
    for (int i = 0; i < 4; i++)
        if (kMarkerChoices[i] == mode)
            return i;
    return 0;
}
static void marker_combo(const char *label, MarkerDisplay &mode) {
    int selected = choice_index(mode);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13);
    if (ImGui::Combo(label, &selected, marker_choices(), 4))
        mode = kMarkerChoices[selected];
}
static void all_markers_combo(Settings &s) {
    MarkerDisplay *all[] = {&s.missingTreasure, &s.randomCrates, &s.enemies, &s.eliteEnemies, &s.emblems, &s.scoreStars, &s.timeBonus,
                            &s.comboBonus, &s.partners, &s.examine, &s.devices, &s.coop};
    const char *const *choices = marker_choices();
    bool same = true;
    for (MarkerDisplay *m : all)
        same = same && *m == s.show[0];
    for (MarkerDisplay m : s.show)
        same = same && m == s.show[0];
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13);
    if (!ImGui::BeginCombo(T("All markers at once", "모든 표식 한 번에"), same ? choices[choice_index(s.show[0])] : T("Mixed", "항목마다 다름")))
        return;
    for (int i = 0; i < 4; i++)
        if (ImGui::Selectable(choices[i], same && s.show[0] == kMarkerChoices[i])) {
            for (MarkerDisplay *m : all)
                *m = kMarkerChoices[i];
            for (MarkerDisplay &m : s.show)
                m = kMarkerChoices[i];
        }
    ImGui::EndCombo();
}
static void map_tab(Settings &s) {
    ImGui::Checkbox(T("Show markers", "표식 표시"), &s.enabled);
    all_markers_combo(s);
    ImGui::SeparatorText(T("Categories", "분류"));
    for (int c = 0; c < CategoryCount; c++) {
        shape_icon((Category)c);
        const char *label = c == CatTreasure ? T("Other treasures", "그 외 보물") : koreanText ? koCategoryNames[c] : categoryNames[c];
        marker_combo(label, s.show[c]);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", koreanText ? koCategoryHints[c] : categoryHints[c]);
        if (c == CatTreasure) {
            shape_icon(CatTreasure);
            marker_combo(T("Missing treasures", "없는 보물"), s.missingTreasure);
        }
    }
    panel_icon(IconRandomCrate);
    marker_combo(T("Random-item containers", "내용이 무작위인 상자"), s.randomCrates);
    panel_icon(IconEnemy);
    marker_combo(T("Enemies (red X)", "적 (빨간 X)"), s.enemies);
    panel_icon(IconEliteEnemy);
    marker_combo(T("Elite enemies (red circled X)", "강적 (빨간 원 안의 X)"), s.eliteEnemies);
    panel_icon(IconEmblem);
    marker_combo(T("BSAA emblems", "BSAA 엠블럼"), s.emblems);
    panel_icon(IconScoreStar);
    marker_combo(T("Score stars", "스코어 스타"), s.scoreStars);
    panel_icon(IconTimeBonus);
    marker_combo(T("Time bonuses (green T)", "시간 보너스 (초록 T)"), s.timeBonus);
    panel_icon(IconComboBonus);
    marker_combo(T("Combo bonuses (yellow C)", "콤보 보너스 (노란 C)"), s.comboBonus);
    panel_icon(IconPartner);
    marker_combo(T("Additional AI partners (pink arrows)", "추가 AI 파트너 (분홍 화살표)"), s.partners);
    const char *highlights[] = {T("Off", "끔"), T("Never obtained", "한 번도 얻지 못한 종류"),
                                T("Not held now (achievement)", "지금 갖고 있지 않은 종류 (도전 과제)")};
    int highlight = s.newTreasures;
    panel_icon(IconPinkName);
    if (ImGui::Combo(T("Treasure names in pink", "분홍색 보물 이름"), &highlight, highlights, 3))
        s.newTreasures = (TreasureHighlight)highlight;
    ImGui::SeparatorText(T("Interactions", "상호작용"));
    panel_icon(IconExamine);
    marker_combo(T("Examine spots (white ?)", "조사 지점 (흰 ?)"), s.examine);
    panel_icon(IconInteraction);
    marker_combo(T("Puzzles and devices (orange !)", "퍼즐과 장치 (주황 !)"), s.devices);
    panel_icon(IconInteraction);
    marker_combo(T("Co-op actions (orange !)", "협력 동작 (주황 !)"), s.coop);
    ImGui::SeparatorText(T("Display", "표시"));
    ImGui::Checkbox(T("Item names", "아이템 이름"), &s.names);
    ImGui::Checkbox(T("Names of faded markers on another floor", "다른 층의 흐린 표식 이름"), &s.otherFloorNames);
    panel_icon(IconEdgeArrow);
    ImGui::Checkbox(T("Arrows at the edge for items outside the minimap", "미니맵 밖 아이템은 가장자리 화살표"), &s.offMap);
    ImGui::Checkbox(T("Chapter stats under the minimap (Mercenaries: team kills, score and rank)",
                      "미니맵 아래 챕터 기록 (용병 모드: 팀 처치 수·점수·랭크)"),
                    &s.chapterStats);
    ImGui::SliderFloat(T("Game-view marker range", "실제 위치 표식 거리"), &s.worldRange, kMinWorldRange, kMaxWorldRange, "%.0f m",
                       ImGuiSliderFlags_AlwaysClamp);
    ImGui::TextWrapped("%s", T("Faded markers are on another floor.", "흐린 표식은 다른 층에 있습니다."));
    ImGui::SeparatorText(T("Size and opacity", "크기와 불투명도"));
    ImGui::SliderFloat(T("Marker size", "표식 크기"), &s.markerSize, kMinMarker, kMaxMarker, T("%.0f px at 1080p", "1080p 기준 %.0f px"),
                       ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat(T("Name size", "이름 크기"), &s.nameSize, kMinName, kMaxName, T("%.0f px at 1080p", "1080p 기준 %.0f px"),
                       ImGuiSliderFlags_AlwaysClamp);
    float opacity[2] = {s.markerOpacity * 100, s.nameOpacity * 100};
    if (ImGui::SliderFloat(T("Marker opacity", "표식 불투명도"), &opacity[0], kMinOpacity * 100, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        s.markerOpacity = opacity[0] / 100;
    if (ImGui::SliderFloat(T("Name opacity", "이름 불투명도"), &opacity[1], kMinOpacity * 100, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        s.nameOpacity = opacity[1] / 100;
    ImGui::SeparatorText(T("Chapter-specific", "특정 챕터 전용"));
    panel_icon(IconPlayerArrow);
    ImGui::Checkbox(T("Keep markers while the minimap shows GPS UNAVAILABLE (you: green arrow)",
                      "미니맵이 GPS UNAVAILABLE일 때도 표식 유지 (내 위치와 방향은 초록 화살표)"),
                    &s.gpsNoise);
    if (s.gpsNoise) {
        ImGui::Indent();
        ImGui::Checkbox(T("Turn the minimap with you during the noise (facing up)", "잡음 중 미니맵을 캐릭터 방향으로 회전 (정면이 위)"),
                        &s.noiseRotate);
        ImGui::SliderFloat(T("Minimap zoom during the noise", "잡음 중 미니맵 확대"), &s.noiseZoom, 1, kMaxNoiseZoom, "x%.1f",
                           ImGuiSliderFlags_AlwaysClamp);
        float cover = s.noiseCover * 100;
        if (ImGui::SliderFloat(T("Cover over the GPS UNAVAILABLE noise", "GPS UNAVAILABLE 잡음 가림"), &cover, 0, 100, "%.0f%%",
                               ImGuiSliderFlags_AlwaysClamp))
            s.noiseCover = cover / 100;
        ImGui::Unindent();
    }
    ImGui::Checkbox(T("Markers on the 3-1 full map (smaller there)", "3-1 전체 지도에 표식 표시 (작게 표시)"), &s.fullMapMarkers);
    if (s.fullMapMarkers) {
        ImGui::Indent();
        ImGui::Checkbox(T("Names on the 3-1 full map", "3-1 전체 지도에서 이름 표시"), &s.fullMapNames);
        ImGui::Unindent();
    }
}
static void settings_tab(Settings &s) {
    const char *languages[] = {T("Auto (Windows language)", "자동 (Windows 언어)"), "English", "한국어"};
    int language = s.language;
    if (ImGui::Combo(T("Language", "언어"), &language, languages, 3))
        s.language = (Language)language;
    if (korean_wanted(s) && !korean_font())
        ImGui::TextDisabled("No Korean font in the Windows Fonts folder: texts stay English.");
    ImGui::SliderFloat(T("HUD scale (0 = auto)", "HUD 배율 (0 = 자동)"), &s.guiScale, 0, kMaxGuiScale, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SeparatorText(T("Developer", "개발자"));
    ImGui::Checkbox(T("Developer overlay", "개발자 정보"), &s.developer);
    ImGui::Checkbox(T("Diagnostic log (record changes)", "진단 로그 (기록 변화)"), &s.diagnosticLog);
    ImGui::Checkbox(T("Next checkpoint area (green)", "다음 체크포인트 영역 (초록)"), &s.checkpoints);
    ImGui::Checkbox(T("Door areas to other areas (blue)", "다른 구역으로 가는 문 영역 (파랑)"), &s.doors);
    ImGui::Checkbox(T("Event areas (violet, may spoil scenes)", "이벤트 영역 (보라, 장면을 미리 알려 줄 수 있음)"), &s.events);
}
static void panel_ui() {
    const Settings before = current();
    Settings s = before;
    bool open = true;
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImGui::GetMainViewport()->WorkSize);
    if (ImGui::Begin(T("RE5 Intel Map###map-panel", "RE5 정보 지도###map-panel"), &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::BeginTabBar("##tabs")) {
            if (ImGui::BeginTabItem(T("Map", "지도"))) {
                map_tab(s);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(T("Settings", "설정"))) {
                settings_tab(s);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        // Changes apply at once and are written to the INI when no control is held, so a slider drag saves once.
        // ponytail: memcmp, as Settings is trivially copied from one object (same padding bytes)
        static bool unsaved;
        if (memcmp(&s, &before, sizeof s)) {
            set_settings(s);
            unsaved = true;
        }
        if (unsaved && !ImGui::IsAnyItemActive()) {
            save_settings();
            unsaved = false;
        }
        ImGui::Text(T("%s: open / close panel", "%s: 패널 열기·닫기"), panel_key_name());
    }
    ImGui::End();
    if (!open)
        close_panel();
}
static void debug_ui(const Snapshot &s, bool fresh, const FontTexture &font, const Settings &settings) {
    // Beside the minimap (to its left, top-aligned); the last place is kept while the minimap is hidden.
    ImGuiIO &io = ImGui::GetIO();
    static ImVec2 anchor(-1, -1);
    if (fresh) {
        ImVec2 topLeft = hud_transform(settings).at(s.left, s.top);
        anchor = ImVec2(topLeft.x - 8, topLeft.y);
    }
    if (anchor.x < 0)
        ImGui::SetNextWindowPos(ImVec2(16, io.DisplaySize.y * .3f), ImGuiCond_Always);
    else
        ImGui::SetNextWindowPos(anchor, ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowBgAlpha(.6f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (!ImGui::Begin("##map-debug", nullptr, flags))
        return ImGui::End();
    ImGui::TextUnformatted(kVersion);
    ImGui::Text("font texture %s %.0fx%.0f", font.texture ? "found" : "missing", font.width, font.height);
    if (!fresh) {
        static const char *const problems[] = {"minimap draw not seen", "ok", "minimap rectangle not readable", "unit list not readable",
                                               "local player not found"};
        int problem = capture_problem();
        ImGui::Text("Minimap not drawn (%s)", problem >= 0 && problem < 5 ? problems[problem] : "?");
        return ImGui::End();
    }
    ImGui::Text("map %08lx (%d drawing)  floor %d  zoom %.3f  rot %.2f", (unsigned long)(uintptr_t)s.map, s.mapObjects, s.floor, s.zoom,
                s.rotation);
    ImGui::Text("rect %.0f,%.0f - %.0f,%.0f  layout scale %.3f", s.left, s.top, s.right, s.bottom, s.layoutScale);
    int backWidth, backHeight;
    back_buffer_size(backWidth, backHeight);
    Hud h = hud_transform(settings);
    ImVec2 topLeft = h.at(s.left, s.top), bottomRight = h.at(s.right, s.bottom);
    ImGui::Text("display %.0fx%.0f  back buffer %dx%d  hud x%.3f,%.3f +%.1f,%.1f  rect px %.0f,%.0f - %.0f,%.0f",
                ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y, backWidth, backHeight, h.scaleX, h.scaleY, h.x, h.y,
                topLeft.x, topLeft.y, bottomRight.x, bottomRight.y);
    ImGui::Text("units %d  markers %d  players %d  set items %d  hidden items %d  holders %d  boxes %d (%d read)", s.units,
                s.markerCount, s.playerCount, s.setItemCount, s.hiddenCount, s.holderCount, s.boxCount, s.boxesWithContent);
    ImGui::Text("stage %d  score stars %d (hidden %d, attached %d)", s.stage, s.scoreStars, s.scoreStarsHidden, s.scoreStarsParented);
    for (int i = 0; i < 2; i++) {
        const Snapshot::ChapterStats &c = s.stats[i];
        if (i == 0 && s.rankValid)
            ImGui::Text("rank %d  grades accuracy %d kills %d deaths %d time %d (0 best)", s.rank, s.rankGrades[0], s.rankGrades[1],
                        s.rankGrades[2], s.rankGrades[3]);
        ImGui::Text("character %d%s: deaths %d kills %d shots %d hits %d time %.1f%s", i, i == s.ownStats ? " (you)" : "", c.deaths,
                    c.kills, c.shots, c.hits, c.time, c.timing ? "" : " (stopped)");
    }
    ImGui::Text("scenario %d  areas %d  map flag 0x19b8 = %d%s", s.scenario, s.areaCount, s.unavailable, s.noise ? "  GPS noise" : "");
    ImGui::Text("cost: game thread %.3f ms, render thread %.3f ms", s.captureMs, overlay_frame_ms());
    for (int i = 0; i < s.idCount; i++) {
        ImGui::Text("%03x x%d", s.ids[i], s.idCounts[i]);
        if (i % 6 != 5)
            ImGui::SameLine();
    }
    ImGui::NewLine();
    ImGui::SeparatorText("Nearest objects");
    for (int i = 0; i < s.objectCount; i++)
        ImGui::Text("%5.1f m  %s", s.objects[i].distance / 100, s.objects[i].name);
    ImGui::End();
}

// The minimap is drawn by the game every frame while it is shown.
unsigned photo_hud_state() {
    using PhotoHudState = unsigned (*)();
    static const auto photoHud = []() -> PhotoHudState {
        HMODULE module = GetModuleHandleW(L"RE5.PhotoMode.asi");
        const FARPROC proc = module ? GetProcAddress(module, "RE5PhotoModeHudState") : nullptr;
        PhotoHudState query;
        static_assert(sizeof query == sizeof proc);
        memcpy(&query, &proc, sizeof query);
        return query;
    }();
    return photoHud ? photoHud() : 0;
}

static Snapshot frameSnapshot;
static Settings frameSettings;
static bool mapFresh;
static int mapOpacity;

bool overlay_wanted(bool panelOpen) {
    read_snapshot(frameSnapshot);
    frameSettings = current();
    const DWORD now = GetTickCount();
    const unsigned state = photo_hud_state();
    static uint32_t lastCapture;
    // A Present without a new map draw (or GPS noise update) has no minimap to annotate.
    const bool captured = frameSnapshot.captureSequence != lastCapture;
    lastCapture = frameSnapshot.captureSequence;
    // The game can skip minimap draws while frozen or while a photo is rendering.
    static bool visible;
    visible = frameSettings.enabled && (captured || ((state & 1u) && visible));
    const bool photoHudHidden = (state & 2u) != 0;
    mapFresh = visible && !photoHudHidden;

    static MapFade fade;
    static bool wasPhotoHudHidden;
    mapOpacity = fade.update(now, mapFresh, photoHudHidden || wasPhotoHudHidden);
    wasPhotoHudHidden = photoHudHidden;
    return panelOpen || (frameSettings.enabled && frameSettings.developer) || mapOpacity > 0;
}
void draw_overlay(IDirect3DDevice9 *device, bool panelOpen) {
    const Snapshot &s = frameSnapshot;
    const Settings &settings = frameSettings;
    koreanWanted = korean_wanted(settings);
    koreanText = koreanWanted && korean_font();
    if (koreanText)
        ImGui::PushFont(korean_font());
    FontTexture font = font_texture(device);
    if (mapOpacity > 0) {
        ImDrawList *draw = ImGui::GetBackgroundDrawList();
        const int first = draw->VtxBuffer.Size;
        draw_map(s, settings, font);
        if (mapOpacity < MapFade::durationMs)
            for (int i = first; i < draw->VtxBuffer.Size; i++) {
                ImU32 &color = draw->VtxBuffer[i].col;
                const ImU32 alpha = (color >> IM_COL32_A_SHIFT) * mapOpacity / MapFade::durationMs;
                color = (color & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
            }
    }
    if (settings.enabled && settings.developer)
        debug_ui(s, mapFresh, font, settings);
    if (panelOpen)
        panel_ui();
    if (koreanText)
        ImGui::PopFont();
}
