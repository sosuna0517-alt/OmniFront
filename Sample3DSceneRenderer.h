#pragma once

#include "Common/DeviceResources.h"
#include "Common/StepTimer.h"
#include "ShaderStructures.h"
#include <winrt/base.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.Web.Http.h>
#include "d3dx12.h"

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx12.h"

#include <memory>
#include <vector>
#include <string>
#include <mutex>
#include <chrono>

namespace OmniFront
{
    struct GameEntry
    {
        std::string DisplayName;
        std::wstring FilePath;
    };

    class Sample3DSceneRenderer
    {
    public:
        Sample3DSceneRenderer(const std::shared_ptr<DX::DeviceResources>& deviceResources);
        ~Sample3DSceneRenderer();

        void CreateDeviceDependentResources();
        void CreateWindowSizeDependentResources();
        void Update(DX::StepTimer const& timer);
        void Render();
        void SaveState();
        void ApplyXboxTheme();

        void UpdateEmulatorFrame(const void* data, UINT width, UINT height, UINT pitch);
        winrt::Windows::Foundation::IAsyncAction ScanROMsAsync();
        winrt::Windows::Foundation::IAsyncAction UpdateCoresAsync();
        winrt::Windows::Foundation::IAsyncAction ScanSSDAsync();
        winrt::Windows::Foundation::IAsyncAction PickSSDFolderAsync();
        void TriggerROMScan();

        // Core Loading (delegates to EmulatorCore.cpp's LoadAndStartGame/UnloadGame)
        void UnloadCore();
        bool BootGame(const std::wstring& romPath, const std::wstring& coreDllName, const std::string& displayLabel);
        winrt::Windows::Foundation::IAsyncAction RescanCoreFolder();

        // Input Management
        void PollGamepad();
        void RouteInputToImGui();

        // Animated dashboard background (green bio-plasma + glowing orb)
        void CreateBackgroundPipeline();
        void RenderBackground(ID3D12GraphicsCommandList* commandList);

        // Direct Gamepad Navigation State
        bool m_gamepadNavUp = false;
        bool m_gamepadNavDown = false;
        bool m_gamepadNavLeft = false;
        bool m_gamepadNavRight = false;
        bool m_gamepadNavLB = false;
        bool m_gamepadNavRB = false;
        bool m_gamepadNavA = false;
        bool m_gamepadNavB = false;
        bool m_gamepadNavX = false;
        bool m_gamepadNavY = false;
        bool m_gamepadConnected = false;

        // Dual Panel Focus Management (0 = Left Main Menu, 1 = Right Content Panel)
        int m_activePanel = 0;
        int m_rightContentSelection = 0;

        // LB/RB cycle the console-category tab bar (PlayStation/Nintendo/Sega/etc.),
        // matching RetroArch's shoulder-button category switching.
        int m_consoleTabIndex = 0;

        // External SSD / Storage State
        bool m_isSSDConnected = false;
        bool m_isScanningSSD = false;
        std::string m_ssdDriveName = "NO EXTERNAL SSD DETECTED";
        std::string m_ssdStatus = "Ready to Scan External USB SSD Drives";
        std::vector<GameEntry> m_ssdGamesList;

        // On-screen input feedback (visible without a debugger attached, e.g. Xbox Dev Mode)
        std::string m_lastButtonPressed = "NONE";
        int m_buttonPressCount = 0;

        // Now-Playing state (the actual loaded core module handle lives in EmulatorCore.cpp
        // as g_coreModule, since EmulatorCore.cpp owns loading/unloading it)
        std::string m_loadedCoreName = "NONE";
        std::string m_nowPlayingStatus = "NO GAME LOADED";
        std::vector<std::string> m_detectedCoreFiles;

    private:
        std::shared_ptr<DX::DeviceResources> m_deviceResources;

        winrt::com_ptr<ID3D12RootSignature>     m_rootSignature;
        winrt::com_ptr<ID3D12PipelineState>     m_pipelineState;
        winrt::com_ptr<ID3D12GraphicsCommandList> m_commandList;
        
        winrt::com_ptr<ID3D12Resource>          m_vertexBuffer;
        D3D12_VERTEX_BUFFER_VIEW                m_vertexBufferView;

        winrt::com_ptr<ID3D12DescriptorHeap>    m_srvHeap;
        winrt::com_ptr<ID3D12DescriptorHeap>    m_imguiSrvHeap;
        winrt::com_ptr<ID3D12Resource>          m_emulatorTexture;
        winrt::com_ptr<ID3D12Resource>          m_textureUploadHeap;
        
        UINT m_textureWidth = 0;
        UINT m_textureHeight = 0;
        bool m_frameReady = false;
        bool m_showMenu = true;

        // Core Auto-Updater State
        bool m_isUpdatingCores = false;
        float m_updateProgress = 0.0f;
        std::string m_updateStatus = "Idle";

        std::vector<GameEntry> m_gamesList;
        std::mutex m_gamesMutex;
        bool m_isScanning = false;

        // Animated background resources
        winrt::com_ptr<ID3D12RootSignature> m_bgRootSignature;
        winrt::com_ptr<ID3D12PipelineState> m_bgPipelineState;
        std::chrono::steady_clock::time_point m_bgStartTime;
    };
}
