#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include "MinHook.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx9.h"
#include "memory.h"
#include "addresses.h"
#include "banlist.h"
#include "lobby_members.h"
#include "lobby_ids.h"
#include "lobby_host.h"
#include "lobby_kick.h"
#include "lobby_name.h"
#include "session_watch.h"
#include "menu_ui.h"

// Draws the lobby menu inside SC2. Hooks Direct3D 9 to draw, reads the lobby,
// and asks SC2 to remove banned players from a lobby the local player hosts.
using EndSceneFn = HRESULT(WINAPI*)(IDirect3DDevice9*);
using PresentFn = HRESULT(WINAPI*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
using ChainPresentFn = HRESULT(WINAPI*)(IDirect3DSwapChain9*, const RECT*, const RECT*, HWND, const RGNDATA*, DWORD);
using ResetFn = HRESULT(WINAPI*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
static PresentFn originalPresent;
static ChainPresentFn originalChainPresent;
static EndSceneFn originalEndScene;
static std::atomic<ULONGLONG> lastPresent{0};
static ResetFn originalReset;
static IDirect3DDevice9* activeDevice;
static ImGuiContext* context;
static sc2::SessionWatch sessionWatch;
static sc2::BanList bans;
static sc2::BanList notes;   // Same format; the text is the note.
static bool noteFileUsable = false;
static const char* noteError = "";
static sc2::LobbyIds lobbyIds;
static sc2ui::BanAlerts banAlerts;
static wchar_t dataFolder[MAX_PATH + 16];   // %LOCALAPPDATA%\SC2AutoKicker.
static std::string savedSettings;
static bool banFileUsable = false;
static const char* banError = "";
static std::atomic<bool> typing{false};   // A menu text box has the keyboard.
static bool visible = true;
static std::atomic<ULONGLONG> togglePressed{0};   // Tick of an Insert press not applied yet; 0 when none.
static std::recursive_mutex renderMutex;
static std::atomic<bool> stopping{false};
static std::atomic<unsigned> callbacks{0};
static HMODULE selfModule;
static HWND gameWindow;
static WNDPROC oldWndProc;
static HANDLE unloadEvent;
// The menu's graphics objects belong to SC2's render thread, so unloading asks that thread to free them.
static std::atomic<bool> releaseMenu{false}, menuReleased{false};
// Hooked functions as they look with only our hook in place; see HooksUntouched().
struct HookSite { const unsigned char* start; unsigned char bytes[16]; };
static HookSite hookSites[4];
static int hookSiteCount = 0;
struct CallbackScope { CallbackScope(){++callbacks;} ~CallbackScope(){--callbacks;} };
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static void Log(const char* format, ...);
// The render code picks a slot; the window's thread, where SC2 handles its own menu clicks, removes it.
static const UINT kickMessage = RegisterWindowMessageW(L"SC2AutoKickerKick");
static sc2::LobbyKicker lobbyKicker;
static sc2::KickTarget kickTarget;
static bool kickArmed = false;
static void SendKick() {
    std::lock_guard<std::recursive_mutex> guard(renderMutex);
    if (stopping || !kickArmed) return;
    const sc2::KickTarget target = kickTarget;
    kickArmed = false;
    sc2::LobbySlotsInfo lobby;
    const bool read = sc2::ReadLobbySlots(lobby);
    if (read && target.pending) {
        sc2::LobbyMember members[16]{};
        if (const int count = sc2::ReadLobby(members)) sc2::AttachPendingPlayers(lobby, members, count);
    }
    // The game is read again too: a ban may only cover the one the lobby had a moment ago.
    sc2::LobbyName now{};
    sc2::ReadLobbyName(now);
    const bool banned = target.pending ? sc2::BannedWhileJoining(bans, target.name, target.id, now.game)
                                       : sc2::CertainlyBanned(bans, target.name, target.id, now.game);
    const bool sent = sc2ui::state.autoKick && read && banned && sc2::RemoveFromLobby(lobby, target);
    // No names or IDs, so the log can be shared in a bug report.
    Log("kick: slot %u %s%s", target.slot + 1, target.pending ? "(pending) " : "",
        sent ? "requested" : "skipped, the lobby changed or SC2 looks different");
}
static LRESULT CALLBACK InputProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    CallbackScope callback;
    auto next=oldWndProc;
    if(kickMessage && message==kickMessage) { SendKick(); return 0; }
    bool capture=false;
    {
        std::lock_guard<std::recursive_mutex> guard(renderMutex);
        if(context && !stopping && visible) {
            auto previous=ImGui::GetCurrentContext(); ImGui::SetCurrentContext(context);
            ImGui_ImplWin32_WndProcHandler(window,message,wp,lp);
            auto& io=ImGui::GetIO();
            capture=((message>=WM_MOUSEFIRST && message<=WM_MOUSELAST) && io.WantCaptureMouse)
                || ((message>=WM_KEYFIRST && message<=WM_KEYLAST) && io.WantCaptureKeyboard);
            ImGui::SetCurrentContext(previous);
        }
    }
    return capture ? 1 : CallWindowProcW(next,window,message,wp,lp);
}


static bool FindDataFolder() {
    wchar_t folder[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    swprintf_s(dataFolder, L"%s\\SC2AutoKicker", folder);
    CreateDirectoryW(dataFolder, nullptr);
    return true;
}
// True when the file was read or does not exist yet.
static bool ReadTextFile(const wchar_t* name, std::string& text) {
    wchar_t path[MAX_PATH + 48];
    swprintf_s(path, L"%s\\%s", dataFolder, name);
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    char buffer[4096];
    DWORD count = 0;
    BOOL ok = TRUE;
    while ((ok = ReadFile(file, buffer, sizeof(buffer), &count, nullptr)) != FALSE && count) text.append(buffer, count);
    CloseHandle(file);
    return ok != FALSE;
}
// Writes a new file, then swaps it in, so a crash cannot leave half a file.
static bool WriteTextFile(const wchar_t* name, const std::string& text) {
    wchar_t path[MAX_PATH + 48], temporary[MAX_PATH + 56];
    swprintf_s(path, L"%s\\%s", dataFolder, name);
    swprintf_s(temporary, L"%s.new", path);
    HANDLE file = CreateFileW(temporary, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(file, text.data(), DWORD(text.size()), &written, nullptr) && written == text.size();
    CloseHandle(file);
    return ok && MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
// Rare events only: menu toggles and rendering problems. Render thread only.
static void Log(const char* format, ...) {
    if (!dataFolder[0]) return;
    char text[256];
    SYSTEMTIME now{}; GetLocalTime(&now);
    int length = sprintf_s(text, "%02u:%02u:%02u ", unsigned(now.wHour), unsigned(now.wMinute), unsigned(now.wSecond));
    va_list args; va_start(args, format);
    const int added = _vsnprintf_s(text + length, sizeof(text) - length - 2, _TRUNCATE, format, args);
    va_end(args);
    length = added < 0 ? int(strlen(text)) : length + added;
    text[length++] = '\r'; text[length++] = '\n';
    wchar_t path[MAX_PATH + 48];
    swprintf_s(path, L"%s\\overlay.log", dataFolder);
    static bool started = false;   // Each load starts a new log.
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, started ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    started = true;
    DWORD written = 0;
    WriteFile(file, text, DWORD(length), &written, nullptr);
    CloseHandle(file);
}
static void LoadUserData() {
    banFileUsable = false;
    noteFileUsable = false; noteError = "The notes file could not be read, so changes are off.";
    if (!FindDataFolder()) { dataFolder[0] = 0; banError = "Could not find a folder for the ban list."; return; }
    std::string text, settings;
    if (ReadTextFile(L"banlist.txt", text)) { bans.Parse(text); banFileUsable = true; }
    else banError = "The ban list file could not be read, so changes are off.";
    std::string noteFile;
    if (ReadTextFile(L"notes.txt", noteFile)) { notes.Parse(noteFile); noteFileUsable = true; noteError = ""; }
    if (ReadTextFile(L"settings.txt", settings)) sc2ui::ApplySettings(settings);
    savedSettings = sc2ui::SerializeSettings();
}
static bool SaveBans() { return banFileUsable && WriteTextFile(L"banlist.txt", bans.Serialize()); }
// Saves once a change has settled for a second, so dragging does not write every frame.
static void SaveSettings(bool now) {
    static std::string pending;
    static ULONGLONG since = 0;
    if (!dataFolder[0]) return;
    const std::string current = sc2ui::SerializeSettings();
    if (current == savedSettings) { pending.clear(); return; }
    if (current != pending) { pending = current; since = GetTickCount64(); }
    if (!now && GetTickCount64() - since < 1000) return;
    WriteTextFile(L"settings.txt", current);
    savedSettings = current;   // A failed write waits for the next change rather than retrying each frame.
}
static bool SaveNotes() { return noteFileUsable && WriteTextFile(L"notes.txt", notes.Serialize("player notes: name, note")); }
static void ApplyNoteChange(const sc2ui::Actions& actions) {
    if (!actions.saveNote && !actions.removeNote) return;
    const sc2::BanList before = notes;
    if (actions.removeNote) notes.Remove(actions.noteName, actions.noteId);
    else {
        SYSTEMTIME now{}; GetLocalTime(&now);
        char date[16]; sprintf_s(date, "%04u-%02u-%02u", unsigned(now.wYear), unsigned(now.wMonth), unsigned(now.wDay));
        notes.Set(actions.noteName, sc2::EncodeNote(actions.noteText), date, actions.noteId);
    }
    if (SaveNotes()) noteError = "";
    else { notes = before; if (noteFileUsable) noteError = "The note could not be saved. Nothing was changed."; }
}
static void ApplyBanChange(const sc2ui::Actions& actions) {
    if (!actions.saveBan && !actions.removeBan) return;
    const sc2::BanList before = bans;
    if (actions.removeBan) bans.Remove(actions.banName, actions.banId);
    else {
        SYSTEMTIME now{}; GetLocalTime(&now);
        char date[16]; sprintf_s(date, "%04u-%02u-%02u", unsigned(now.wYear), unsigned(now.wMonth), unsigned(now.wDay));
        bans.Set(actions.banName, actions.banReason, date, actions.banId, actions.banEverywhere, actions.banGames);
        banAlerts.Skip(actions.banName);
    }
    if (SaveBans()) banError = "";
    else { bans = before; if (banFileUsable) banError = "The ban list could not be saved. Nothing was changed."; }
}

// SC2's screens leave different render targets and write masks active, any of which can
// make the menu invisible. Draw to the back buffer with known state, then put it all back.
static void RenderMenu(IDirect3DDevice9* device, IDirect3DSwapChain9* chain) {
    static HRESULT lastProblem = S_OK;
    static bool redirected = false;
    auto report = [](const char* step, HRESULT result) {
        if (result != lastProblem) Log("render: %s failed 0x%08lx", step, static_cast<unsigned long>(result));
        lastProblem = result;
    };
    IDirect3DStateBlock9* state = nullptr;
    HRESULT result = device->CreateStateBlock(D3DSBT_ALL, &state);
    if (FAILED(result)) { report("save state", result); return; }
    IDirect3DSurface9 *back = nullptr, *target = nullptr, *depth = nullptr;
    result = chain ? chain->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back) : device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    if (FAILED(result)) { report("back buffer", result); state->Release(); return; }
    device->GetRenderTarget(0, &target);
    device->GetDepthStencilSurface(&depth);
    if (redirected != (target != back)) {
        redirected = target != back;
        Log("render: SC2 left %s active", redirected ? "another render target" : "the back buffer");
    }
    result = device->SetRenderTarget(0, back);
    if (FAILED(result)) report("set target", result);
    else {
        device->SetDepthStencilSurface(nullptr);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
        device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
        device->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xffffffff);
        device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
        device->SetRenderState(D3DRS_WRAP0, 0);
        device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);
        device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        const bool scene = SUCCEEDED(device->BeginScene());   // Fails if SC2's scene is still open, which is fine.
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        if (scene) originalEndScene(device);
        report("draw", device->TestCooperativeLevel());
    }
    if (target) { device->SetRenderTarget(0, target); target->Release(); }
    device->SetDepthStencilSurface(depth);
    if (depth) depth->Release();
    back->Release();
    state->Apply();   // Last, because changing the target resets the viewport and scissor.
    state->Release();
}
static void SetVisible(bool show) {
    visible = show;
    if (show) return;
    // Hidden menus get no input, so a held key or focused text box would otherwise stay stuck.
    auto previous = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.ClearEventsQueue(); io.ClearInputKeys(); io.ClearInputMouse();
    ImGui::SetWindowFocus(nullptr);
    ImGui::SetCurrentContext(previous);
    typing = false;
}

static void Draw(IDirect3DDevice9* device, IDirect3DSwapChain9* chain, const char* source) {
    D3DDEVICE_CREATION_PARAMETERS params{};
    if (FAILED(device->GetCreationParameters(&params)) || !IsWindow(params.hFocusWindow)) return;
    // Exclude tiny discovery devices and secondary/offscreen windows.
    RECT client{}; GetClientRect(params.hFocusWindow, &client);
    if (client.right < 320 || client.bottom < 200) return;
    static const char* lastSource = "";
    if (source != lastSource) { lastSource = source; Log("render: drawing from %s", source); }
    static ULONGLONG lastFrame = 0;
    const ULONGLONG frameTick = GetTickCount64();
    if (activeDevice && activeDevice != device) {
        // Follow SC2 to a new device once the old one has stopped presenting.
        if (params.hFocusWindow != gameWindow || frameTick - lastFrame < 1000) return;
        auto previous = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(context);
        if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplDX9_Shutdown();   // Empty if the last switch failed.
        const bool ready = ImGui_ImplDX9_Init(device);
        ImGui::SetCurrentContext(previous);
        Log("render: SC2 switched graphics device");
        if (!ready) return;
        activeDevice = device;
    }
    if (lastFrame && frameTick - lastFrame > 1000) Log("render: no frames for %llu ms", frameTick - lastFrame);
    lastFrame = frameTick;
    if (!context) {
        auto previous = ImGui::GetCurrentContext();
        context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.LogFilename = nullptr;
        char windowsPath[MAX_PATH]{}, regularFont[MAX_PATH + 32], strongFont[MAX_PATH + 32];
        GetWindowsDirectoryA(windowsPath, MAX_PATH);
        sprintf_s(regularFont, "%s\\Fonts\\segoeui.ttf", windowsPath);
        sprintf_s(strongFont, "%s\\Fonts\\seguisb.ttf", windowsPath);
        sc2ui::Setup(regularFont, strongFont);
        LoadUserData();
        if (!ImGui_ImplWin32_Init(params.hFocusWindow) || !ImGui_ImplDX9_Init(device)) {
            if (io.BackendPlatformUserData) ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(context); context = nullptr; ImGui::SetCurrentContext(previous); return;
        }
        activeDevice = device;
        gameWindow=params.hFocusWindow;
        SetLastError(0);
        oldWndProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(gameWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&InputProc)));
        if(!oldWndProc) { stopping=true; SetEvent(unloadEvent); }
        ImGui::SetCurrentContext(previous);
    }
    const ULONGLONG pressed = togglePressed.exchange(0);
    if (pressed) SetVisible(!visible);
    if (stopping) return;

    const auto phase = sessionWatch.Phase();
    if (pressed) Log("menu: Insert -> %s, applied after %llu ms, screen %u, window %ldx%ld", visible ? "shown" : "hidden",
        GetTickCount64() - pressed, unsigned(phase), client.right, client.bottom);
    static auto loggedPhase = sc2ui::Phase::Count;
    if (phase != loggedPhase) { loggedPhase = phase; Log("screen %u, menu %s", unsigned(phase), visible ? "shown" : "hidden"); }
    const auto tab = sc2ui::ActiveTab(phase);
    sc2ui::View view;
    view.phase = phase;
    const bool searched = sc2::finder.Progress() == sc2::AddressFinder::State::Done;
    const auto& addresses = sc2::finder.Get();
    view.reader = !searched ? sc2ui::Reader::Searching : !addresses.Lobby() ? sc2ui::Reader::Failed :
        !addresses.CanKick() ? sc2ui::Reader::NoKick : sc2ui::Reader::Ready;
    static bool searchLogged = false;
    if (searched && !searchLogged) {
        searchLogged = true;
        static const char* names[] = {"kick", "open state", "manager", "manager type", "state type", "member list",
                                      "member list type", "id table type", "id member type", "presence store"};
        static_assert(sizeof(names) / sizeof(*names) == size_t(sc2::Item::Count));
        for (int i = 0; i < int(sc2::Item::Count); ++i)
            Log("address: %s %s 0x%x", names[i], addresses.at[i] ? "found at" : "NOT FOUND", addresses.at[i]);
    }
    sc2ui::PlayerRow playerRows[16]{};
    static sc2::LobbyMember lobby[16];
    static int lobbyCount = 0;
    static ULONGLONG lobbyTick = 0;
    static sc2::LobbyName lobbyName{};
    const bool gathering = phase == sc2ui::Phase::Lobby || phase == sc2ui::Phase::Loading;
    static sc2::LobbySlotsInfo slots;   // The player rows below point at its names.
    const bool slotsRead = phase == sc2ui::Phase::Lobby && sc2::ReadLobbySlots(slots);
    if (gathering) {
        sc2::LobbyMember sample[16]{};
        int count = sc2::ReadLobby(sample);
        // If a patch hid the member list, the slots still name everyone who has joined.
        if (!count && slotsRead && !sc2::finder.Get().Members()) count = sc2::MembersFromSlots(slots, sample);
        if (count) {
            sc2::LobbyName latest;
            if (sc2::ReadLobbyName(latest)) lobbyName = latest;
            else if (phase == sc2ui::Phase::Lobby) lobbyName = sc2::LobbyName{};
            const int identified = lobbyIds.Fill(sample, count);
            static int lastCount = 0, lastIdentified = 0;
            if (count != lastCount || identified != lastIdentified) Log("lobby: %d players, %d account IDs", count, identified);
            lastCount = count; lastIdentified = identified;
            bool learned = false, noteLearned = false, ordered = true;
            for (int i = 0; i < count; ++i) {
                // The same Name#code is the same player, so a missed read keeps the ID already seen.
                for (int j = 0; j < lobbyCount && !sample[i].id[0]; ++j) if (!std::strcmp(sample[i].name, lobby[j].name)) {
                    strcpy_s(sample[i].id, lobby[j].id); sample[i].position = lobby[j].position;
                }
                // Joined slots hold the ID too, in case the ID table was not found.
                for (uint32_t j = 0; slotsRead && j < sc2::kLobbySlots && !sample[i].id[0]; ++j)
                    if (!slots.slots[j].pending && slots.slots[j].id[0] && !std::strcmp(sample[i].name, slots.slots[j].name)) {
                        strcpy_s(sample[i].id, slots.slots[j].id); sample[i].position = j;
                    }
                ordered = ordered && sample[i].id[0];
                learned |= bans.Learn(sample[i].name, sample[i].id);
                noteLearned |= notes.Learn(sample[i].name, sample[i].id);
            }
            if (learned) SaveBans();
            if (noteLearned) SaveNotes();
            if (ordered) std::sort(sample, sample + count, [](const sc2::LobbyMember& a, const sc2::LobbyMember& b) { return a.position < b.position; });
            std::copy(sample, sample + count, lobby); lobbyCount = count; lobbyTick = GetTickCount64();
        }
    }
    if (phase == sc2ui::Phase::Lobby) {
        if (slotsRead) {
            // Only a list from this moment can say who is joining; an older one may still hold someone who left.
            if (lobbyCount && GetTickCount64() - lobbyTick < 100) sc2::AttachPendingPlayers(slots, lobby, lobbyCount);
            static uint32_t loggedPending = 0;
            uint32_t pendingNow = 0;
            for (uint32_t i = 0; i < sc2::kLobbySlots; ++i) if (slots.slots[i].pending) pendingNow |= (slots.slots[i].name[0] ? 0x10001u : 1u) << i;
            if (pendingNow != loggedPending) {
                loggedPending = pendingNow;
                Log("pending: slots %04x, matched to a player %04x", pendingNow & 0xffff, pendingNow >> 16);
            }
            const bool kicking = sc2ui::state.autoKick && banFileUsable && sc2::finder.Get().CanKick();
            if (!kicking) lobbyKicker.Reset();
            sc2::LobbyName current{};   // From this moment, never the previous lobby's.
            sc2::ReadLobbyName(current);
            const int slot = kicking ? lobbyKicker.Next(slots, bans, current.game, GetTickCount64()) : -1;
            if (slot >= 0 && !kickArmed) {
                kickTarget = sc2::TargetFor(slots, uint32_t(slot));
                kickArmed = true;
                if (!kickMessage || !PostMessageW(gameWindow, kickMessage, 0, 0)) kickArmed = false;
            }
        }
    } else lobbyKicker.Reset();
    static std::string playerNotes[16];
    const auto noteFor = [](int row, const char* name, const char* id, bool shared) -> const char* {
        const auto* note = notes.Find(name, id, shared);
        if (!note) return nullptr;
        playerNotes[row] = sc2::DecodeNote(note->reason);
        return playerNotes[row].c_str();
    };
    // Fills in a row's ban. The reason is set only when the ban covers this lobby's game.
    const auto markBan = [&](sc2ui::PlayerRow& row, const char* name, const char* id) {
        row.ban = bans.Find(name, id);
        if (row.ban && row.ban->AppliesTo(lobbyName.game)) row.banReason = row.ban->reason.c_str();
    };
    if (gathering && lobbyCount && GetTickCount64() - lobbyTick < 1500) {
        char host[64]{};
        const bool hostKnown = phase == sc2ui::Phase::Lobby && sc2::ReadLobbyHost(host);
        for (int i = 0; i < lobbyCount; ++i) {
            playerRows[i] = {lobby[i].name, uint32_t(i + 1), lobby[i].self, nullptr, lobby[i].id,
                             hostKnown && !std::strcmp(host, lobby[i].name)};
            if (!lobby[i].self) markBan(playerRows[i], lobby[i].name, lobby[i].id);
            if (!lobby[i].self) playerRows[i].note = noteFor(i, lobby[i].name, lobby[i].id, false);
        }
        int rows = lobbyCount;
        // Pending players are missing from SC2's member list until they accept or finish joining.
        for (uint32_t i = 0; slotsRead && i < sc2::kLobbySlots && rows < 16; ++i) {
            const auto& slot = slots.slots[i];
            bool listed = !slot.pending || !slot.name[0];
            for (int j = 0; j < lobbyCount && !listed; ++j) listed = !std::strcmp(lobby[j].name, slot.name);
            if (listed) continue;
            playerRows[rows] = {slot.name, uint32_t(rows + 1), false, nullptr, slot.id};
            markBan(playerRows[rows], slot.name, slot.id);
            playerRows[rows].note = noteFor(rows, slot.name, slot.id, false);
            playerRows[rows].pending = true;
            ++rows;
        }
        view.players = playerRows; view.playerCount = rows; view.playersLive = true;
        view.hosting = slotsRead && slots.Hosting();
    } else if (!gathering) {   // Still handy for banning someone after the lobby closed.
        for (int i = 0; i < lobbyCount; ++i) {
            playerRows[i] = {lobby[i].name, uint32_t(i + 1), lobby[i].self, nullptr, lobby[i].id};
            if (!lobby[i].self) markBan(playerRows[i], lobby[i].name, lobby[i].id);
            if (!lobby[i].self) playerRows[i].note = noteFor(i, lobby[i].name, lobby[i].id, false);
        }
        view.players = playerRows; view.playerCount = lobbyCount;
    }
    if (view.playerCount) { view.lobbyTitle = lobbyName.title; view.gameName = lobbyName.game; }
    // Players are checked even while the menu is hidden; everything below is not.
    const double seconds = GetTickCount64() / 1000.0;
    banAlerts.Update(view, seconds);
    if (!visible && !banAlerts.Active()) return;

    view.bans = bans.Entries().data(); view.banCount = int(bans.Entries().size());
    view.banError = banError; view.banEditable = banFileUsable;
    static std::vector<sc2ui::NoteRow> noteRows;
    static std::vector<std::string> noteTexts;
    noteRows.clear(); noteTexts.clear();
    if (visible && tab == sc2ui::Tab::Notes) {
        for (const auto& note : notes.Entries()) noteTexts.push_back(sc2::DecodeNote(note.reason));
        for (size_t i = 0; i < noteTexts.size(); ++i) {
            const auto& note = notes.Entries()[i];
            noteRows.push_back({note.name.c_str(), noteTexts[i].c_str(), note.added.c_str(), note.id.c_str()});
        }
    }
    view.notes = noteRows.data(); view.noteCount = int(noteRows.size());
    view.noteError = noteError; view.noteEditable = noteFileUsable;

    auto previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    ImGui_ImplDX9_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
    sc2ui::Actions actions;
    if (visible) actions = sc2ui::Draw(view);
    banAlerts.Draw(seconds, 64);
    if (actions.unload) SetEvent(unloadEvent);
    typing = visible && ImGui::GetIO().WantTextInput;
    ApplyBanChange(actions);
    ApplyNoteChange(actions);
    SaveSettings(false);
    ImGui::Render();
    RenderMenu(device, chain);
    ImGui::SetCurrentContext(previous);
    if (actions.hide) { SetVisible(false); Log("menu: hidden with the X button"); }
}

