#pragma once
#include <algorithm>
#include <string>
#include <vector>

// Personal ban list: one "name<TAB>reason<TAB>date added<TAB>account ID<TAB>games" line per
// player, UTF-8. Games are separated by "\n" (the two characters); "*" means every game,
// and so does a line without games.
// The account ID ("1-S2-1-1234567") decides when known, so players sharing a name stay apart.
namespace sc2 {

inline std::string FoldName(const std::string& name) {
    std::string folded = name;
    for (char& c : folded) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return folded;
}
// "Name#123" -> "Name". SC2 shows the character code in lobbies but not in matches.
inline std::string BaseName(const std::string& name) {
    const size_t hash = name.rfind('#');
    if (hash == std::string::npos || hash == 0 || hash + 1 == name.size() ||
        name.find_first_not_of("0123456789", hash + 1) != std::string::npos) return name;
    return name.substr(0, hash);
}
inline std::string CleanField(const std::string& text) {
    std::string clean;
    for (char c : text) clean += static_cast<unsigned char>(c) < 32 ? ' ' : c;
    const size_t first = clean.find_first_not_of(' ');
    return first == std::string::npos ? std::string() : clean.substr(first, clean.find_last_not_of(' ') - first + 1);
}

inline bool SameGame(const std::string& a, const std::string& b) { return FoldName(CleanField(a)) == FoldName(CleanField(b)); }
inline bool HasGame(const std::vector<std::string>& games, const std::string& game) {
    for (const auto& item : games) if (SameGame(item, game)) return true;
    return false;
}
struct BanEntry {
    std::string name, reason, added, id;
    bool everywhere = true;             // Banned in every game. The chosen games are kept but do not matter then.
    std::vector<std::string> games = {};
    // An unknown game (empty) only counts for bans in every game.
    bool AppliesTo(const std::string& game) const { return everywhere || (!CleanField(game).empty() && HasGame(games, game)); }
};

// Returns the account ID in normal form, or empty when the text is not one.
inline std::string CleanId(const std::string& text) {
    std::string id = CleanField(text);
    for (char& c : id) if (c == 's') c = 'S';
    int part = 0; size_t digits = 0;
    for (size_t i = 0; i < id.size(); ++i) {
        if (id[i] >= '0' && id[i] <= '9' && part != 1) { if (++digits > (part == 3 ? 10u : 2u)) return ""; }
        else if (part == 1 && !id.compare(i, 2, "S2")) { ++i; digits = 1; }
        else if (id[i] == '-' && digits && part < 3) { ++part; digits = 0; }
        else return "";
    }
    return part == 3 && digits ? id : "";
}

// Notes can have several lines; the file keeps one entry per line.
inline std::string EncodeNote(const std::string& text) {
    std::string line;
    for (char c : text) {
        if (c == '\\') line += "\\\\";
        else if (c == '\n') line += "\\n";
        else if (c != '\r') line += c;
    }
    return line;
}
inline std::string DecodeNote(const std::string& line) {
    std::string text;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] != '\\' || i + 1 == line.size()) { text += line[i]; continue; }
        ++i;
        text += line[i] == 'n' ? '\n' : line[i];
    }
    return text;
}

