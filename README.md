# SC2 AutoKicker

**Made by Stukov**

A small in-game menu for StarCraft II lobbies, made for people who host arcade games such as **Kerrigan Survival 2**. It works for any game's lobby. It shows who is in the lobby, who is still joining, and kicks players on your own ban list when you host.

![Lobby tab](docs/lobby.png)

It only deals with the lobby. It does not read units, resources or the map, does not reveal anything during a match, and does not play for you.

## Features

- **Lobby:** the lobby name, the game, every player, the host, and pending players who are still joining
- **Ban list:** one list for all games. Ban a player in every game, or only in the games you choose. Players are matched by account ID, with a reason for each
- **Auto-kick:** removes players banned in that game from lobbies you host, including while they are still joining
- **Pop-up:** warns you when a banned player joins, even while the menu is hidden
- **Notes:** private notes about players
- **Settings:** transparency, accent color, compact sidebar, pop-ups, auto-kick, menu position

## Before you use it

- **Risk:** this loads a DLL into StarCraft II. Blizzard does not approve third-party programs like this, and using one may break its terms and put your account at risk. Use it at your own risk.
- **SC2 updates:** it finds the lobby in SC2's code by itself, so small game patches should not break it. A bigger patch can. Then the menu says so, or turns off only the part that stopped working. It needs 64-bit SC2.
- **Antivirus:** some security software flags programs that load DLLs into other programs. You can read the code and build it yourself.

## Install

1. Download `SC2AutoKicker.exe` from this repository's **Releases** page.
2. Start StarCraft II.
3. Double-click `SC2AutoKicker.exe`. It loads the menu into SC2 and closes itself.

Do this once each time you start SC2.

| Key | Action |
| --- | --- |
| Insert | Show or hide the menu |
| End | Unload the overlay |

Do not run it together with another overlay that also kicks players.

## How banning works

- Press **Ban** beside a player, or **Add player** on the Ban list tab.
- A new ban covers the game of the lobby you are in. Choose **Every game** to ban the player in all lobbies, or tick more games.
- Click a player on the Ban list tab to see and change every game they are banned in.
- A player who is only banned in other games is not kicked. The Lobby tab still shows where they are banned.
- Games are matched by the name SC2 shows, ignoring upper and lower case. If a game is renamed or has another name in your SC2 language, add that name too.

![A player's banned games](docs/ban-games.png)

- Auto-kick works only when **you are the host**, and only before the match starts. SC2 stops allowing kicks near the end of the countdown.
- A player is kicked only on a certain match: the same account ID, or the exact `Name#123` if the ban has no ID. A plain name is marked in red but never kicked, because names can be shared.

## Your data

Everything stays on your PC in `%LOCALAPPDATA%\SC2AutoKicker`. The program sends nothing over the internet. Its only request goes to SC2's own local address (`127.0.0.1:6119`), to see which screen is showing.

| File | Contents |
| --- | --- |
| `banlist.txt` | Your bans |
| `notes.txt` | Your notes |
| `settings.txt` | Menu settings |
| `overlay.log` | Troubleshooting log, without player names or IDs |
| `SC2AutoKicker.dll` | The menu itself, unpacked by the program |

## Build it yourself

You need Windows, [CMake](https://cmake.org/download/) 3.20 or newer, and Visual Studio 2022 (or its Build Tools) with **Desktop development with C++**. Then run `Build.cmd`, or:

```
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The result is `build\Release\SC2AutoKicker.exe`. That one file is all you need to share.

For how it handles SC2 patches, see [docs/UPDATING.md](docs/UPDATING.md).

## License

[MIT](LICENSE). Dear ImGui and MinHook are included under their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

This is an unofficial fan project. It is not affiliated with or endorsed by Blizzard Entertainment. StarCraft is a trademark of Blizzard Entertainment.
