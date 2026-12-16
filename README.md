# VI Context Menu (C++ / ImGui)

The same menu as [vi-context-menu](https://github.com/Akrapovic560/vi-context-menu), rewritten in C++ with
[Dear ImGui](https://github.com/ocornut/imgui): hold a key in game, right-click anything, pick an action. For the
single-player game, through ViceHook.

![Settings window](docs/panel.png)
![Context menu](docs/context.png)

## Design

- **Two threads, no waiting.** The interface thread draws at the screen's refresh rate and never calls the game; the
  game's script thread reads the game into a snapshot and runs the actions the interface queued (`src/bridge.*`).
- **A transparent window, no hook on the game's renderer.** Direct3D 11 with a DirectComposition swap chain; the window
  lets every click through (`src/render.cpp`). The game must run in borderless windowed mode.
- **The mouse belongs to the menu while it is open.** Windows hooks and the game's Raw Input reads are held back, and the
  menu keeps a pointer of its own (`src/input.cpp`, `src/rawinput.cpp`).
- **Everything eases.** Toggles, sliders, tabs, rows, cards and messages move towards where they are going, whatever the
  frame rate (`src/widgets.cpp`).

## Status

| Step | | |
| --- | --- | --- |
| 1 | Skeleton: injection, overlay, mouse and keys, widgets, settings window, context card | done, not tested in game |
| 2 | Context menu: aiming at things, actions on characters, vehicles and objects | to do |
| 3 | Settings window wired to the game (switches, sliders), saved settings | to do |
| 4 | ESP and skeletons | to do |
| 5 | Weapons, wardrobe, performance, criminal profile, noclip | to do |

The settings window already shows every option of the Rust version; none acts on the game yet.

## Build

Visual Studio 2022 (MSVC) and CMake:

```
build.bat
```

The injectable menu is `build\vi_context_menu.dll`. It has the same name and the same eject protocol as the Rust
version, so its launcher can inject either one. `build\ui_shot.exe <folder>` draws pictures of the interface without the
game.

## License

MIT, see `LICENSE` and `THIRD-PARTY-NOTICES.md`.