// Players with a line of text each. Also used, separately, for player notes.
class BanList {
public:
    const std::vector<BanEntry>& Entries() const { return entries; }
    // sharedName: someone else present has this name too, so a name without a code proves nothing.
    const BanEntry* Find(const std::string& name, const std::string& id = "", bool sharedName = false) const {
        if (!id.empty()) for (const auto& entry : entries) if (entry.id == id) return &entry;
        const std::string key = FoldName(name);
        if (key.empty()) return nullptr;
        const auto other = [&](const BanEntry& entry) { return !id.empty() && !entry.id.empty(); };   // Different accounts.
        for (const auto& entry : entries) if (!other(entry) && FoldName(entry.name) == key) {
            if (sharedName && BaseName(key) == key && !entry.id.empty()) continue;
            return &entry;
        }
        // Without a code on one side, compare names alone. Two different codes never match.
        const std::string base = BaseName(key);
        for (const auto& entry : entries) {
            const std::string saved = FoldName(entry.name);
            if (saved.empty() || other(entry) || BaseName(saved) != base) continue;
            if (saved == base ? entry.id.empty() || key == base : key == base && !sharedName) return &entry;
        }
        return nullptr;
    }
    // Adds a player, or updates the reason and games and keeps the original date. Needs a name
    // or an ID, and at least one game unless the ban is for every game.
    bool Set(const std::string& rawName, const std::string& reason, const std::string& date, const std::string& rawId = "",
             bool everywhere = true, const std::vector<std::string>& rawGames = {}) {
        std::vector<std::string> games;
        for (const auto& game : rawGames) if (!CleanField(game).empty() && !HasGame(games, game)) games.push_back(CleanField(game));
        if (!everywhere && games.empty()) return false;
        std::string name = CleanField(rawName), id = CleanId(rawId);
        if (id.empty() && !(id = CleanId(name)).empty()) name.clear();   // An ID typed as the name.
        if (name.empty() && id.empty()) return false;
        if (auto* found = const_cast<BanEntry*>(Find(name, id))) {
            found->reason = CleanField(reason);
            found->everywhere = everywhere; found->games = games;
            if (!name.empty() && (BaseName(found->name) == found->name || (!id.empty() && found->id == id))) found->name = name;   // Learn the code.
            if (found->id.empty()) found->id = id;
            return true;
        }
        entries.push_back({name, CleanField(reason), date, id, everywhere, games});
        std::sort(entries.begin(), entries.end(), [](const BanEntry& a, const BanEntry& b) {
            return FoldName(a.name) < FoldName(b.name);
        });
        return true;
    }
    // Fills in a listed player's ID, or their current name when the ID matches. True when something changed.
    bool Learn(const std::string& name, const std::string& id) {
        if (name.empty() || id.empty() || BaseName(name) == name) return false;
        for (auto& entry : entries) if (entry.id == id) {
            if (entry.name == name) return false;
            entry.name = name; return true;
        }
        for (auto& entry : entries) if (entry.id.empty() && FoldName(entry.name) == FoldName(name)) { entry.id = id; return true; }
        return false;
    }
    bool Remove(const std::string& name, const std::string& id = "") {
        const BanEntry* found = Find(name, id);
        if (!found) return false;
        entries.erase(entries.begin() + (found - entries.data()));
        return true;
    }
    std::string Serialize(const char* title = "ban list: name, reason") const {
        std::string text = std::string("# SC2 ") + title + ", date added, account ID, games (tab separated)\r\n";
        for (const auto& entry : entries) text += entry.name + "\t" + entry.reason + "\t" + entry.added + "\t" + entry.id + Games(entry) + "\r\n";
        return text;
    }
    void Parse(std::string text) {
        entries.clear();
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
        for (size_t at = 0; at < text.size();) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            if (line.empty() || line[0] == '#') continue;
            std::string fields[5];
            size_t from = 0;
            for (auto& field : fields) {
                const size_t tab = line.find('\t', from);
                field = line.substr(from, tab == std::string::npos ? tab : tab - from);
                if (tab == std::string::npos) break;
                from = tab + 1;
            }
            bool everywhere = CleanField(fields[4]).empty();
            std::vector<std::string> games;
            const std::string list = DecodeNote(CleanField(fields[4]));
            for (size_t start = 0; start < list.size();) {
                size_t stop = list.find('\n', start);
                if (stop == std::string::npos) stop = list.size();
                const std::string game = list.substr(start, stop - start);
                if (game == "*") everywhere = true; else games.push_back(game);
                start = stop + 1;
            }
            Set(fields[0], fields[1], CleanField(fields[2]), fields[3], everywhere, games);
        }
    }
private:
    static std::string Games(const BanEntry& entry) {
        if (entry.everywhere && entry.games.empty()) return "";
        std::string list = entry.everywhere ? "*" : "";
        for (const auto& game : entry.games) list += (list.empty() ? "" : "\n") + game;
        return "\t" + EncodeNote(list);
    }
    std::vector<BanEntry> entries;
};
}
