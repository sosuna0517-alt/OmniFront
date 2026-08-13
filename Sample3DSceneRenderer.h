#pragma once

#include "Common/DeviceResources.h"
#include "Common/StepTimer.h"
#include "ShaderStructures.h"
#include <winrt/base.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include "d3dx12.h"

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx12.h"

#include <memory>
#include <vector>
#include <string>
#include <mutex>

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

        // Input Management
        void PollGamepad();
        void RouteInputToImGui();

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

        std::vector<GameEntry> m_gamesList;
        std::mutex m_gamesMutex;
        bool m_isScanning = false;
    };
}
