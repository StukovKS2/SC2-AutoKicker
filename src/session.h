#pragma once
#include <cstdint>
#include <string>

// Which screen SC2 is showing.
namespace sc2ui {
enum class Phase { Unknown, Menu, Lobby, Loading, InGame, Score, Count };

// Works it out from the text of SC2's local /ui response, for example
// {"activeScreens":["ScreenBattleLobby/ScreenBattleLobby"]}. No screens means a match.
inline Phase ClassifyScreens(const std::string& json) {
    size_t at = json.find("\"activeScreens\"");
    if (at == std::string::npos || (at = json.find('[', at)) == std::string::npos) return Phase::Unknown;
    const size_t end = json.find(']', at);
    if (end == std::string::npos) return Phase::Unknown;
    bool any = false, lobby = false, loading = false, score = false;
    while ((at = json.find('"', at)) != std::string::npos && at < end) {
        const size_t close = json.find('"', at + 1);
        if (close == std::string::npos || close > end) return Phase::Unknown;
        std::string name = json.substr(at + 1, close - at - 1);
        name = name.substr(0, name.find_first_of("/\\"));
        at = close + 1;
        any = true;
        loading |= name == "ScreenLoading";
        lobby |= name == "ScreenBattleLobby" || name == "ScreenLobby" || name == "ScreenNetworkLobby";
        score |= name.compare(0, 11, "ScreenScore") == 0;
    }
    return !any ? Phase::InGame : loading ? Phase::Loading : lobby ? Phase::Lobby : score ? Phase::Score : Phase::Menu;
}
}
