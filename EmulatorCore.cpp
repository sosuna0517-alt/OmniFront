#include "pch.h"
#include <windows.h>
#include "libretro.h"
#include "EmulatorCore.h"
#include <winrt/Windows.Gaming.Input.h>
#include <string>

using namespace winrt::Windows::Gaming::Input;

GamepadReading g_gamepadState;

// Holds the currently loaded core module handle
static HMODULE g_coreModule = nullptr;

typedef void (*retro_init_t)(void);
typedef void (*retro_deinit_t)(void);
typedef unsigned (*retro_api_version_t)(void);
typedef void (*retro_set_environment_t)(retro_environment_t);
typedef void (*retro_set_video_refresh_t)(retro_video_refresh_t);
typedef void (*retro_set_audio_sample_t)(retro_audio_sample_t);
typedef void (*retro_set_audio_sample_batch_t)(retro_audio_sample_batch_t);
typedef void (*retro_set_input_poll_t)(retro_input_poll_t);
typedef void (*retro_set_input_state_t)(retro_input_state_t);
typedef bool (*retro_load_game_t)(const struct retro_game_info*);
typedef void (*retro_unload_game_t)(void);
typedef void (*retro_run_t)(void);
typedef void (*retro_get_system_av_info_t)(struct retro_system_av_info*);

retro_init_t retro_init_fn = nullptr;
retro_deinit_t retro_deinit_fn = nullptr;
retro_api_version_t retro_api_version_fn = nullptr;
retro_set_environment_t retro_set_environment_fn = nullptr;
retro_set_video_refresh_t retro_set_video_refresh_fn = nullptr;
retro_set_audio_sample_t retro_set_audio_sample_fn = nullptr;
retro_set_audio_sample_batch_t retro_set_audio_sample_batch_fn = nullptr;
retro_set_input_poll_t retro_set_input_poll_fn = nullptr;
retro_set_input_state_t retro_set_input_state_fn = nullptr;
retro_load_game_t retro_load_game_fn = nullptr;
retro_unload_game_t retro_unload_game_fn = nullptr;
retro_run_t retro_run_fn = nullptr;
retro_get_system_av_info_t retro_get_system_av_info_fn = nullptr;

bool core_environment_callback(unsigned cmd, void* data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        return true;
    }
    case RETRO_ENVIRONMENT_SET_HW_RENDER: {
        auto* hw_render = static_cast<retro_hw_render_callback*>(data);
        if (hw_render->context_type == RETRO_HW_CONTEXT_D3D12) {
            return true;
        }
        return false;
    }
    default:
        return false;
    }
}

void core_video_refresh_callback(const void* data, unsigned width, unsigned height, size_t pitch) {}
void core_audio_sample_callback(int16_t left, int16_t right) {}
void core_input_poll_callback() {}

size_t core_audio_sample_batch_callback(const int16_t* /*data*/, size_t frames) {
    return frames;
}

int16_t core_input_state_callback(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port != 0) return 0;
    auto btn = [](GamepadButtons target) {
        return (g_gamepadState.Buttons & target) == target ? 1 : 0;
    };

    if (device == RETRO_DEVICE_JOYPAD) {
        switch (id) {
        case RETRO_DEVICE_ID_JOYPAD_B:      return btn(GamepadButtons::A);
        case RETRO_DEVICE_ID_JOYPAD_A:      return btn(GamepadButtons::B);
        case RETRO_DEVICE_ID_JOYPAD_Y:      return btn(GamepadButtons::X);
        case RETRO_DEVICE_ID_JOYPAD_X:      return btn(GamepadButtons::Y);
        case RETRO_DEVICE_ID_JOYPAD_UP:     return btn(GamepadButtons::DPadUp);
        case RETRO_DEVICE_ID_JOYPAD_DOWN:   return btn(GamepadButtons::DPadDown);
        case RETRO_DEVICE_ID_JOYPAD_LEFT:   return btn(GamepadButtons::DPadLeft);
        case RETRO_DEVICE_ID_JOYPAD_RIGHT:  return btn(GamepadButtons::DPadRight);
        case RETRO_DEVICE_ID_JOYPAD_START:  return btn(GamepadButtons::Menu);
        case RETRO_DEVICE_ID_JOYPAD_SELECT: return btn(GamepadButtons::View);
        case RETRO_DEVICE_ID_JOYPAD_L:      return btn(GamepadButtons::LeftShoulder);
        case RETRO_DEVICE_ID_JOYPAD_R:      return btn(GamepadButtons::RightShoulder);
        }
    }
    return 0;
}

