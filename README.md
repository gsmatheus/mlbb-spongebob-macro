# MLBB Minigame Macro — SpongeBob Event (Windows)

Simple automation for the Mobile Legends: Bang Bang minigame (SpongeBob event). Reads `macro_config.json` and runs key sequences by groups (e.g., Sandwich, Pizza) to ease gameplay on emulators (Bluestacks/Nox).

## Interface
![Macro UI](Screenshot_1.png)

## Build (MSYS2 MinGW64)
- Install packages:
  ```
  pacman -S mingw-w64-x86_64-qt6-base mingw-w64-x86_64-qt6-tools mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja
  ```
- In the “MSYS2 MinGW 64-bit” shell:
  ```
  cmake -S . -B build -G "Ninja"
  cmake --build build
  ```
- Binary: `build/bang_macros_cpp.exe`

Note: the project is configured to locate Qt6 at `C:\msys64\mingw64\lib\cmake\Qt6`.

## Usage
- Open `bang_macros_cpp.exe`.
- The app loads `macro_config.json` (UTF-8). Edit groups, hotkeys, and delays.
- Activate/Deactivate:
  - Buttons “Activate macros” / “Deactivate macros”
  - Quick toggle: right mouse button
  - Pause: hold left mouse button
- Execution:
  - Per-group hotkeys (e.g., `f3`, `f4`, `f5`, `alt`)
  - Global hotkey to run selected groups (set in the app)
- Save settings via “Save configurations”.

## Tip
- Keep the emulator window focused on the minigame and align key mapping with the game.
