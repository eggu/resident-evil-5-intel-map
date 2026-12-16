// RE5 Intel Map: item markers and names on the in-game minimap of Resident Evil 5 Steam (2023 build).
// This file owns settings, the settings panel input and the D3D9 overlay; game.cpp reads the game and
// overlay.cpp draws.
#include <windows.h>
#include <d3d9.h>
#include <dinput.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include "MinHook.h"
#include "imgui.h"
#include "imgui_impl_dx9.h"
#include "imgui_impl_win32.h"
#include "map.h"
#include "hook_chain.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

const char *const kVersion = "RE5 Intel Map 1.2.0";
static const uintptr_t kRenderer = 0x12345d4;
static const unsigned kRendererDevice = 0x34;

static Settings settings;
static char iniPath[MAX_PATH], logPath[MAX_PATH], panelKeyName[32] = "F7";
static unsigned panelKey = VK_F7;
static CRITICAL_SECTION guiLock, settingsLock;
static LONG panel = 0;
static HWND gameWindow;
static WNDPROC oldWndProc;
static bool guiReady = false, guiAttempted = false, inputReady = false;
static float frameMs; // render thread only
float overlay_frame_ms() { return frameMs; }

void log_line(const char *line) {
    FILE *f = fopen(logPath, "ab");
    if (f) {
        fprintf(f, "[%lu] %s\n", GetTickCount(), line);
        fclose(f);
    }
}
// Hot path: the game walks hundreds of objects per frame. VirtualQuery costs ~40 us per call on Windows 10 (frame
// drops reported on Nexus), so ordinary memory gets a guarded read instead (nanoseconds when it does not fault).
// The game's own image is never touched here, only asked about: its Enigma protector rewrites the PE header and
// trips its integrity check if pages are read while it unpacks. Fixed bounds, re5dx9.exe 1.2.0 SizeOfImage 0x1929000.
// Once the game runs (install()), the whole image counts as readable without asking.
static const uintptr_t kExeBegin = 0x400000, kExeEnd = 0x400000 + 0x1929000;
static uintptr_t imageReadyEnd; // kExeEnd after the game has started, 0 before
bool readable(const void *p, size_t n) {
    const uintptr_t at = (uintptr_t)p;
    if (at < 0x10000 || at + n < at) // null page and below, or wrapping round
        return false;
    if (at >= kExeBegin && at + n <= imageReadyEnd)
        return true;
    if (at < kExeEnd && at + n > kExeBegin) {
        MEMORY_BASIC_INFORMATION m;
        return VirtualQuery(p, &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
               at + n <= (uintptr_t)m.BaseAddress + m.RegionSize;
    }
    return !IsBadReadPtr(p, n);
}

// ---- Settings ----
Settings current() {
    EnterCriticalSection(&settingsLock);
    Settings s = settings;
    LeaveCriticalSection(&settingsLock);
    return s;
}
void set_settings(const Settings &s) {
    EnterCriticalSection(&settingsLock);
    settings = s;
    LeaveCriticalSection(&settingsLock);
}
void close_panel() { InterlockedExchange(&panel, 0); }
const char *panel_key_name() { return panelKeyName; }

static float ini_float(const char *section, const char *key, float fallback, float low, float high) {
    char value[32];
    GetPrivateProfileStringA(section, key, "", value, sizeof value, iniPath);
    char *end;
    float v = strtof(value, &end);
    return *value && end != value && !*end && v >= low && v <= high ? v : fallback;
}
static bool ini_bool(const char *section, const char *key, bool fallback) {
    return GetPrivateProfileIntA(section, key, fallback, iniPath) != 0;
}
static unsigned parse_key(const char *name) {
    if ((name[0] == 'F' || name[0] == 'f') && name[1]) {
        int n = atoi(name + 1);
        if (n >= 1 && n <= 24)
            return VK_F1 + n - 1;
    }
    if (name[0] && !name[1] && isalnum((unsigned char)name[0]))
        return (unsigned)toupper((unsigned char)name[0]);
    if (name[0] == '0' && (name[1] == 'x' || name[1] == 'X')) {
        char *end;
        unsigned long v = strtoul(name, &end, 16);
        if (!*end && v > 0 && v < 0xff)
            return (unsigned)v;
    }
    return 0;
}
static MarkerDisplay ini_marker(const char *section, const char *key, MarkerDisplay fallback) {
    unsigned mode = GetPrivateProfileIntA(section, key, fallback, iniPath);
    if (mode == 2) // before 3 and 5 existed, 2 was minimap and game view
        return MarkerBoth;
    for (MarkerDisplay choice : kMarkerChoices)
        if (mode == choice)
            return choice;
    return fallback;
}
static FloorMode ini_floor(const char *section, const char *key, FloorMode fallback) {
    unsigned mode = GetPrivateProfileIntA(section, key, fallback, iniPath);
    return mode <= FloorShown ? (FloorMode)mode : fallback;
}
static void load_settings() {
    Settings s, d;
    s.enabled = ini_bool("Map", "Enabled", d.enabled);
    s.names = ini_bool("Map", "ItemNames", d.names);
    s.offMap = ini_bool("Map", "EdgeArrows", d.offMap);
    s.gpsNoise = ini_bool("Map", "DuringGpsNoise", d.gpsNoise);
    s.otherFloorNames = ini_bool("Map", "OtherFloorNames", d.otherFloorNames);
    s.noiseCover = ini_float("Map", "NoiseCover", d.noiseCover * 100, 0, 100) / 100;
    s.noiseZoom = ini_float("Map", "NoiseZoom", d.noiseZoom, 1, kMaxNoiseZoom);
    s.noiseRotate = ini_bool("Map", "NoiseRotate", d.noiseRotate);
    s.worldRange = ini_float("Map", "WorldRange", d.worldRange, kMinWorldRange, kMaxWorldRange);
    s.markerSize = ini_float("Map", "MarkerSize", d.markerSize, kMinMarker, kMaxMarker);
    s.nameSize = ini_float("Map", "NameSize", d.nameSize, kMinName, kMaxName);
    s.markerOpacity = ini_float("Map", "MarkerOpacity", d.markerOpacity * 100, kMinOpacity * 100, 100) / 100;
    s.nameOpacity = ini_float("Map", "NameOpacity", d.nameOpacity * 100, kMinOpacity * 100, 100) / 100;
    s.guiScale = ini_float("Map", "GuiScale", d.guiScale, 0, kMaxGuiScale);
    char language[8];
    GetPrivateProfileStringA("Map", "Language", "en", language, sizeof language, iniPath);
    s.language = !_stricmp(language, "en") ? LanguageEnglish : !_stricmp(language, "ko") ? LanguageKorean : LanguageAuto;
    for (int c = 0; c < CategoryCount; c++)
        s.show[c] = ini_marker("Categories", categoryNames[c], d.show[c]);
    s.randomCrates = ini_marker("Categories", "RandomContainer", d.randomCrates);
    s.emblems = ini_marker("Categories", "Emblem", d.emblems);
    s.enemies = ini_marker("Categories", "Enemy", d.enemies);
    unsigned highlight = GetPrivateProfileIntA("Categories", "NewTreasures", d.newTreasures, iniPath);
    s.newTreasures = highlight <= TreasuresNotHeld ? (TreasureHighlight)highlight : d.newTreasures;
    // Older INIs had a shared on/off switch for both collectible stars.
    if (s.emblems == MarkerMap && GetPrivateProfileIntA("Categories", "ScoreStar", -1, iniPath) == (unsigned)-1)
        s.emblems = d.emblems;
    s.scoreStars = ini_marker("Categories", "ScoreStar", s.emblems == MarkerOff ? MarkerOff : d.scoreStars);
    s.missingTreasure = ini_marker("Categories", "MissingTreasure", s.show[CatTreasure] == MarkerOff ? MarkerOff : d.missingTreasure);
    s.eliteEnemies = ini_marker("Categories", "EliteEnemy", s.enemies);
    MarkerDisplay legacyBonus = ini_marker("Categories", "MercenariesBonus", MarkerMap);
    s.timeBonus = ini_marker("Categories", "TimeBonus", legacyBonus);
    s.comboBonus = ini_marker("Categories", "ComboBonus", legacyBonus);
    s.partners = ini_marker("Categories", "ExtraPartner", d.partners);
    s.chapterStats = ini_bool("Map", "ChapterStats", d.chapterStats);
    s.fullMapMarkers = ini_bool("Map", "FullMapMarkers", d.fullMapMarkers);
    s.fullMapNames = ini_bool("Map", "FullMapNames", d.fullMapNames);
    s.checkpoints = ini_bool("Areas", "Checkpoint", d.checkpoints);
    s.doors = ini_bool("Areas", "Door", d.doors);
    s.events = ini_bool("Areas", "Event", d.events);
    s.examine = ini_marker("Areas", "Examine", d.examine);
    s.devices = ini_marker("Areas", "Device", d.devices);
    s.coop = ini_marker("Areas", "Coop", s.devices);
    // Game-view size and opacity: an INI from before these keys keeps the shared minimap values.
    s.worldMarkerSize = ini_float("Map", "WorldMarkerSize", s.markerSize, kMinMarker, kMaxMarker);
    s.worldNameSize = ini_float("Map", "WorldNameSize", s.nameSize, kMinName, kMaxName);
    s.worldMarkerOpacity = ini_float("Map", "WorldMarkerOpacity", s.markerOpacity * 100, kMinOpacity * 100, 100) / 100;
    s.worldNameOpacity = ini_float("Map", "WorldNameOpacity", s.nameOpacity * 100, kMinOpacity * 100, 100) / 100;
    s.worldWithoutMap = ini_bool("Map", "WorldWithoutMinimap", d.worldWithoutMap);
    s.worldNames = ini_bool("Map", "WorldNames", s.names); // an older INI keeps ItemNames for both
    s.partnerHealthMap = ini_bool("Map", "PartnerHealthMap", d.partnerHealthMap);
    s.partnerHealthWorld = ini_bool("Map", "PartnerHealthWorld", d.partnerHealthWorld);
    s.partnerScaleMap = ini_float("Map", "PartnerSizeMap", d.partnerScaleMap, kMinPartnerScale, kMaxPartnerScale);
    s.partnerScaleWorld = ini_float("Map", "PartnerSizeWorld", d.partnerScaleWorld, kMinPartnerScale, kMaxPartnerScale);
    s.zoomDistance = ini_float("Map", "ZoomDistance", d.zoomDistance, kMinZoomDistance, kMaxZoomDistance);
    s.zoomMax = ini_float("Map", "ZoomMax", d.zoomMax, kMinZoomMax, kMaxZoomMax);
    for (int g = 0; g < GroupCount; g++) {
        s.floorMap[g] = ini_floor("OtherFloorMap", groupKeys[g], d.floorMap[g]);
        s.floorWorld[g] = ini_floor("OtherFloorWorld", groupKeys[g], d.floorWorld[g]);
        s.zoom[g] = ini_bool("Zoom", groupKeys[g], d.zoom[g]);
    }
    for (int i = 0; i < StatCount; i++)
        s.stat[i] = ini_bool("ChapterStats", statKeys[i], d.stat[i]);
    s.developer = ini_bool("Debug", "DeveloperMode", d.developer);
    s.diagnosticLog = ini_bool("Debug", "DiagnosticLog", d.diagnosticLog);
    set_settings(s);
    char key[32];
    GetPrivateProfileStringA("Keys", "PanelKey", "F7", key, sizeof key, iniPath);
    if (unsigned vk = parse_key(key)) {
        panelKey = vk;
        snprintf(panelKeyName, sizeof panelKeyName, "%s", key);
    } else
        log_line("Invalid PanelKey; F7 used");
}
void save_settings() {
    Settings s = current();
    char temporary[MAX_PATH];
    snprintf(temporary, sizeof temporary, "%s.tmp", iniPath);
    FILE *f = fopen(temporary, "wb");
    if (!f)
        return log_line("Could not save settings");
    fprintf(f, "[Map]\nEnabled=%d\nItemNames=%d\nOtherFloorNames=%d\nEdgeArrows=%d\nDuringGpsNoise=%d\nChapterStats=%d\nFullMapMarkers=%d\nFullMapNames=%d\n", s.enabled,
            s.names, s.otherFloorNames, s.offMap, s.gpsNoise, s.chapterStats, s.fullMapMarkers, s.fullMapNames);
    fprintf(f, "; During the GPS UNAVAILABLE noise: cover in percent (0 none, 100 hides it), minimap zoom 1-%g, turn with you\n"
               "NoiseCover=%g\nNoiseZoom=%g\nNoiseRotate=%d\n",
            kMaxNoiseZoom, s.noiseCover * 100, s.noiseZoom, s.noiseRotate);
    fprintf(f, "; meters, %g-%g\nWorldRange=%g\n", kMinWorldRange, kMaxWorldRange, s.worldRange);
    fprintf(f, "; Marker size %g-%g, name size %g-%g (pixels at 1080p; larger screens scale them like the HUD)\nMarkerSize=%g\nNameSize=%g\n",
            kMinMarker, kMaxMarker, kMinName, kMaxName,
            s.markerSize, s.nameSize);
    fprintf(f, "; Marker and name opacity in percent, %g-100\nMarkerOpacity=%g\nNameOpacity=%g\n", kMinOpacity * 100, s.markerOpacity * 100,
            s.nameOpacity * 100);
    fprintf(f, "; Game view: marker size %g-%g, name size %g-%g, opacity in percent %g-100\nWorldMarkerSize=%g\nWorldNameSize=%g\n"
               "WorldMarkerOpacity=%g\nWorldNameOpacity=%g\n",
            kMinMarker, kMaxMarker, kMinName, kMaxName, kMinOpacity * 100, s.worldMarkerSize, s.worldNameSize, s.worldMarkerOpacity * 100,
            s.worldNameOpacity * 100);
    fprintf(f, "; Names next to the game-view markers (ItemNames: the minimap's)\nWorldNames=%d\n", s.worldNames);
    fprintf(f, "; AI partner HP bars: minimap (only once hurt) and game view\nPartnerHealthMap=%d\nPartnerHealthWorld=%d\n",
            s.partnerHealthMap, s.partnerHealthWorld);
    fprintf(f, "; AI partner arrow and HP bar size multiplier (%g-%g): minimap, game view\nPartnerSizeMap=%g\nPartnerSizeWorld=%g\n",
            kMinPartnerScale, kMaxPartnerScale, s.partnerScaleMap, s.partnerScaleWorld);
    fprintf(f, "; 1: game-view markers also while the minimap is hidden (only while the chapter clock runs)\nWorldWithoutMinimap=%d\n",
            s.worldWithoutMap);
    fprintf(f, "; Close-up zoom ([Zoom]): game-view markers grow from ZoomDistance meters (%g-%g) to ZoomMax times (%g-%g) at 0 m\n"
               "ZoomDistance=%g\nZoomMax=%g\n",
            kMinZoomDistance, kMaxZoomDistance, kMinZoomMax, kMaxZoomMax, s.zoomDistance, s.zoomMax);
    fprintf(f, "; 0 = fit the 1280x720 HUD layout to the screen; otherwise a fixed multiplier\nGuiScale=%g\n", s.guiScale);
    static const char *const languages[] = {"auto", "en", "ko"};
    fprintf(f, "; en (default), ko, or auto (Korean when Windows is Korean)\nLanguage=%s\n", languages[s.language]);
    fprintf(f, "[Categories]\n; 0 off, 1 minimap only, 3 in-world only, 5 minimap and in-world\n");
    for (int c = 0; c < CategoryCount; c++)
        fprintf(f, "%s=%d\n", categoryNames[c], s.show[c]);
    fprintf(f, "RandomContainer=%d\nEmblem=%d\nScoreStar=%d\nMissingTreasure=%d\nEnemy=%d\nEliteEnemy=%d\nTimeBonus=%d\nComboBonus=%d\nExtraPartner=%d\n",
            s.randomCrates, s.emblems, s.scoreStars, s.missingTreasure, s.enemies, s.eliteEnemies, s.timeBonus, s.comboBonus, s.partners);
    fprintf(f, "; 0 off, 1 never obtained, 2 not held now\nNewTreasures=%d\n[Areas]\nCheckpoint=%d\nDoor=%d\nEvent=%d\nExamine=%d\nDevice=%d\nCoop=%d\n",
            s.newTreasures, s.checkpoints, s.doors, s.events, s.examine, s.devices, s.coop);
    fprintf(f, "[ChapterStats]\n; parts of the line under the minimap (Map ChapterStats=1): 1 shown, 0 hidden\n");
    for (int i = 0; i < StatCount; i++)
        fprintf(f, "%s=%d\n", statKeys[i], s.stat[i]);
    fprintf(f, "[Zoom]\n; 1: the game-view marker grows when close (ZoomDistance, ZoomMax)\n");
    for (int g = 0; g < GroupCount; g++)
        fprintf(f, "%s=%d\n", groupKeys[g], s.zoom[g]);
    const char *floorSections[] = {"OtherFloorMap", "OtherFloorWorld"};
    for (int k = 0; k < 2; k++) {
        fprintf(f, "[%s]\n; markers on another floor, %s: 0 hidden, 1 faded, 2 shown\n", floorSections[k], k ? "game view" : "minimap");
        for (int g = 0; g < GroupCount; g++)
            if (g != GroupPartner) // partners carry no floor
                fprintf(f, "%s=%d\n", groupKeys[g], k ? s.floorWorld[g] : s.floorMap[g]);
    }
    fprintf(f, "[Keys]\nPanelKey=%s\n[Debug]\nDeveloperMode=%d\nDiagnosticLog=%d\n", panelKeyName, s.developer, s.diagnosticLog);
    bool okay = !ferror(f);
    if (fclose(f))
        okay = false;
    if (!okay || !MoveFileExA(temporary, iniPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        log_line("Settings save failed; previous INI retained");
}

// ---- Input capture while the panel is open ----
static bool capturing() { return panel && gameWindow && GetForegroundWindow() == gameWindow; }
typedef HRESULT(WINAPI *StateFn)(IDirectInputDevice8A *, DWORD, LPVOID);
typedef HRESULT(WINAPI *DataFn)(IDirectInputDevice8A *, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
static StateFn originalState[2];
static DataFn originalData[2];
// The mouse goes on to the game while it is off the panel, and so does the keyboard unless a text field of the panel is
// being typed in (copy, paste, a colour code). Set after each panel frame.
static volatile LONG mouseOnPanel = 1, typing = 0;
static bool mouse_device(IDirectInputDevice8A *d) { // keyboard and mouse may share these hooks: asked once per device
    static IDirectInputDevice8A *known[8];
    static bool mouse[8];
    for (int i = 0; i < 8; i++)
        if (known[i] == d)
            return mouse[i];
    DIDEVCAPS caps = {};
    caps.dwSize = sizeof caps;
    bool is = SUCCEEDED(d->GetCapabilities(&caps)) && GET_DIDEVICE_TYPE(caps.dwDevType) == DI8DEVTYPE_MOUSE;
    for (int i = 0; i < 8; i++)
        if (!known[i]) {
            known[i] = d, mouse[i] = is;
            break;
        }
    return is;
}
static bool held_back(IDirectInputDevice8A *d) { return capturing() && (mouseOnPanel || (typing && !mouse_device(d))); }
template <int I> static HRESULT WINAPI input_state(IDirectInputDevice8A *d, DWORD size, LPVOID data) {
    HRESULT hr = originalState[I](d, size, data);
    if (SUCCEEDED(hr) && held_back(d) && data)
        memset(data, 0, size);
    return hr;
}
template <int I>
static HRESULT WINAPI input_data(IDirectInputDevice8A *d, DWORD size, LPDIDEVICEOBJECTDATA data, LPDWORD count, DWORD flags) {
    HRESULT hr = originalData[I](d, size, data, count, flags);
    if (SUCCEEDED(hr) && held_back(d) && count)
        *count = 0;
    return hr;
}
static bool install_input() {
    IDirectInput8A *di = nullptr;
    if (FAILED(DirectInput8Create(GetModuleHandle(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, (void **)&di, nullptr)))
        return false;
    void *seenState = nullptr, *seenData = nullptr;
    bool okay = true;
    for (int i = 0; i < 2 && okay; i++) {
        IDirectInputDevice8A *device = nullptr;
        if (FAILED(di->CreateDevice(i ? GUID_SysMouse : GUID_SysKeyboard, &device, nullptr))) {
            okay = false;
            break;
        }
        void **v = *(void ***)device;
        if (v[9] != seenState) {
            okay = MH_CreateHook(v[9], i ? (void *)input_state<1> : (void *)input_state<0>, (void **)&originalState[i]) == MH_OK;
            if (okay)
                MH_QueueEnableHook(seenState = v[9]);
        }
        if (okay && v[10] != seenData) {
            okay = MH_CreateHook(v[10], i ? (void *)input_data<1> : (void *)input_data<0>, (void **)&originalData[i]) == MH_OK;
            if (okay)
                MH_QueueEnableHook(seenData = v[10]);
        }
        device->Release();
    }
    di->Release();
    if (okay)
        okay = MH_ApplyQueued() == MH_OK;
    log_line(okay ? "DirectInput keyboard and mouse capture ready" : "DirectInput capture unavailable; settings panel unavailable");
    return okay;
}
static LRESULT CALLBACK window_proc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    if (inputReady && guiReady && (msg == WM_KEYUP || msg == WM_KEYDOWN) && wp == panelKey)
        return 0;
    if (capturing()) {
        EnterCriticalSection(&guiLock);
        ImGui_ImplWin32_WndProcHandler(window, msg, wp, lp);
        LeaveCriticalSection(&guiLock);
        bool mouse = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST, keys = msg >= WM_KEYFIRST && msg <= WM_KEYLAST;
        if (((keys || msg == WM_INPUT) && (mouseOnPanel || typing)) || (mouse && mouseOnPanel))
            return 0;
    }
    return CallWindowProc(oldWndProc, window, msg, wp, lp);
}
static void poll_keys() {
    static bool down = false;
    bool now = !!(GetAsyncKeyState(panelKey) & 0x8000);
    if (now && !down && GetForegroundWindow() == gameWindow)
        InterlockedExchange(&panel, !panel);
    down = now;
}

// ---- D3D9 overlay ----
static int backWidth, backHeight; // render thread
void back_buffer_size(int &width, int &height) {
    width = backWidth, height = backHeight;
}
// ImGui works in window-client pixels; under Wine the window can be larger than the back buffer (3446x1472 window,
// 3440x1440 buffer), which is then stretched to the window. Draw in back-buffer pixels so the overlay is stretched
// the same way (the DX9 backend sets its viewport to DisplaySize, which a smaller render target rejects).
static void to_back_buffer(ImDrawData *data) {
    if (backWidth <= 0 || backHeight <= 0 || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0 ||
        (data->DisplaySize.x == backWidth && data->DisplaySize.y == backHeight))
        return;
    ImVec2 scale(backWidth / data->DisplaySize.x, backHeight / data->DisplaySize.y);
    for (ImDrawList *list : data->CmdLists)
        for (ImDrawVert &v : list->VtxBuffer)
            v.pos.x *= scale.x, v.pos.y *= scale.y;
    data->ScaleClipRects(scale);
    data->DisplaySize = ImVec2((float)backWidth, (float)backHeight);
}
static void draw_frame(IDirect3DDevice9 *device) {
    bool panelOpen = panel != 0;
    if (!overlay_wanted(panelOpen))
        return void(frameMs = 0);
    LARGE_INTEGER start, end, frequency;
    QueryPerformanceCounter(&start);
    // ImGui runs on a clean FPU; the game's x87/SSE state is restored before returning.
    alignas(16) static unsigned char fpu[512];
    __asm__ volatile("fxsave %0\n\tfninit" : "=m"(fpu));
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    draw_overlay(device, panelOpen);
    ImGui::Render();
    // ImGui_ImplDX9_RenderDrawData saves and restores the device state itself; only the targets are swapped here.
    IDirect3DSurface9 *back = nullptr, *target = nullptr, *depth = nullptr;
    if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) {
        D3DSURFACE_DESC desc;
        if (SUCCEEDED(back->GetDesc(&desc)))
            backWidth = (int)desc.Width, backHeight = (int)desc.Height; // the overlay's HUD transform uses it next frame
        to_back_buffer(ImGui::GetDrawData());
        device->GetRenderTarget(0, &target);
        device->GetDepthStencilSurface(&depth);
        device->SetRenderTarget(0, back);
        device->SetDepthStencilSurface(nullptr);
        if (SUCCEEDED(device->BeginScene())) {
            ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
            device->EndScene();
        }
        if (target) {
            device->SetRenderTarget(0, target);
            target->Release();
        }
        device->SetDepthStencilSurface(depth);
        if (depth)
            depth->Release();
    }
    if (back)
        back->Release();
    __asm__ volatile("fxrstor %0" ::"m"(fpu));
    QueryPerformanceCounter(&end);
    QueryPerformanceFrequency(&frequency);
    frameMs = (float)(end.QuadPart - start.QuadPart) * 1000 / frequency.QuadPart;
}

typedef HRESULT(WINAPI *PresentFn)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
typedef HRESULT(WINAPI *ResetFn)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
static PresentFn originalPresent;
static ResetFn originalReset;
// Korean font: the default (Latin) font first, then the first Hangul font found, baked with only the glyphs the
// source uses (build/ko_glyphs.h from build.py).
#include "ko_glyphs.h"
static ImFont *koFont;
ImFont *korean_font() { return koFont; }
static const char *const kKoFonts[] = {"malgun.ttf", "malgunsl.ttf", "NanumGothic.ttf", "gulim.ttc", "batang.ttc", "unifont.ttf"};
static void load_korean_font() {
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->AddFontDefault();
    char folder[MAX_PATH], path[MAX_PATH + 32];
    if (!GetWindowsDirectoryA(folder, sizeof folder))
        return;
    for (const char *name : kKoFonts) {
        snprintf(path, sizeof path, "%s\\Fonts\\%s", folder, name);
        if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
            continue;
        ImFontConfig config;
        config.OversampleH = 1;
        config.PixelSnapH = true;
        koFont = io.Fonts->AddFontFromFileTTF(path, 16, &config, kKoGlyphs);
        char line[MAX_PATH + 64];
        snprintf(line, sizeof line, koFont ? "Korean font: %s" : "Korean font failed to load: %s", path);
        log_line(line);
        if (koFont)
            return;
    }
    log_line("No Korean font in the Windows Fonts folder: texts stay English");
}
static void init_gui(IDirect3DDevice9 *device) {
    guiAttempted = true;
    D3DDEVICE_CREATION_PARAMETERS p{};
    if (FAILED(device->GetCreationParameters(&p)))
        return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    load_korean_font();
    gameWindow = p.hFocusWindow;
    if (!ImGui_ImplWin32_Init(gameWindow) || !ImGui_ImplDX9_Init(device))
        return log_line("ImGui initialization failed");
    SetLastError(0);
    oldWndProc = (WNDPROC)SetWindowLongPtr(gameWindow, GWLP_WNDPROC, (LONG_PTR)window_proc);
    guiReady = oldWndProc != nullptr;
    log_line(guiReady ? "ImGui D3D9 overlay ready" : "Window procedure hook failed");
}
static HRESULT WINAPI present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst, HWND window, const RGNDATA *dirty) {
    EnterCriticalSection(&guiLock);
    if (!guiAttempted)
        init_gui(device);
    if (guiReady) {
        if (inputReady)
            poll_keys();
        ImGui::GetIO().MouseDrawCursor = capturing();
        if (!(photo_hud_state() & 8u)) draw_frame(device);
        InterlockedExchange(&mouseOnPanel, !capturing() || ImGui::GetIO().WantCaptureMouse); // closed: held back from the first frame it opens
        InterlockedExchange(&typing, capturing() && ImGui::GetIO().WantTextInput);
    }
    LeaveCriticalSection(&guiLock);
    return originalPresent(device, src, dst, window, dirty);
}
static HRESULT WINAPI reset(IDirect3DDevice9 *device, D3DPRESENT_PARAMETERS *p) {
    EnterCriticalSection(&guiLock);
    if (guiReady)
        ImGui_ImplDX9_InvalidateDeviceObjects();
    HRESULT hr = originalReset(device, p);
    if (guiReady && SUCCEEDED(hr))
        ImGui_ImplDX9_CreateDeviceObjects();
    LeaveCriticalSection(&guiLock);
    return hr;
}
static bool replace_slot(void **slot, void *expected, void *next) {
    DWORD old, tmp;
    if (!VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old))
        return false;
    bool okay = InterlockedCompareExchangePointer(slot, next, expected) == expected;
    VirtualProtect(slot, sizeof(void *), old, &tmp);
    return okay;
}
static IDirect3DDevice9 *game_device() {
    if (!readable((void *)kRenderer, 4))
        return nullptr;
    BYTE *renderer = *(BYTE **)kRenderer;
    if (!readable(renderer + kRendererDevice, 4))
        return nullptr;
    IDirect3DDevice9 *device = *(IDirect3DDevice9 **)(renderer + kRendererDevice);
    return device && readable(device, 4) && readable(*(void **)device, 119 * 4) ? device : nullptr;
}
static void install_gui() {
    bool resetChained = false, presentChained = false;
    void **target = nullptr;
    void *seenReset = nullptr, *seenPresent = nullptr;
    unsigned conflicts = 0;
    for (unsigned i = 0; i < 2400; i++, Sleep(50)) {
        IDirect3DDevice9 *device = game_device();
        if (!device)
            continue;
        void **v = *(void ***)device;
        if (resetChained && v != target) {
            log_line("D3D9 device table changed while chaining; overlay unavailable");
            return; // the old Reset chain may still call us: its predecessor must stay valid
        }
        target = v;
        // Let the other overlays finish their startup writes before joining their chain.
        if (!resetChained && (seenReset != v[16] || seenPresent != v[17])) {
            seenReset = v[16], seenPresent = v[17];
            continue;
        }
        bool resetOkay = chain_once((ResetFn)v[16], reset, originalReset, resetChained,
            [&](ResetFn expected, ResetFn hook) { return replace_slot(&v[16], (void *)expected, (void *)hook); });
        bool presentOkay = resetOkay && chain_once((PresentFn)v[17], present, originalPresent, presentChained,
            [&](PresentFn expected, PresentFn hook) { return replace_slot(&v[17], (void *)expected, (void *)hook); });
        if (presentOkay)
            return log_line("D3D9 Present/Reset chained");
        if (++conflicts == 1 || conflicts % 100 == 0) {
            char line[200];
            snprintf(line, sizeof line, "D3D9 chain retry %u: Reset %s, Present pending (slots %p/%p, error %lu)",
                     conflicts, resetChained ? "chained" : "pending", v[16], v[17], GetLastError());
            log_line(line);
        }
    }
    log_line("D3D9 device/chain unavailable after retries; overlay disabled");
}

// re5dx9.exe is wrapped in Enigma Protector: it decrypts the game while it starts and checks the image, and a patch in
// that window makes the game quit with "Program integrity check failed". Nothing is patched before the game's entry
// point has run (CRT security cookie 0x11ac150 initialised, its complement next to it), its own window (class
// MTFramework) exists and 3 s have passed. Never on a timeout.
static bool entry_point_passed() {
    const uint32_t *cookie = (const uint32_t *)0x11ac150;
    return readable(cookie, 8) && cookie[0] != 0xbb40e64e && cookie[1] == ~cookie[0];
}
static BOOL CALLBACK find_game_window(HWND window, LPARAM found) {
    DWORD pid = 0;
    char name[32];
    GetWindowThreadProcessId(window, &pid);
    if (pid == GetCurrentProcessId() && GetClassNameA(window, name, sizeof name) && !strcmp(name, "MTFramework")) {
        *(HWND *)found = window;
        return FALSE;
    }
    return TRUE;
}
static bool game_window_up() {
    HWND window = nullptr;
    EnumWindows(find_game_window, (LPARAM)&window);
    return window != nullptr;
}
static bool wait_for(bool (*ready)(), DWORD timeout) {
    for (DWORD start = GetTickCount(); !ready(); Sleep(20))
        if (GetTickCount() - start > timeout)
            return false;
    return true;
}

static DWORD WINAPI install(void *) {
    // The previous run's log is kept as RE5.AnnotatedMap.prev.log (a restart used to wipe findings not yet read).
    char previous[MAX_PATH + 8];
    snprintf(previous, sizeof previous, "%.*s.prev.log", (int)(strlen(logPath) - 4), logPath);
    MoveFileExA(logPath, previous, MOVEFILE_REPLACE_EXISTING);
    FILE *f = fopen(logPath, "wb");
    if (f)
        fclose(f);
    log_line(kVersion);
    load_settings();
    if ((uintptr_t)GetModuleHandle(nullptr) != 0x400000)
        return log_line("Unsupported image base; disabled"), 0;
    // The executable is packed; wait for the unpacked code before checking it.
    unsigned i = 0;
    while (!game_anchors_match() && ++i < 2400)
        Sleep(50);
    if (i == 2400)
        return log_line("Unsupported game version or code unavailable; disabled"), 0;
    if (!wait_for(entry_point_passed, 120000))
        return log_line("Game entry point not reached; disabled (no patch before the integrity check)"), 0;
    if (!wait_for(game_window_up, 300000))
        return log_line("Game window did not appear; disabled"), 0;
    Sleep(3000);
    log_line("Game running; patching now");
    imageReadyEnd = kExeEnd;
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED)
        return log_line("MinHook initialization failed"), 0;
    if (!install_map_hook())
        return 0;
    inputReady = install_input();
    install_gui();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(instance);
    InitializeCriticalSection(&guiLock);
    InitializeCriticalSection(&settingsLock);
    GetModuleFileNameA(instance, iniPath, MAX_PATH);
    char *slash = strrchr(iniPath, '\\');
    if (!slash)
        return FALSE;
    strcpy(slash + 1, "RE5.AnnotatedMap.ini");
    strcpy(logPath, iniPath);
    strcpy(strrchr(logPath, '\\') + 1, "RE5.AnnotatedMap.log");
    HANDLE thread = CreateThread(nullptr, 0, install, nullptr, 0, nullptr);
    if (!thread)
        return FALSE;
    CloseHandle(thread);
    return TRUE;
}
