#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "imgui.h"
#include "banlist.h"
#include "session.h"

// Menu presentation only. This file never reads game memory: overlay.cpp fills
// a View each frame and acts on the returned Actions.
namespace sc2ui {
enum class Tab { Lobby, Bans, Notes, Settings, Count };

struct PlayerRow {
    const char* name; uint32_t slot; bool self;
    const char* banReason;   // Null unless the player is banned in this lobby's game.
    const char* id = "";     // Account ID such as 1-S2-1-1234567, or empty when not known.
    bool host = false;       // Hosts the current lobby.
    const char* note = nullptr;   // Null when there is no note.
    bool pending = false;    // Invited or still joining the lobby.
    const sc2::BanEntry* ban = nullptr;   // Their ban, also when it only covers other games.
};
struct NoteRow { const char* name; const char* text; const char* added; const char* id; };
// Whether the lobby could be found in this SC2 version.
enum class Reader { Searching, Ready, NoKick, Failed };
struct View {
    Reader reader = Reader::Ready;
    Phase phase = Phase::Unknown;
    const char* lobbyTitle = "";    // What the host called the lobby; empty when unknown.
    const char* gameName = "";      // The map or arcade game; empty when unknown.
    bool hosting = false;           // The local player hosts this lobby.
    const PlayerRow* players = nullptr; int playerCount = 0;
    bool playersLive = false;       // False: these are the previous lobby's players.
    const sc2::BanEntry* bans = nullptr; int banCount = 0;
    const char* banError = "";
    bool banEditable = true;
    const NoteRow* notes = nullptr; int noteCount = 0;
    const char* noteError = "";
    bool noteEditable = true;
};
struct Actions {
    bool hide = false, unload = false, saveBan = false, removeBan = false;
    const char* banName = "";
    const char* banReason = "";
    const char* banId = "";
    bool banEverywhere = true;
    std::vector<std::string> banGames;
    bool saveNote = false, removeNote = false;
    const char* noteName = "";
    const char* noteText = "";
    const char* noteId = "";
};

struct NoteEditor {
    bool request = false, existing = false, editing = false, focus = false, fixedName = false, fixedId = false;
    char name[64] = "", id[40] = "", text[2000] = "";
};
struct BanEditor {
    bool request = false, existing = false, fixedName = false, fixedId = false;
    char name[64] = "", reason[160] = "", id[40] = "";
    bool everywhere = true;
    struct Game { std::string name; bool banned; };
    std::vector<Game> games;   // Every game known here; ticked ones are banned.
    char newGame[128] = "";
};

inline constexpr ImVec2 kDefaultPos(24, 40), kDefaultSize(680, 470);
struct State {
    Tab tab = Tab::Lobby, next = Tab::Lobby;
    std::string banFilter;   // Game shown on the Ban list tab; empty shows all.
    Phase phase = Phase::Unknown;
    BanEditor editor;
    NoteEditor note;
    float opacity = 0.94f;
    int accent = 0;
    bool compact = false, resetPlacement = false, banPopups = true, autoKick = true;
    ImVec2 pos = kDefaultPos, size = kDefaultSize;   // Follows the window; saved in settings.
    ImFont* body = nullptr;
    ImFont* strong = nullptr;
    ImFont* title = nullptr;
};
inline State state;

inline const ImVec4 kText(.93f, .94f, .96f, 1), kMuted(.60f, .63f, .69f, 1);
inline const ImVec4 kGood(.42f, .85f, .50f, 1), kWarn(.96f, .72f, .30f, 1), kBad(.95f, .40f, .38f, 1);
struct Accent { const char* name; ImVec4 color; };
inline const Accent kAccents[] = {
    {"Amber", ImVec4(.96f, .65f, .24f, 1)}, {"Blue", ImVec4(.36f, .65f, 1, 1)},
    {"Green", ImVec4(.36f, .82f, .56f, 1)}, {"Rose", ImVec4(.96f, .45f, .56f, 1)}};

inline ImU32 Color(ImVec4 c, float alpha = 1) { c.w *= alpha; return ImGui::GetColorU32(c); }
inline ImVec4 WithAlpha(ImVec4 c, float alpha) { c.w = alpha; return c; }
inline ImVec4 AccentColor() { return kAccents[state.accent].color; }

// Applies the tab clicked last frame, so its data is read before it is drawn.
// Joining a lobby opens the Lobby tab once; clicks win after that.
inline Tab ActiveTab(Phase phase) {
    if (phase != state.phase) {
        state.phase = phase;
        if (phase == Phase::Lobby) state.next = Tab::Lobby;
    }
    state.tab = state.next;
    return state.tab;
}

inline ImFont* LoadFont(const char* path, float size) {
    // Latin, accented Latin and Cyrillic, so more player names are readable.
    static const ImWchar ranges[] = {0x20, 0x17F, 0x400, 0x52F, 0};
    auto* fonts = ImGui::GetIO().Fonts;
    if (path) {
        if (FILE* file = std::fopen(path, "rb")) {   // ImGui asserts on a missing file.
            std::fclose(file);
            if (ImFont* font = fonts->AddFontFromFileTTF(path, size, nullptr, ranges)) return font;
        }
    }
    ImFontConfig config; config.SizePixels = size;
    return fonts->AddFontDefault(&config);
}

inline void Setup(const char* regularFont, const char* strongFont) {
    state = State{};
    state.body = LoadFont(regularFont, 17);
    state.strong = LoadFont(strongFont, 17);
    state.title = LoadFont(strongFont, 22);

    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowRounding = 10; style.ChildRounding = 8; style.FrameRounding = 6;
    style.GrabRounding = 6; style.PopupRounding = 6; style.ScrollbarRounding = 6;
    style.WindowBorderSize = 1; style.ChildBorderSize = 0; style.FrameBorderSize = 0;
    style.WindowPadding = ImVec2(16, 14); style.FramePadding = ImVec2(12, 7);
    style.ItemSpacing = ImVec2(10, 9); style.CellPadding = ImVec2(12, 8);
    style.ScrollbarSize = 10; style.GrabMinSize = 14;
    auto* c = style.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kMuted;
    c[ImGuiCol_WindowBg] = ImVec4(.070f, .078f, .098f, 1);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, .45f);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = ImVec4(.13f, .14f, .18f, 1);
    c[ImGuiCol_TextSelectedBg] = ImVec4(1, 1, 1, .22f);
    c[ImGuiCol_PopupBg] = ImVec4(.10f, .11f, .14f, .98f);
    c[ImGuiCol_ChildBg] = ImVec4(1, 1, 1, .045f);
    c[ImGuiCol_Border] = ImVec4(1, 1, 1, .10f);
    c[ImGuiCol_Separator] = ImVec4(1, 1, 1, .08f);
    c[ImGuiCol_FrameBg] = ImVec4(1, 1, 1, .07f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(1, 1, 1, .11f);
    c[ImGuiCol_FrameBgActive] = ImVec4(1, 1, 1, .15f);
    c[ImGuiCol_Button] = ImVec4(1, 1, 1, .08f);
    c[ImGuiCol_ButtonHovered] = ImVec4(1, 1, 1, .14f);
    c[ImGuiCol_ButtonActive] = ImVec4(1, 1, 1, .20f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableHeaderBg] = ImVec4(1, 1, 1, .05f);
    c[ImGuiCol_TableBorderLight] = c[ImGuiCol_TableBorderStrong] = ImVec4(1, 1, 1, .06f);
    c[ImGuiCol_TableRowBg] = c[ImGuiCol_TableRowBgAlt] = ImVec4(0, 0, 0, 0);
}

inline void Muted(const char* text) { ImGui::TextColored(kMuted, "%s", text); }
inline void MutedWrapped(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

inline void DrawIcon(ImDrawList* d, Tab tab, ImVec2 c, ImU32 col) {
    const float w = 1.6f;
    auto p = [c](float x, float y) { return ImVec2(c.x + x, c.y + y); };
    switch (tab) {
    case Tab::Lobby:
        for (float x = -4; x <= 4; x += 8) {
            d->AddCircle(p(x, -3), 2.8f, col, 18, w);
            d->PathArcTo(p(x, 7), 4, 3.1416f, 6.2832f, 14); d->PathStroke(col, ImDrawFlags_Closed, w);
        }
        break;
    case Tab::Bans:
        d->AddCircle(c, 7.5f, col, 28, w);
        d->AddLine(p(-5.3f, -5.3f), p(5.3f, 5.3f), col, w);
        break;
    case Tab::Notes:
        d->AddRect(p(-6, -8), p(6, 8), col, 2, 0, w);
        for (float y = -4; y <= 4; y += 4) d->AddLine(p(-3, y), p(y > 0 ? 1.0f : 3.0f, y), col, w);
        break;
    case Tab::Settings:
        for (int i = 0; i < 3; ++i) {
            const float y = -5.0f + i * 5.0f, knob = i == 1 ? -3.0f : 3.0f;
            d->AddLine(p(-7, y), p(7, y), col, w);
            d->AddCircleFilled(p(knob, y), 2.6f, col, 12);
        }
        break;
    default: break;
    }
}

inline const char* TabName(Tab tab) {
    static const char* names[] = {"Lobby", "Ban list", "Notes", "Settings"};
    return names[int(tab)];
}

inline void NavItem(Tab tab, float height) {
    const bool selected = state.tab == tab;
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 size(ImGui::GetContentRegionAvail().x, height);
    if (ImGui::InvisibleButton(TabName(tab), size)) state.next = tab;
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 max(min.x + size.x, min.y + size.y);
    auto* d = ImGui::GetWindowDrawList();
    if (selected) d->AddRectFilled(min, max, Color(AccentColor(), .16f), 7);
    else if (hovered) d->AddRectFilled(min, max, IM_COL32(255, 255, 255, 14), 7);
    const ImU32 col = selected ? Color(AccentColor()) : Color(hovered ? kText : kMuted);
    const float iconX = state.compact ? min.x + size.x * .5f : min.x + 21;
    DrawIcon(d, tab, ImVec2(iconX, min.y + size.y * .5f), col);
    if (!state.compact) {
        ImFont* font = selected ? state.strong : state.body;
        d->AddText(font, font->FontSize, ImVec2(min.x + 42, min.y + (size.y - font->FontSize) * .5f),
                   Color(selected || hovered ? kText : kMuted), TabName(tab));
    } else if (hovered) ImGui::SetTooltip("%s", TabName(tab));
}

inline void Heading(const char* title, const char* subtitle) {
    ImGui::PushFont(state.title); ImGui::TextUnformatted(title); ImGui::PopFont();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 6);
    MutedWrapped(subtitle);
    ImGui::Dummy(ImVec2(0, 2));
}

inline bool BeginCard(const char* id, ImVec2 size) {
    return ImGui::BeginChild(id, size, ImGuiChildFlags_AlwaysUseWindowPadding,
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}
inline void CenteredText(const char* text, ImVec4 color, float wrap) {
    const float width = ImGui::CalcTextSize(text, nullptr, false, wrap).x;
    const float x = ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - width) * .5f;
    ImGui::SetCursorPosX(x);
    ImGui::PushTextWrapPos(x + width + 1);
    ImGui::TextColored(color, "%s", text);
    ImGui::PopTextWrapPos();
}
inline void EmptyState(Tab icon, const char* title, const char* body) {
    BeginCard("empty", ImVec2(0, 0));
    const ImVec2 area = ImGui::GetContentRegionAvail(), origin = ImGui::GetCursorScreenPos();
    const float top = area.y > 130 ? (area.y - 116) * .5f : 0;
    const ImVec2 center(origin.x + area.x * .5f, origin.y + top + 20);
    ImGui::GetWindowDrawList()->AddCircleFilled(center, 20, IM_COL32(255, 255, 255, 14), 32);
    DrawIcon(ImGui::GetWindowDrawList(), icon, center, Color(kMuted));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + top + 50);
    ImGui::PushFont(state.strong); CenteredText(title, kText, area.x); ImGui::PopFont();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4);
    CenteredText(body, kMuted, area.x < 340 ? area.x : 340);
    ImGui::EndChild();
}