bool LoadAndStartGame(std::wstring corePath, std::wstring romPath) {
    if (g_coreModule) {
        UnloadGame();
    }

    HMODULE coreModule = LoadPackagedLibrary(corePath.c_str(), 0);
    if (!coreModule) {
        coreModule = LoadLibraryExW(corePath.c_str(), nullptr, 0);
    }
    if (!coreModule) return false;

    retro_init_fn = (retro_init_t)GetProcAddress(coreModule, "retro_init");
    retro_deinit_fn = (retro_deinit_t)GetProcAddress(coreModule, "retro_deinit");
    retro_api_version_fn = (retro_api_version_t)GetProcAddress(coreModule, "retro_api_version");
    retro_set_environment_fn = (retro_set_environment_t)GetProcAddress(coreModule, "retro_set_environment");
    retro_set_video_refresh_fn = (retro_set_video_refresh_t)GetProcAddress(coreModule, "retro_set_video_refresh");
    retro_set_audio_sample_fn = (retro_set_audio_sample_t)GetProcAddress(coreModule, "retro_set_audio_sample");
    retro_set_audio_sample_batch_fn = (retro_set_audio_sample_batch_t)GetProcAddress(coreModule, "retro_set_audio_sample_batch");
    retro_set_input_poll_fn = (retro_set_input_poll_t)GetProcAddress(coreModule, "retro_set_input_poll");
    retro_set_input_state_fn = (retro_set_input_state_t)GetProcAddress(coreModule, "retro_set_input_state");
    retro_load_game_fn = (retro_load_game_t)GetProcAddress(coreModule, "retro_load_game");
    retro_unload_game_fn = (retro_unload_game_t)GetProcAddress(coreModule, "retro_unload_game");
    retro_run_fn = (retro_run_t)GetProcAddress(coreModule, "retro_run");
    retro_get_system_av_info_fn = (retro_get_system_av_info_t)GetProcAddress(coreModule, "retro_get_system_av_info");

    if (!retro_init_fn || !retro_load_game_fn) {
        FreeLibrary(coreModule);
        return false;
    }

    retro_set_environment_fn(core_environment_callback);
    retro_init_fn();

    retro_set_video_refresh_fn(core_video_refresh_callback);
    retro_set_audio_sample_fn(core_audio_sample_callback);
    if (retro_set_audio_sample_batch_fn) {
        retro_set_audio_sample_batch_fn(core_audio_sample_batch_callback);
    }
    retro_set_input_poll_fn(core_input_poll_callback);
    retro_set_input_state_fn(core_input_state_callback);

    std::string utf8Path = winrt::to_string(romPath);

    struct retro_game_info gameInfo = {};
    gameInfo.path = utf8Path.c_str();
    gameInfo.data = nullptr;
    gameInfo.size = 0;

    if (!retro_load_game_fn(&gameInfo)) {
        if (retro_deinit_fn) retro_deinit_fn();
        FreeLibrary(coreModule);
        return false;
    }

    struct retro_system_av_info avInfo = {};
    if (retro_get_system_av_info_fn) {
        retro_get_system_av_info_fn(&avInfo);
    }

    g_coreModule = coreModule;
    return true;
}

void UnloadGame() {
    if (!g_coreModule) return;

    if (retro_unload_game_fn) retro_unload_game_fn();
    if (retro_deinit_fn) retro_deinit_fn();
    FreeLibrary(g_coreModule);

    g_coreModule = nullptr;
    retro_init_fn = nullptr;
    retro_deinit_fn = nullptr;
    retro_api_version_fn = nullptr;
    retro_set_environment_fn = nullptr;
    retro_set_video_refresh_fn = nullptr;
    retro_set_audio_sample_fn = nullptr;
    retro_set_audio_sample_batch_fn = nullptr;
    retro_set_input_poll_fn = nullptr;
    retro_set_input_state_fn = nullptr;
    retro_load_game_fn = nullptr;
    retro_unload_game_fn = nullptr;
    retro_run_fn = nullptr;
    retro_get_system_av_info_fn = nullptr;
}

bool IsGameLoaded() {
    return g_coreModule != nullptr;
}