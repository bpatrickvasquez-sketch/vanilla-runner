# Vanilla Runner Arcade

Vanilla Runner Arcade is a 15-level 2D platform game built in C++ with SFML. Help Vanilla collect treats, recover a katana, defeat enemies and ghosts, survive the final boss, and reach the exit.

## Features

- 15 progressively harder platforming levels
- Four item pickups per level
- Sword combat after collecting the katana
- Enemies that move along platforms and can be defeated by attacking or stomping
- Double jump and coyote-time movement
- A bonus maze with 12 collectibles, ghost enemies, and potion projectiles
- A final boss fight with an eight-hit health bar
- Scoring, lives, level transitions, and restart controls

## Controls

| Action | Keyboard / Mouse |
| --- | --- |
| Move | `A` / `D` or Left / Right arrows |
| Jump / double jump | `W`, Up arrow, or `Space` |
| Talk to the guide | `E` |
| Attack with the katana | `J` or `X` |
| Aim and throw a potion | Point with the mouse and click, or press `F` |
| Restart after winning or losing | `R` |
| Close the game | Window close button |

## Requirements

- macOS
- CMake 3.16 or newer
- A C++ compiler with C++14 support
- Internet access for the first CMake configure, because SFML 2.6.2 is downloaded with `FetchContent`

SFML is not required as a separate system installation. CMake downloads and builds it locally under `build/_deps/`.

## Build and Run

Run these commands from the project directory:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/VanillaRunner
```

To create a release build:

```bash
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
./build-release/VanillaRunner
```

Run the executable from the project root. The game loads images and fonts using relative paths, so it expects the `assets/` directory to remain next to the source.

## VS Code

This repository includes VS Code CMake and debugger tasks:

1. Open the project folder in VS Code.
2. Run **Tasks: Run Build Task** and choose `CMake: build`.
3. Start the `Debug VanillaRunner` configuration with **Run and Debug**.

## Project Structure

```text
VanillaRunner.cpp  Main game source
CMakeLists.txt     CMake build configuration
assets/            Character, enemy, item, and effect images
.vscode/           VS Code build and debug configuration
build/             Generated build files and fetched SFML sources
```

## Gameplay

- Talk to the guide near the start of the game for hints.
- Touch the sword to unlock the katana.
- Collect all four treats in a level, then reach the exit marker.
- Jump on or attack enemies to remove them and earn points.
- Activate the bonus maze, collect all 12 maze items, and defeat enough ghosts to reach the pipe exit.
- The pipe skips two levels when the bonus maze is completed.
- The final level is a boss fight. Level 15 is won after the boss is defeated.
