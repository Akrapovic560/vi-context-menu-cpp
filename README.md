# VI Context Menu (C++ / ImGui)

An injectable menu for the offline single player of GTA VI, written in C++ with Dear ImGui. Hold **Ctrl** and
**right-click** anything for a context menu; press **F2** for the settings window; type anywhere in it to search
every feature.

![Settings window](docs/panel.png)
![Context menu](docs/context.png)
![ESP, radar, speedometer, compass](docs/overlay.png)
![Garage](docs/garage.png)
![Arsenal](docs/arsenal.png)
![Wardrobe](docs/character.png)
![Chaos](docs/chaos.png)

## What it does

- **Context menu** on characters, vehicles, objects, the ground and yourself: behaviour, health, appearance, doors,
  engine, physics, explosions, teleports, weather and time, and a card with the details of what you aim at.
- **Player**: god mode, never fall, invisible, fast run, opacity, noclip, never wanted, police blind, infinite magazine.
- **Vehicle**: tough vehicle and tyres, repair by itself, boost, repair, flip, wash, engine, lights, doors.
- **Arsenal**: every weapon of the game, three loadouts, refill and drop; shots that explode, kill, never miss (aimbot), fire at full rate, damage x2 to x10, or are cars.
- **Character**: the wardrobe of Jason and Lucia, about 6 000 pieces (clothes, hair, beards, makeup, tattoos, piercings), what they own shown first; take off jackets and accessories.
- **Chaos**: magnet, tornado, moon cars, traffic mayhem; hands up, flee, attack, follow, heal or blow up everyone around; rain of cars, fireworks, launch everything.
- **Tricks**: nitro (N), car jump (J), super jump (J), instant stop (X), explosive trail, endless stamina, quick health regeneration, cash into the wallet.
- **Garage**: every vehicle, searchable, by category; spawn in front of you and get in.
- **World**: traffic, crowd, panic, hour and weather, game speed, gravity, wind.
- **Visuals**: ESP (boxes, skeletons, health, vehicles with name and price), a rotating radar, speedometer, compass,
  coordinates, frame rate, crosshair.
- **Nearby**: the characters and vehicles around you, with Go / Bring / Heal / Kill / Revive / Drive / Delete.
- **Teleport**: waypoint, back, jumps, three saved places.
- **Search**: one field that finds any switch, slider or button on any page.
- Settings are saved to `%APPDATA%\vi_context_menu\settings_cpp.txt`.

## Launcher and releases

`VIContextMenuLauncher.exe` is the only program to start. It finds the game, injects the menu once ViceHook is loaded
(or when you click Inject), ejects it, and installs or updates it from the latest GitHub release of this repository.
A release holds `vi_context_menu.dll`, `VIContextMenuLauncher.exe` and `SHA256SUMS`; every downloaded file is checked
against the sums before it replaces the old one. `release.ps1 <version>` builds and prepares those files in `release\`.

## Design

Three threads and one bridge: the **script thread** (the game's; the only one that calls game functions), the
**interface thread** (its own transparent Direct3D 11 window over the game; draws with ImGui, never touches the game)
and the **input hooks**. The two sides meet in `bridge`: a snapshot of the game for the interface, a queue of actions
for the script thread. While a menu is open the mouse is held back from the game by the low-level hooks and by the
game window's own message procedure (the game's `WM_INPUT` is dropped), and the menu drives a cursor of its own.

## Build

Visual Studio 2022 (MSVC) and CMake:

```
build.bat                      # everything
build.bat vi_context_menu      # only the DLL
build\ui_shot.exe shots        # pictures of the interface, without the game
```

## Notes

Offline single player only. The identifiers of the game's functions come from Kerosene (MIT); see
`THIRD-PARTY-NOTICES.md`. Fonts: Inter (SIL OFL). MIT license.