// Frees the menu and its graphics objects. Call with the render lock held.
static void ReleaseMenu() {
    if (context) {
        auto previous = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(context);
        SaveSettings(true);
        if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplDX9_Shutdown();
        if (ImGui::GetIO().BackendPlatformUserData) ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(context);
        ImGui::SetCurrentContext(previous == context ? nullptr : previous);
        context = nullptr; activeDevice = nullptr;
    }
    menuReleased = true;
}
static void Frame(IDirect3DDevice9* device, IDirect3DSwapChain9* chain, const char* source) {
    std::lock_guard<std::recursive_mutex> guard(renderMutex);
    if (!stopping) Draw(device, chain, source);
    else if (releaseMenu && !menuReleased && device == activeDevice) ReleaseMenu();
}

// The menu is drawn as the finished frame is handed over. SC2 ends several scenes per frame,
// so anything drawn at EndScene can be covered by its later screens.
static HRESULT WINAPI Present(IDirect3DDevice9* device, const RECT* from, const RECT* to, HWND window, const RGNDATA* dirty) {
    CallbackScope callback;
    lastPresent = GetTickCount64();
    Frame(device, nullptr, "Present");
    return originalPresent(device, from, to, window, dirty);
}
static HRESULT WINAPI ChainPresent(IDirect3DSwapChain9* chain, const RECT* from, const RECT* to, HWND window, const RGNDATA* dirty, DWORD flags) {
    CallbackScope callback;
    IDirect3DDevice9* device = nullptr;
    if (SUCCEEDED(chain->GetDevice(&device))) {
        lastPresent = GetTickCount64();
        Frame(device, chain, "swap chain Present");
        device->Release();
    }
    return originalChainPresent(chain, from, to, window, dirty, flags);
}
// Fallback, only if neither Present is being called.
static HRESULT WINAPI EndScene(IDirect3DDevice9* device) {
    CallbackScope callback;
    static const ULONGLONG started = GetTickCount64();
    const ULONGLONG now = GetTickCount64(), last = lastPresent;
    if (now - (last ? last : started) > 2000) Frame(device, nullptr, "EndScene");
    return originalEndScene(device);
}
static HRESULT WINAPI Reset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* params) {
    CallbackScope callback;
    std::lock_guard<std::recursive_mutex> guard(renderMutex);
    auto previous = ImGui::GetCurrentContext();
    if (device == activeDevice && context) { ImGui::SetCurrentContext(context); ImGui_ImplDX9_InvalidateDeviceObjects(); }
    auto result = originalReset(device, params);
    if (device == activeDevice && context && SUCCEEDED(result)) ImGui_ImplDX9_CreateDeviceObjects();
    ImGui::SetCurrentContext(previous);
    return result;
}

