#pragma once

#include <winrt/Windows.Gaming.Input.h>
#include <string>

// Shared read/write gamepad snapshot consumed by core_input_state_callback inside
// EmulatorCore.cpp. Whoever owns the real input poll (Sample3DSceneRenderer::PollGamepad)
// is responsible for assigning this every frame.
extern winrt::Windows::Gaming::Input::GamepadReading g_gamepadState;

// Loads a libretro core from corePath and boots romPath through retro_load_game.
bool LoadAndStartGame(std::wstring corePath, std::wstring romPath);

// Unloads whatever core LoadAndStartGame currently has loaded.
void UnloadGame();

// True if a core is currently loaded and holding a game.
bool IsGameLoaded();