// Splits "Name#123" so the character code can be drawn quietly after the name.
inline const char* CodeStart(const char* name) {
    const char* hash = nullptr;
    for (const char* c = name; *c; ++c) if (*c == '#') hash = c;
    if (!hash || hash == name || !hash[1]) return name + std::strlen(name);
    for (const char* c = hash + 1; *c; ++c) if (*c < '0' || *c > '9') return name + std::strlen(name);
    return hash;
}

// Loose check while typing; banlist.h does the exact one when saving.
inline bool LooksLikeId(const char* text) {
    unsigned region = 0, realm = 0; unsigned long long number = 0; int used = 0;
    while (*text == ' ') ++text;
    if (std::sscanf(text, "%2u-%*1[Ss]2-%2u-%10llu%n", &region, &realm, &number, &used) != 3 || !used || !number) return false;
    for (text += used; *text; ++text) if (*text != ' ') return false;
    return true;
}
// "Copy ID" button that confirms for a moment. IDs are drawn once per row, so the pointer's text is the key.
inline void CopyIdButton(const char* id) {
    static std::string copied;
    static double until = 0;
    const bool done = copied == id && ImGui::GetTime() < until;
    if (ImGui::Button(done ? "Copied###copy" : "Copy ID###copy", ImVec2(-1, 0))) {
        ImGui::SetClipboardText(id); copied = id; until = ImGui::GetTime() + 1.5;
    }
}
// Every game that appears in the ban list, plus the current lobby's.
inline std::vector<std::string> KnownGames(const View& v) {
    std::vector<std::string> games;
    if (*v.gameName) games.push_back(v.gameName);
    for (int i = 0; i < v.banCount; ++i)
        for (const auto& game : v.bans[i].games) if (!sc2::HasGame(games, game)) games.push_back(game);
    return games;
}
// "Every game", or the names of the chosen games.
inline std::string GamesText(const sc2::BanEntry& ban, const char* separator = ", ") {
    if (ban.everywhere) return "Every game";
    std::string text;
    for (const auto& game : ban.games) text += (text.empty() ? "" : separator) + game;
    return text;
}
// ban: the player's present ban, or null. addCurrent ticks the current lobby's game.
inline void OpenBanEditor(const View& v, const char* name, const char* id, const sc2::BanEntry* ban, bool addCurrent) {
    auto& editor = state.editor;
    editor = BanEditor{};
    editor.request = true;
    editor.fixedName = *name != 0;
    editor.fixedId = *id != 0;
    editor.existing = ban != nullptr;
    std::snprintf(editor.name, sizeof(editor.name), "%s", name);
    std::snprintf(editor.id, sizeof(editor.id), "%s", id);
    std::snprintf(editor.reason, sizeof(editor.reason), "%s", ban ? ban->reason.c_str() : "");
    // A new ban covers the current game only; without one it covers every game.
    editor.everywhere = ban ? ban->everywhere : !(addCurrent && *v.gameName);
    if (ban) for (const auto& game : ban->games) editor.games.push_back({game, true});   // Banned games first.
    for (const auto& game : KnownGames(v)) {
        const bool current = addCurrent && sc2::SameGame(game, v.gameName);
        bool listed = false;
        for (auto& item : editor.games) if (sc2::SameGame(item.name, game)) { listed = true; item.banned |= current; }
        if (!listed) editor.games.push_back({game, current});
    }
}
// Where the ban counts: every game, or the ticked ones. Returns false when nothing is chosen.
inline bool BanScope(BanEditor& editor) {
    int chosen = 0;
    for (const auto& game : editor.games) chosen += game.banned;
    Muted("Banned in");
    if (ImGui::RadioButton("Every game", editor.everywhere)) editor.everywhere = true;
    ImGui::SameLine(0, 18);
    char label[48];
    std::snprintf(label, sizeof(label), "Only these games (%d)###chosen", chosen);
    if (ImGui::RadioButton(label, !editor.everywhere)) editor.everywhere = false;
    if (editor.everywhere) return true;
    if (!editor.games.empty()) {
        const float row = ImGui::GetFrameHeightWithSpacing();
        const int shown = editor.games.size() < 4 ? int(editor.games.size()) : 4;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 9));
        ImGui::BeginChild("games", ImVec2(0, row * shown + 9), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();
        for (size_t i = 0; i < editor.games.size(); ++i) {
            ImGui::PushID(int(i));
            ImGui::Checkbox("##game", &editor.games[i].banned);
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(editor.games[i].name.c_str());
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    const float add = ImGui::CalcTextSize("Add game").x + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SetNextItemWidth(-add - ImGui::GetStyle().ItemSpacing.x);
    bool enter = ImGui::InputTextWithHint("##newgame", "Another game's exact name", editor.newGame, sizeof(editor.newGame),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    enter |= ImGui::Button("Add game");
    const std::string typed = sc2::CleanField(editor.newGame);
    if (enter && !typed.empty()) {
        bool listed = false;
        for (auto& game : editor.games) if (sc2::SameGame(game.name, typed)) { game.banned = listed = true; }
        if (!listed) editor.games.insert(editor.games.begin(), {typed, true});
        editor.newGame[0] = 0;
        return true;
    }
    if (!chosen) ImGui::TextColored(kWarn, "Tick at least one game.");
    return chosen != 0;
}
inline void BanEditorPopup(const View& v, Actions& actions) {
    auto& editor = state.editor;
    if (editor.request) ImGui::OpenPopup("Ban list entry");
    const bool opening = editor.request;
    editor.request = false;
    const ImVec2 pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    ImGui::SetNextWindowPos(ImVec2(pos.x + size.x * .5f, pos.y + size.y * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(ImVec2(400, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
    if (ImGui::BeginPopupModal("Ban list entry", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushFont(state.title);
        ImGui::TextUnformatted(editor.existing ? "Edit ban" : "Add to ban list");
        ImGui::PopFont();
        if (editor.fixedName) {
            ImGui::PushFont(state.strong); ImGui::TextUnformatted(editor.name); ImGui::PopFont();
            if (editor.fixedId) { ImGui::SameLine(); Muted(editor.id); }
        } else {
            Muted("Player name");
            if (opening) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("##name", editor.name, sizeof(editor.name));
        }
        if (editor.fixedId) { if (!editor.fixedName) { Muted("Account ID"); ImGui::TextUnformatted(editor.id); } }
        else {
            Muted("Account ID (paste one, or leave blank)");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##id", "1-S2-1-1234567", editor.id, sizeof(editor.id));
        }
        bool hasId = false;
        for (const char* c = editor.id; *c; ++c) hasId |= *c != ' ';
        const bool badId = hasId && !LooksLikeId(editor.id);
        if (badId) ImGui::TextColored(kBad, "An account ID looks like 1-S2-1-1234567");
        Muted("Reason");
        if (opening && editor.fixedName) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-1);
        const bool enter = ImGui::InputTextWithHint("##reason", "For example: leaves early", editor.reason,
                                                    sizeof(editor.reason), ImGuiInputTextFlags_EnterReturnsTrue);
        const bool scoped = BanScope(editor);
        ImGui::Dummy(ImVec2(0, 2));
        bool named = false;
        for (const char* c = editor.name; *c; ++c) named |= *c != ' ';
        named = (named || hasId) && !badId && scoped;   // A name or an ID is enough.
        ImGui::BeginDisabled(!named || !v.banEditable);
        ImGui::PushStyleColor(ImGuiCol_Button, WithAlpha(AccentColor(), .28f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, WithAlpha(AccentColor(), .42f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, WithAlpha(AccentColor(), .55f));
        const bool save = ImGui::Button(editor.existing ? "Save" : "Add player");
        ImGui::PopStyleColor(3);
        ImGui::EndDisabled();
        if (named && v.banEditable && (save || enter)) {
            actions.saveBan = true; actions.banName = editor.name; actions.banReason = editor.reason; actions.banId = editor.id;
            actions.banEverywhere = editor.everywhere;
            for (const auto& game : editor.games) if (game.banned) actions.banGames.push_back(game.name);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
        if (editor.existing) {
            const char* text = "Remove ban";
            const float width = ImGui::CalcTextSize(text).x + ImGui::GetStyle().FramePadding.x * 2;
            ImGui::SameLine(ImGui::GetWindowWidth() - width - 18);
            ImGui::PushStyleColor(ImGuiCol_Button, WithAlpha(kBad, .18f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, WithAlpha(kBad, .32f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, WithAlpha(kBad, .45f));
            ImGui::BeginDisabled(!v.banEditable);
            if (ImGui::Button(text)) {
                actions.removeBan = true; actions.banName = editor.name; actions.banId = editor.id;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::PopStyleColor(3);
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

inline void OpenNote(const char* name, const char* text, const char* id) {
    auto& note = state.note;
    note = NoteEditor{};
    note.request = true;
    note.fixedName = *name != 0; note.fixedId = *id != 0;
    note.existing = text != nullptr;
    note.editing = note.focus = !note.existing;   // A saved note opens for reading first.
    std::snprintf(note.name, sizeof(note.name), "%s", name);
    std::snprintf(note.id, sizeof(note.id), "%s", id);
    std::snprintf(note.text, sizeof(note.text), "%s", text ? text : "");
}
inline bool HasText(const char* text) {
    for (; *text; ++text) if (*text != ' ' && *text != '\n') return true;
    return false;
}
inline void NotePopup(const View& v, Actions& actions) {
    auto& note = state.note;
    if (note.request) ImGui::OpenPopup("Player note");
    note.request = false;
    const ImVec2 pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    ImGui::SetNextWindowPos(ImVec2(pos.x + size.x * .5f, pos.y + size.y * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(ImVec2(440, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
    if (ImGui::BeginPopupModal("Player note", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushFont(state.title);
        ImGui::TextUnformatted(note.fixedName ? note.name : note.existing ? "Note" : "Add a note");
        ImGui::PopFont();
        if (!note.fixedName && !note.existing) {
            Muted("Player name");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("##name", note.name, sizeof(note.name));
        }
        if (note.fixedId) Muted(note.id);
        else if (!note.fixedName) {
            Muted("Account ID (paste one, or leave blank)");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##id", "1-S2-1-1234567", note.id, sizeof(note.id));
        }
        const bool badId = HasText(note.id) && !LooksLikeId(note.id);
        if (badId) ImGui::TextColored(kBad, "An account ID looks like 1-S2-1-1234567");
        bool save = false;
        if (note.editing) {
            if (note.focus && note.fixedName) ImGui::SetKeyboardFocusHere();
            note.focus = false;
            save = ImGui::InputTextMultiline("##text", note.text, sizeof(note.text), ImVec2(-1, 150),
                ImGuiInputTextFlags_CtrlEnterForNewLine | ImGuiInputTextFlags_EnterReturnsTrue);
            Muted("Enter saves. Ctrl+Enter starts a new line.");
        } else {
            ImGui::BeginChild("note text", ImVec2(0, 170), ImGuiChildFlags_AlwaysUseWindowPadding);
            ImGui::TextWrapped("%s", note.text);
            ImGui::EndChild();
        }
        ImGui::Dummy(ImVec2(0, 2));
        const bool ready = v.noteEditable && !badId && HasText(note.text) && (HasText(note.name) || HasText(note.id));
        if (note.editing) {
            ImGui::BeginDisabled(!ready);
            ImGui::PushStyleColor(ImGuiCol_Button, WithAlpha(AccentColor(), .28f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, WithAlpha(AccentColor(), .42f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, WithAlpha(AccentColor(), .55f));
            save |= ImGui::Button("Save note");
            ImGui::PopStyleColor(3);
            ImGui::EndDisabled();
            if (save && ready) {
                actions.saveNote = true; actions.noteName = note.name; actions.noteText = note.text; actions.noteId = note.id;
                ImGui::CloseCurrentPopup();
            }
        } else {
            ImGui::BeginDisabled(!v.noteEditable);
            if (ImGui::Button("Edit")) note.editing = note.focus = true;
            ImGui::EndDisabled();
        }
        ImGui::SameLine();
        if (ImGui::Button(note.editing ? "Cancel" : "Close") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
        if (note.existing) {
            const char* text = "Delete";
            const float width = ImGui::CalcTextSize(text).x + ImGui::GetStyle().FramePadding.x * 2;
            ImGui::SameLine(ImGui::GetWindowWidth() - width - 18);
            ImGui::PushStyleColor(ImGuiCol_Button, WithAlpha(kBad, .18f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, WithAlpha(kBad, .32f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, WithAlpha(kBad, .45f));
            ImGui::BeginDisabled(!v.noteEditable);
            if (ImGui::Button(text)) {
                actions.removeNote = true; actions.noteName = note.name; actions.noteId = note.id;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::PopStyleColor(3);
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}
// Page icon beside a player: lit when there is a note, which shows on hover.
inline void NoteButton(const PlayerRow& player) {
    const float height = ImGui::GetFrameHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::PushStyleColor(ImGuiCol_Button, player.note ? WithAlpha(AccentColor(), .24f) : ImGui::GetStyle().Colors[ImGuiCol_Button]);
    if (ImGui::Button("##note", ImVec2(30, height))) OpenNote(player.name, player.note, player.id);
    ImGui::PopStyleColor();
    DrawIcon(ImGui::GetWindowDrawList(), Tab::Notes, ImVec2(at.x + 15, at.y + height * .5f), Color(player.note ? AccentColor() : kMuted));
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(320);
        ImGui::TextUnformatted(player.note ? player.note : "Add a note");
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}
inline void NotesTab(const View& v) {
    char summary[64];
    std::snprintf(summary, sizeof(summary), "%d note%s, saved on this PC", v.noteCount, v.noteCount == 1 ? "" : "s");
    Heading("Notes", summary);
    ImGui::BeginDisabled(!v.noteEditable);
    if (ImGui::Button("Add note")) OpenNote("", nullptr, "");
    ImGui::EndDisabled();
    if (*v.noteError) {
        ImGui::PushStyleColor(ImGuiCol_Text, kBad);
        ImGui::TextWrapped("%s", v.noteError);
        ImGui::PopStyleColor();
    }
    if (!v.noteCount) {
        EmptyState(Tab::Notes, "No notes yet", "Press the page icon beside a player to write one.");
        return;
    }
    if (!ImGui::BeginTable("noteTable", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1);
    ImGui::TableSetupColumn("Note", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("Added", ImGuiTableColumnFlags_WidthFixed, 82);
    ImGui::TableSetupColumn("##open", ImGuiTableColumnFlags_WidthFixed, 56);
    ImGui::TableHeadersRow();
    for (int i = 0; i < v.noteCount; ++i) {
        const NoteRow& note = v.notes[i];
        ImGui::PushID(i);
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
        if (*note.name) ImGui::TextUnformatted(note.name); else Muted("Name not seen yet");
        if (*note.id) { ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 7); Muted(note.id); }
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
        const char* line = std::strchr(note.text, '\n');   // First line only; Open shows it all.
        ImGui::TextColored(kMuted, "%.*s", line ? int(line - note.text) : int(std::strlen(note.text)), note.text);
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); Muted(note.added);
        ImGui::TableNextColumn();
        if (ImGui::Button("Open", ImVec2(-1, 0))) OpenNote(note.name, note.text, note.id);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

inline void LobbyTab(const View& v) {
    const bool lobby = v.phase == Phase::Lobby, waiting = lobby || v.phase == Phase::Loading;
    int joining = 0;
    for (int i = 0; i < v.playerCount; ++i) joining += v.players[i].pending;
    char summary[96];
    if (!v.playersLive) std::snprintf(summary, sizeof(summary), "%s", v.playerCount ? "From your last lobby" : "No players yet");
    else if (joining) std::snprintf(summary, sizeof(summary), "%d player%s, %d pending", v.playerCount - joining,
                                    v.playerCount - joining == 1 ? "" : "s", joining);
    else std::snprintf(summary, sizeof(summary), "%d player%s", v.playerCount, v.playerCount == 1 ? "" : "s");
    // The host's own title when there is one, otherwise the game's name.
    const char* name = *v.lobbyTitle ? v.lobbyTitle : *v.gameName ? v.gameName : "Lobby";
    if (*v.lobbyTitle && *v.gameName) {
        char line[256];
        std::snprintf(line, sizeof(line), "%s  |  %s", v.gameName, summary);
        Heading(name, line);
    } else Heading(name, summary);
    if (v.reader == Reader::Failed) {
        EmptyState(Tab::Lobby, "This SC2 update is not supported yet", "SC2 changed how its lobby works, so players cannot be read. Look for a newer version of this overlay.");
        return;
    }
    if (v.reader == Reader::Searching) MutedWrapped("Finding the lobby in this SC2 version. This takes a few seconds.");
    if (v.reader == Reader::NoKick) ImGui::TextColored(kWarn, "Auto-kick is not available in this SC2 version.");
    else if (lobby && v.hosting) {
        ImGui::TextColored(state.autoKick ? kGood : kWarn, "%s", state.autoKick ?
            "You are the host. Banned players are kicked automatically." : "You are the host. Auto-kick is off.");
    }
    if (lobby && v.playersLive && !*v.gameName)
        ImGui::TextColored(kWarn, "This lobby's game is not known, so only bans for every game count here.");
    if (waiting && !v.playersLive && v.reader != Reader::Searching)
        MutedWrapped("This lobby's players could not be read yet. They are checked against your ban list as soon as they can be.");
    if (!v.playerCount) {
        EmptyState(Tab::Lobby, "No players to show", "Names appear here when you join a lobby.");
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8, 8));   // Leaves room for the note button.
    const bool table = ImGui::BeginTable("playerTable", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX);
    ImGui::PopStyleVar();
    if (!table) return;
    ImGui::TableSetupColumn("Slot", ImGuiTableColumnFlags_WidthFixed, 26);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Copy", ImGuiTableColumnFlags_WidthFixed, 72);
    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 92);
    for (int i = 0; i < v.playerCount; ++i) {
        const PlayerRow& player = v.players[i];
        ImGui::PushID(i);
        ImGui::TableNextRow();
        if (player.banReason) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, Color(kBad, .10f));
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(kMuted, "%u", player.slot);
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
        ImGui::PushFont(player.banReason || player.self ? state.strong : state.body);
        const char* code = CodeStart(player.name);
        ImGui::TextColored(player.banReason ? kBad : player.self ? AccentColor() : kText, "%.*s", int(code - player.name), player.name);
        ImGui::PopFont();
        if (*code) { ImGui::SameLine(0, 2); Muted(code); }
        if (player.host) { ImGui::SameLine(); ImGui::TextColored(kGood, "Host"); }
        if (player.pending) { ImGui::SameLine(); Muted("Pending"); }
        if (player.self) { ImGui::SameLine(); Muted("You"); }
        if (*player.id || lobby) {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 7);
            Muted(*player.id ? player.id : "Finding account ID...");
            if (player.banReason) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 7);
        }
        if (player.banReason) {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 7);
            MutedWrapped(*player.banReason ? player.banReason : "No reason given");
        } else if (player.ban) {
            if (!*player.id && !lobby) ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 7);
            ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
            ImGui::TextWrapped("Banned in: %s", GamesText(*player.ban).c_str());
            ImGui::PopStyleColor();
        }
        ImGui::TableNextColumn();
        if (*player.id) CopyIdButton(player.id);
        ImGui::TableNextColumn();
        if (!player.self && (player.note || v.noteEditable)) { NoteButton(player); ImGui::SameLine(0, 6); }
        if (!player.self && v.banEditable &&
            ImGui::Button(player.banReason ? "Edit" : "Ban", ImVec2(-1, 0)))
            OpenBanEditor(v, player.name, player.id, player.ban, !player.banReason);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

inline void BansTab(const View& v) {
    const auto games = KnownGames(v);
    if (!state.banFilter.empty() && !sc2::HasGame(games, state.banFilter)) state.banFilter.clear();
    const auto shown = [](const sc2::BanEntry& ban) { return state.banFilter.empty() || ban.AppliesTo(state.banFilter); };
    int count = 0;
    for (int i = 0; i < v.banCount; ++i) count += shown(v.bans[i]);
    char summary[64];
    std::snprintf(summary, sizeof(summary), "%d player%s, saved on this PC", count, count == 1 ? "" : "s");
    Heading("Ban list", summary);
    ImGui::BeginDisabled(!v.banEditable);
    if (ImGui::Button("Add player")) OpenBanEditor(v, "", "", nullptr, true);
    ImGui::EndDisabled();
    ImGui::SameLine(0, 18);
    ImGui::Checkbox("Auto-kick banned players when I host", &state.autoKick);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Removes them from your lobby, before the match starts,\nwhen their ban covers the lobby's game.\n"
        "Needs their account ID or exact Name#123. A plain name is only marked.");
    if (*v.banError) {
        ImGui::PushStyleColor(ImGuiCol_Text, kBad);
        ImGui::TextWrapped("%s", v.banError);
        ImGui::PopStyleColor();
    }
    if (!v.banCount) {
        EmptyState(Tab::Bans, "Your ban list is empty", "Add a name or account ID here, or press Ban beside a player.");
        return;
    }
    ImGui::AlignTextToFramePadding(); Muted("Show bans for"); ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##filter", state.banFilter.empty() ? "All games" : state.banFilter.c_str())) {
        if (ImGui::Selectable("All games", state.banFilter.empty())) state.banFilter.clear();
        for (size_t i = 0; i < games.size(); ++i) {
            ImGui::PushID(int(i));
            if (ImGui::Selectable(games[i].c_str(), sc2::SameGame(games[i], state.banFilter))) state.banFilter = games[i];
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (!count) {
        EmptyState(Tab::Bans, "Nobody is banned in this game", "Choose All games to see everyone on your list.");
        return;
    }
    if (!ImGui::BeginTable("banTable", 5, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_PadOuterX)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("Banned in", ImGuiTableColumnFlags_WidthStretch, 1.1f);
    ImGui::TableSetupColumn("Reason", ImGuiTableColumnFlags_WidthStretch, 1);
    ImGui::TableSetupColumn("Added", ImGuiTableColumnFlags_WidthFixed, 82);
    ImGui::TableSetupColumn("##edit", ImGuiTableColumnFlags_WidthFixed, 54);
    ImGui::TableHeadersRow();
    for (int i = 0; i < v.banCount; ++i) {
        const sc2::BanEntry& ban = v.bans[i];
        if (!shown(ban)) continue;
        ImGui::PushID(i);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        // Clicking anywhere on the player opens the ban with all of its games.
        const ImVec2 at = ImGui::GetCursorPos();
        const float height = ImGui::GetFrameHeight() + (ban.id.empty() ? 0 : ImGui::GetTextLineHeight() + 2);
        bool open = ImGui::Selectable("##open", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, ImVec2(0, height));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Banned in:\n%s", GamesText(ban, "\n").c_str());
        ImGui::SetCursorPos(at);
        ImGui::AlignTextToFramePadding();
        if (!ban.name.empty()) ImGui::TextUnformatted(ban.name.c_str()); else Muted("Name not seen yet");
        if (!ban.id.empty()) { ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 7); Muted(ban.id.c_str()); }
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
        if (ban.everywhere) ImGui::TextUnformatted("Every game");
        else if (ban.games.size() == 1) ImGui::TextWrapped("%s", ban.games[0].c_str());
        else ImGui::Text("%d games", int(ban.games.size()));
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); MutedWrapped(ban.reason.empty() ? "No reason given" : ban.reason.c_str());
        ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); Muted(ban.added.c_str());
        ImGui::TableNextColumn();
        open |= ImGui::Button("Edit", ImVec2(-1, 0));
        if (open && v.banEditable) OpenBanEditor(v, ban.name.c_str(), ban.id.c_str(), &ban, false);
        ImGui::PopID();
    }
    ImGui::EndTable();
}

inline void SettingsTab(Actions& actions) {
    Heading("Settings", "Saved automatically");
    const float control = 150;
    auto label = [control](const char* text) {
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(text); ImGui::SameLine(control);
    };
    label("Background");
    ImGui::SetNextItemWidth(-1);
    float percent = state.opacity * 100;
    if (ImGui::SliderFloat("##opacity", &percent, 40, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) state.opacity = percent / 100;

    label("Accent");
    for (int i = 0; i < IM_ARRAYSIZE(kAccents); ++i) {
        if (i) ImGui::SameLine();
        ImGui::PushID(i);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float size = ImGui::GetFrameHeight();
        if (ImGui::InvisibleButton("accent", ImVec2(size, size))) state.accent = i;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kAccents[i].name);
        const ImVec2 center(at.x + size * .5f, at.y + size * .5f);
        ImGui::GetWindowDrawList()->AddCircleFilled(center, 9, Color(kAccents[i].color), 24);
        if (state.accent == i) ImGui::GetWindowDrawList()->AddCircle(center, 13, Color(kText), 28, 1.6f);
        ImGui::PopID();
    }

    label("Compact sidebar");
    ImGui::Checkbox("##compact", &state.compact);
    label("Ban pop-ups");
    ImGui::Checkbox("##popups", &state.banPopups);
    label("Auto-kick");
    ImGui::Checkbox("##autokick", &state.autoKick);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Kicks players on your ban list from lobbies you host");
    label("Menu placement");
    if (ImGui::Button("Reset position and size")) state.resetPlacement = true;
    ImGui::Separator();
    label("Overlay");
    ImGui::PushStyleColor(ImGuiCol_Button, WithAlpha(kBad, .18f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, WithAlpha(kBad, .32f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, WithAlpha(kBad, .45f));
    if (ImGui::Button("Unload overlay")) actions.unload = true;
    ImGui::PopStyleColor(3);
}

// Keeps the header reachable if the saved spot is off this screen.
inline ImVec2 OnScreen(ImVec2 pos) {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    if (pos.x > screen.x - 200) pos.x = screen.x - 200;
    if (pos.y > screen.y - 60) pos.y = screen.y - 60;
    return ImVec2(pos.x < 0 ? 0 : pos.x, pos.y < 0 ? 0 : pos.y);
}

// Settings are saved as "name=whole number" lines; unknown lines are ignored.
inline std::string SerializeSettings() {
    char text[256];
    std::snprintf(text, sizeof(text), "opacity=%d\r\naccent=%d\r\ncompact=%d\r\npopups=%d\r\nautokick=%d\r\n"
        "x=%d\r\ny=%d\r\nwidth=%d\r\nheight=%d\r\n", int(state.opacity * 100 + .5f), state.accent, int(state.compact),
        int(state.banPopups), int(state.autoKick),
        int(state.pos.x), int(state.pos.y), int(state.size.x), int(state.size.y));
    return text;
}
inline void ApplySettings(const std::string& text) {
    const auto number = [&text](const char* name, int low, int high, int fallback) {
        const std::string key = std::string(name) + "=";
        for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + 1)) {
            if (at && text[at - 1] != '\n') continue;
            const char* start = text.c_str() + at + key.size();
            char* end = nullptr;
            const long value = std::strtol(start, &end, 10);
            return end == start || value < low || value > high ? fallback : int(value);
        }
        return fallback;
    };
    const auto flag = [&number](const char* name, bool& value) { value = number(name, 0, 1, value) != 0; };
    state.opacity = number("opacity", 40, 100, int(state.opacity * 100 + .5f)) / 100.0f;
    state.accent = number("accent", 0, IM_ARRAYSIZE(kAccents) - 1, state.accent);
    flag("compact", state.compact); flag("popups", state.banPopups);
    flag("autokick", state.autoKick);
    state.pos = ImVec2(float(number("x", -4000, 16000, int(state.pos.x))), float(number("y", -4000, 16000, int(state.pos.y))));
    state.size = ImVec2(float(number("width", 580, 1100, int(state.size.x))), float(number("height", 450, 800, int(state.size.y))));
}

// Pops up once when a player on the ban list appears, even while the menu is hidden.
class BanAlerts {
public:
    void Update(const View& v, double now) {
        const bool present = v.phase == Phase::Lobby || v.phase == Phase::Loading;
        if (!present) { seen.clear(); toasts.clear(); return; }
        for (size_t i = toasts.size(); i-- > 0;) if (now >= toasts[i].until) toasts.erase(toasts.begin() + i);
        if (!v.playersLive) return;   // No fresh list this frame, so nobody has joined or left.
        std::vector<std::string> here;
        for (int i = 0; i < v.playerCount; ++i) {
            const PlayerRow& player = v.players[i];
            const std::string name(player.name, CodeStart(player.name));
            here.push_back(name);
            if (!player.banReason || Contains(seen, name)) continue;
            seen.push_back(name);
            if (state.banPopups && toasts.size() < 4)
                toasts.push_back({player.name, *player.banReason ? player.banReason : "No reason given", now + kSeconds});
        }
        for (size_t i = seen.size(); i-- > 0;) if (!Contains(here, seen[i])) seen.erase(seen.begin() + i);
    }
    // Banning someone who is already here should not announce them.
    void Skip(const char* name) { const std::string base(name, CodeStart(name)); if (!Contains(seen, base)) seen.push_back(base); }
    bool Active() const { return !toasts.empty(); }
    void Draw(double now, float y) const {
        ImGui::PushFont(state.body);
        for (size_t i = 0; i < toasts.size(); ++i) {
            const Toast& toast = toasts[i];
            const double left = toast.until - now;
            const float alpha = left < .5 ? float(left > 0 ? left / .5 : 0) : 1;
            char id[24]; std::snprintf(id, sizeof(id), "##ban%d", int(i));
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20, 12));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 3));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.13f, .075f, .085f, 1));
            ImGui::PushStyleColor(ImGuiCol_Border, WithAlpha(kBad, .45f));
            ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * .5f, y), ImGuiCond_Always, ImVec2(.5f, 0));
            ImGui::SetNextWindowSize(ImVec2(380, 0));
            ImGui::SetNextWindowBgAlpha(.96f);
            ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize);
            const ImVec2 pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(pos.x, pos.y + 10), ImVec2(pos.x + 4, pos.y + size.y - 10), Color(kBad), 2);
            Muted("On your ban list, in this lobby");
            const char* code = CodeStart(toast.name.c_str());
            ImGui::PushFont(state.title);
            ImGui::TextColored(kBad, "%.*s", int(code - toast.name.c_str()), toast.name.c_str());
            ImGui::PopFont();
            ImGui::TextWrapped("%s", toast.reason.c_str());
            y += size.y + 8;
            ImGui::End();
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar(3);
        }
        ImGui::PopFont();
    }
private:
    static constexpr double kSeconds = 8;
    struct Toast { std::string name, reason; double until; };
    static bool Contains(const std::vector<std::string>& list, const std::string& name) {
        for (const auto& item : list) if (item == name) return true;
        return false;
    }
    std::vector<std::string> seen;
    std::vector<Toast> toasts;
};

inline Actions Draw(const View& v) {
    Actions actions;
    const float header = 52, sidebar = state.compact ? 58.0f : 164.0f;
    const ImGuiCond placement = state.resetPlacement ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    if (state.resetPlacement) { state.pos = kDefaultPos; state.size = kDefaultSize; }
    state.resetPlacement = false;
    ImGui::SetNextWindowPos(OnScreen(state.pos), placement);
    ImGui::SetNextWindowSize(state.size, placement);
    ImGui::SetNextWindowSizeConstraints(ImVec2(580, 450), ImVec2(1100, 800));
    ImGui::SetNextWindowBgAlpha(state.opacity);
    const ImVec4 accent = AccentColor();
    ImGui::PushStyleColor(ImGuiCol_CheckMark, accent);
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, accent);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, accent);
    ImGui::PushStyleColor(ImGuiCol_ResizeGrip, WithAlpha(accent, .20f));
    ImGui::PushStyleColor(ImGuiCol_ResizeGripHovered, WithAlpha(accent, .55f));
    ImGui::PushStyleColor(ImGuiCol_ResizeGripActive, WithAlpha(accent, .80f));
    ImGui::PushFont(state.body);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("SC2 AutoKicker", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    const ImVec2 pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    state.pos = pos; state.size = size;
    auto* d = ImGui::GetWindowDrawList();
    const float rounding = ImGui::GetStyle().WindowRounding;
    d->AddRectFilled(ImVec2(pos.x + 1, pos.y + header), ImVec2(pos.x + sidebar, pos.y + size.y - 1),
                     IM_COL32(0, 0, 0, 55), rounding, ImDrawFlags_RoundCornersBottomLeft);
    d->AddLine(ImVec2(pos.x, pos.y + header), ImVec2(pos.x + size.x, pos.y + header), IM_COL32(255, 255, 255, 20));

    // Header: name, connection state, hide button. Empty space drags the menu.
    const float titleY = pos.y + (header - state.title->FontSize) * .5f;
    d->AddText(state.title, state.title->FontSize, ImVec2(pos.x + 18, titleY), Color(accent), "SC2");
    const float titleWidth = state.title->CalcTextSizeA(state.title->FontSize, 10000, 0, "SC2 ").x;
    d->AddText(state.title, state.title->FontSize, ImVec2(pos.x + 18 + titleWidth, titleY), Color(kText), "Lobby");
    const float lobbyWidth = state.title->CalcTextSizeA(state.title->FontSize, 10000, 0, "Lobby").x;
    d->AddText(ImVec2(pos.x + 18 + titleWidth + lobbyWidth + 12, pos.y + (header - ImGui::GetFontSize()) * .5f + 2),
               Color(kMuted), "made by Stukov");
    static const char* phases[] = {"Waiting for SC2", "In menus", "In lobby", "Loading", "In match", "Match over"};
    const char* connection = phases[int(v.phase)];
    ImVec4 connectionColor = v.phase == Phase::Lobby ? kGood : v.phase == Phase::Unknown ? kMuted : kWarn;
    char alert[48];
    int banned = 0;
    for (int i = 0; i < v.playerCount; ++i) banned += v.players[i].banReason != nullptr;
    if (banned && v.playersLive) {
        std::snprintf(alert, sizeof(alert), "%s, %d on ban list", connection, banned);
        connection = alert; connectionColor = kBad;
    }
    const ImVec2 textSize = ImGui::CalcTextSize(connection);
    const float right = pos.x + size.x - 54, textY = pos.y + (header - textSize.y) * .5f;
    d->AddCircleFilled(ImVec2(right - textSize.x - 12, pos.y + header * .5f), 4, Color(connectionColor), 16);
    d->AddText(ImVec2(right - textSize.x, textY), Color(connection == alert ? kBad : kMuted), connection);
    ImGui::SetCursorPos(ImVec2(size.x - 42, (header - 30) * .5f));
    const ImVec2 closeMin = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("hide", ImVec2(30, 30))) actions.hide = true;
    const bool closeHovered = ImGui::IsItemHovered();
    if (closeHovered) {
        d->AddRectFilled(closeMin, ImVec2(closeMin.x + 30, closeMin.y + 30), IM_COL32(255, 255, 255, 22), 6);
        ImGui::SetTooltip("Hide (Insert brings it back)");
    }
    const ImVec2 cross(closeMin.x + 15, closeMin.y + 15);
    const ImU32 crossColor = Color(closeHovered ? kText : kMuted);
    d->AddLine(ImVec2(cross.x - 5, cross.y - 5), ImVec2(cross.x + 5, cross.y + 5), crossColor, 1.6f);
    d->AddLine(ImVec2(cross.x + 5, cross.y - 5), ImVec2(cross.x - 5, cross.y + 5), crossColor, 1.6f);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 12));
    ImGui::SetCursorPos(ImVec2(0, header));
    ImGui::BeginChild("nav", ImVec2(sidebar, 0), ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 3));
    // Entries shrink a little when a short window would push them into the key hints.
    const int shown = int(Tab::Count);
    const float hints = state.compact ? 12 : ImGui::GetTextLineHeightWithSpacing() * 2 + 18;
    const float fit = (ImGui::GetWindowHeight() - 12 - hints) / float(shown) - 3;
    const float navHeight = float(int(fit < 28 ? 28 : fit > 36 ? 36 : fit));
    for (int i = 0; i < int(Tab::Count); ++i) NavItem(Tab(i), navHeight);
    if (!state.compact) {
        const float line = ImGui::GetTextLineHeightWithSpacing();
        ImGui::SetCursorPos(ImVec2(20, ImGui::GetWindowHeight() - line * 2 - 10));
        ImGui::BeginGroup();
        Muted("Insert"); ImGui::SameLine(62); Muted("Show/hide");
        Muted("End");    ImGui::SameLine(62); Muted("Unload");
        ImGui::EndGroup();
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20, 16));
    ImGui::SetCursorPos(ImVec2(sidebar, header));
    ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    switch (state.tab) {
    case Tab::Bans: BansTab(v); break;
    case Tab::Notes: NotesTab(v); break;
    case Tab::Settings: SettingsTab(actions); break;
    default: LobbyTab(v); break;
    }
    ImGui::EndChild();
    BanEditorPopup(v, actions);
    NotePopup(v, actions);
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleColor(6);
    return actions;
}
}
