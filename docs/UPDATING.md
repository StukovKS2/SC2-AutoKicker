# SC2 updates

The overlay has no fixed addresses. When it loads, it searches SC2's code for the patterns in `src/signatures.h` and works out where the lobby is. A patch that only moves things needs no change here.

The patterns were made from SC2 build 98745 and also match build 98310, where the addresses are different.

## What happens when a patch changes more

An address is used only when its patterns match exactly once and agree with each other. Nothing is guessed.

| Not found | Effect |
| --- | --- |
| `Kick`, `OpenState` | Auto-kick is off; the rest works |
| `MemberList`, `MemberListType` | Players come from the lobby slots instead |
| `IdTableType`, `IdMemberType` | IDs show only for players who have fully joined |
| `PresenceStore` | Some pending players have no name |
| `Manager`, `ManagerType`, `StateType` | No lobby name, host, pending status or auto-kick |
| Both the member list and the slots | The menu says this SC2 update is not supported yet |

## Checking a new version

Build the project, start SC2, and run:

```
build\Release\check_signatures.exe
```

It only reads SC2. Every line should show an address. `overlay.log` in `%LOCALAPPDATA%\SC2AutoKicker` lists the same results.

## Fixing a pattern

1. Find the same function in the new version. The comments in `src/lobby_*.h` and `src/presence.h` describe the structures.
2. Copy its bytes into `src/signatures.h`. Put `??` over relative addresses only. Leave structure offsets in, so the pattern fails if the layout changes.
3. Run `check_signatures` again, then test in a private lobby: names, IDs, pending players, host, lobby name, then a kick.

`Kick` is a function in SC2 that the overlay calls. Always keep the whole function in its pattern: calling the wrong address can crash the game.