// MinHook patches a jump at the function, or just before it.
static void RememberHook(void* target) {
    if (!target || hookSiteCount == 4) return;
    auto& site = hookSites[hookSiteCount];
    site.start = static_cast<const unsigned char*>(target) - 5;
    if (sc2::ReadExact(reinterpret_cast<uintptr_t>(site.start), site.bytes, sizeof(site.bytes))) ++hookSiteCount;
}
// False while another overlay has hooked the same function after us. Its chain
// runs through our code, so freeing the DLL then would crash SC2.
static bool HooksUntouched() {
    for (int i = 0; i < hookSiteCount; ++i) {
        unsigned char now[sizeof(HookSite::bytes)]{};
        if (!sc2::ReadExact(reinterpret_cast<uintptr_t>(hookSites[i].start), now, sizeof(now)) ||
            std::memcmp(now, hookSites[i].bytes, sizeof(now))) return false;
    }
    return true;
}
static void UnloadLog(const char* line) {
    std::lock_guard<std::recursive_mutex> guard(renderMutex);
    Log("unload: %s", line);
}
// Gives SC2 its own window procedure back. False while something else is wrapped around ours.
static bool RestoreInput() {
    if (!gameWindow || !oldWndProc || !IsWindow(gameWindow)) return true;
    if (reinterpret_cast<WNDPROC>(GetWindowLongPtrW(gameWindow, GWLP_WNDPROC)) != InputProc) return !IsWindow(gameWindow);
    SetLastError(0);
    return SetWindowLongPtrW(gameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(oldWndProc)) || !GetLastError() || !IsWindow(gameWindow);
}
static DWORD WINAPI Initialize(void*) {
    unloadEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    WNDCLASSW cls{}; cls.lpfnWndProc = DefWindowProcW; cls.hInstance = GetModuleHandleW(nullptr); cls.lpszClassName = L"SC2AutoKickerDeviceProbe";
    if (!unloadEvent || !RegisterClassW(&cls)) { FreeLibraryAndExitThread(selfModule, 1); }
    HWND window = CreateWindowW(cls.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 16, 16, nullptr, nullptr, cls.hInstance, nullptr);
    auto d3d = Direct3DCreate9(D3D_SDK_VERSION);
    IDirect3DDevice9* device = nullptr;
    bool hooksReady = false;
    D3DPRESENT_PARAMETERS params{}; params.Windowed = TRUE; params.SwapEffect = D3DSWAPEFFECT_DISCARD; params.hDeviceWindow = window;
    params.BackBufferFormat = D3DFMT_UNKNOWN; params.BackBufferWidth = 64; params.BackBufferHeight = 64;
    HRESULT result = d3d && window ? d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &params, &device) : E_FAIL;
    if (SUCCEEDED(result)) {
        auto table = *reinterpret_cast<void***>(device);
        IDirect3DSwapChain9* chain = nullptr;
        void* chainPresent = SUCCEEDED(device->GetSwapChain(0, &chain)) ? (*reinterpret_cast<void***>(chain))[3] : nullptr;
        if (chain) chain->Release();
        if (MH_Initialize() == MH_OK) {
            hooksReady = true;
            if (MH_CreateHook(table[42], reinterpret_cast<void*>(&EndScene), reinterpret_cast<void**>(&originalEndScene)) == MH_OK &&
                MH_CreateHook(table[17], reinterpret_cast<void*>(&Present), reinterpret_cast<void**>(&originalPresent)) == MH_OK &&
                MH_CreateHook(table[16], reinterpret_cast<void*>(&Reset), reinterpret_cast<void**>(&originalReset)) == MH_OK) {
                if (chainPresent) MH_CreateHook(chainPresent, reinterpret_cast<void*>(&ChainPresent), reinterpret_cast<void**>(&originalChainPresent));
                MH_EnableHook(MH_ALL_HOOKS);
                for (void* target : {table[42], table[17], table[16], chainPresent}) RememberHook(target);
            }
        }
        device->Release();
    }
    if (d3d) d3d->Release();
    if (window) DestroyWindow(window);
    UnregisterClassW(cls.lpszClassName, cls.hInstance);
    if(FAILED(result)) { FreeLibraryAndExitThread(selfModule,1); }
    sc2::finder.Start();
    sessionWatch.Start();
    // Keys are watched here rather than per frame, so a quick tap during a stutter still counts.
    bool insertDown=false;
    while(WaitForSingleObject(unloadEvent,10)==WAIT_TIMEOUT) {
        DWORD owner=0; GetWindowThreadProcessId(GetForegroundWindow(),&owner);
        const bool focused=owner==GetCurrentProcessId();
        const bool insert=focused && (GetAsyncKeyState(VK_INSERT)&0x8000);
        if(insert && !insertDown) togglePressed=GetTickCount64();
        insertDown=insert;
        if(focused && !typing && (GetAsyncKeyState(VK_END)&0x8000)) SetEvent(unloadEvent);
    }
    // Every step waits until it is safe. While waiting, the overlay is off and only passes calls through.
    stopping=true;
    UnloadLog("started");   // Also waits for a frame that is still being drawn.
    for(bool told=false; !RestoreInput(); Sleep(250))
        if(!told) { told=true; UnloadLog("waiting, another program has wrapped SC2's window input"); }
    // SC2's device is not made for use from several threads, so its render thread
    // frees the menu on its next frame. With no frames for 3 seconds it is idle.
    releaseMenu=true;
    const ULONGLONG asked=GetTickCount64();
    while(!menuReleased) {
        Sleep(10);
        std::lock_guard<std::recursive_mutex> guard(renderMutex);
        if(!menuReleased && (!context || GetTickCount64()-asked>3000)) ReleaseMenu();
    }
    if(hooksReady) {
        for(bool told=false;; Sleep(250)) {
            if(HooksUntouched()) {
                const auto disabled=MH_DisableHook(MH_ALL_HOOKS);
                if(disabled==MH_OK || disabled==MH_ERROR_DISABLED) break;
            }
            if(!told) { told=true; UnloadLog("waiting, another overlay has hooked SC2's rendering"); }
        }
    }
    // No call may still be inside this DLL. Require a quiet quarter second, not one lucky moment.
    for(int quiet=0; quiet<25; Sleep(10)) quiet=callbacks.load() ? 0 : quiet+1;
    lobbyIds.Stop();
    sc2::finder.Stop();
    sessionWatch.Stop();
    if(hooksReady) MH_Uninitialize();
    UnloadLog("finished");
    CloseHandle(unloadEvent);
    FreeLibraryAndExitThread(selfModule,0);
}
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        selfModule=module;
        DisableThreadLibraryCalls(module);
        if (HANDLE thread = CreateThread(nullptr, 0, Initialize, nullptr, 0, nullptr)) CloseHandle(thread);
    }
    return TRUE;
}
