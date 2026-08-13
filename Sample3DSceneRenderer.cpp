#include "pch.h"
#include "Sample3DSceneRenderer.h"
#include "Common/DirectXHelper.h"

// Forward declaration of the core loader living in EmulatorCore.cpp
extern bool LoadAndStartGame(std::wstring corePath, std::wstring romPath);

using namespace DirectX;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Gaming::Input;

namespace OmniFront
{
    // Global gamepad state exposed to the Libretro core intercept
    GamepadReading g_gamepadState;

    Sample3DSceneRenderer::Sample3DSceneRenderer(const std::shared_ptr<DX::DeviceResources>& deviceResources) :
        m_deviceResources(deviceResources)
    {
        CreateDeviceDependentResources();
        ScanROMsAsync();
    }

    Sample3DSceneRenderer::~Sample3DSceneRenderer()
    {
        ImGui_ImplDX12_Shutdown();
        ImGui::DestroyContext();
    }

    void Sample3DSceneRenderer::PollGamepad()
    {
        auto gamepads = Gamepad::Gamepads();
        if (gamepads.Size() > 0)
        {
            auto gamepad = gamepads.GetAt(0);
            g_gamepadState = gamepad.GetCurrentReading();

            static bool viewPressedLastFrame = false;
            bool viewPressed = (g_gamepadState.Buttons & GamepadButtons::View) == GamepadButtons::View;
            if (viewPressed && !viewPressedLastFrame)
            {
                m_showMenu = !m_showMenu;
            }
            viewPressedLastFrame = viewPressed;

            if (m_showMenu)
            {
                RouteInputToImGui();
            }
        }
    }

    void Sample3DSceneRenderer::RouteInputToImGui()
    {
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_HasGamepad;

        auto btn = [](GamepadButtons target) {
            return (g_gamepadState.Buttons & target) == target;
            };

        io.AddKeyEvent(ImGuiKey_GamepadFaceDown, btn(GamepadButtons::A));
        io.AddKeyEvent(ImGuiKey_GamepadFaceRight, btn(GamepadButtons::B));
        io.AddKeyEvent(ImGuiKey_GamepadFaceLeft, btn(GamepadButtons::X));
        io.AddKeyEvent(ImGuiKey_GamepadFaceUp, btn(GamepadButtons::Y));
        io.AddKeyEvent(ImGuiKey_GamepadDpadDown, btn(GamepadButtons::DPadDown));
        io.AddKeyEvent(ImGuiKey_GamepadDpadUp, btn(GamepadButtons::DPadUp));
        io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, btn(GamepadButtons::DPadLeft));
        io.AddKeyEvent(ImGuiKey_GamepadDpadRight, btn(GamepadButtons::DPadRight));
        io.AddKeyEvent(ImGuiKey_GamepadL1, btn(GamepadButtons::LeftShoulder));
        io.AddKeyEvent(ImGuiKey_GamepadR1, btn(GamepadButtons::RightShoulder));
    }

    winrt::Windows::Foundation::IAsyncAction Sample3DSceneRenderer::ScanROMsAsync()
    {
        m_isScanning = true;
        try
        {
            StorageFolder localFolder = ApplicationData::Current().LocalFolder();
            auto files = co_await localFolder.GetFilesAsync();
            std::vector<GameEntry> discoveredGames;

            for (auto const& file : files)
            {
                std::wstring ext = file.FileType().c_str();
                if (ext == L".iso" || ext == L".bin" || ext == L".cue" || ext == L".chd" || ext == L".m3u" || ext == L".z64" || ext == L".n64")
                {
                    GameEntry entry;
                    entry.DisplayName = winrt::to_string(file.DisplayName());
                    entry.FilePath = file.Path().c_str();
                    discoveredGames.push_back(entry);
                }
            }
            std::lock_guard<std::mutex> lock(m_gamesMutex);
            m_gamesList = std::move(discoveredGames);
        }
        catch (...) {}
        m_isScanning = false;
    }

    void Sample3DSceneRenderer::ApplyXboxTheme()
    {
        ImGuiStyle& style = ImGui::GetStyle();
        ImVec4* colors = style.Colors;

        colors[ImGuiCol_WindowBg] = ImVec4(0.04f, 0.04f, 0.04f, 0.94f);
        colors[ImGuiCol_Border] = ImVec4(0.12f, 0.80f, 0.06f, 0.80f);
        colors[ImGuiCol_FrameBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.54f);
        colors[ImGuiCol_FrameBgHovered] = ImVec4(0.12f, 0.80f, 0.06f, 0.40f);
        colors[ImGuiCol_FrameBgActive] = ImVec4(0.12f, 0.80f, 0.06f, 0.67f);
        colors[ImGuiCol_TitleBg] = ImVec4(0.04f, 0.04f, 0.04f, 1.00f);
        colors[ImGuiCol_TitleBgActive] = ImVec4(0.06f, 0.40f, 0.03f, 1.00f);
        colors[ImGuiCol_Text] = ImVec4(0.90f, 1.00f, 0.90f, 1.00f);
        colors[ImGuiCol_Button] = ImVec4(0.08f, 0.50f, 0.04f, 0.40f);
        colors[ImGuiCol_ButtonHovered] = ImVec4(0.12f, 0.80f, 0.06f, 1.00f);
        colors[ImGuiCol_ButtonActive] = ImVec4(0.06f, 0.40f, 0.03f, 1.00f);
        colors[ImGuiCol_Header] = ImVec4(0.12f, 0.80f, 0.06f, 0.31f);
        colors[ImGuiCol_HeaderHovered] = ImVec4(0.12f, 0.80f, 0.06f, 0.80f);
        colors[ImGuiCol_HeaderActive] = ImVec4(0.12f, 0.80f, 0.06f, 1.00f);

        style.WindowRounding = 0.0f;
        style.FrameRounding = 0.0f;
        style.WindowBorderSize = 2.0f;
    }

    void Sample3DSceneRenderer::CreateDeviceDependentResources()
    {
        auto device = m_deviceResources->GetD3DDevice();

        CD3DX12_DESCRIPTOR_RANGE1 ranges[1];
        ranges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, D3D12_DESCRIPTOR_RANGE_FLAG_DATA_STATIC);
        CD3DX12_ROOT_PARAMETER1 rootParameters[1];
        rootParameters[0].InitAsDescriptorTable(1, &ranges[0], D3D12_SHADER_VISIBILITY_PIXEL);

        D3D12_STATIC_SAMPLER_DESC sampler = {};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
        sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC rootSignatureDesc;
        rootSignatureDesc.Init_1_1(_countof(rootParameters), rootParameters, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        winrt::com_ptr<ID3DBlob> signature;
        winrt::com_ptr<ID3DBlob> error;
        DX::CheckByResult(D3DX12SerializeVersionedRootSignature(&rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_1, signature.put(), error.put()));
        DX::CheckByResult(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(m_rootSignature.put())));

        D3D12_DESCRIPTOR_HEAP_DESC imguiSrvDesc = {};
        imguiSrvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        imguiSrvDesc.NumDescriptors = 1;
        imguiSrvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        DX::CheckByResult(device->CreateDescriptorHeap(&imguiSrvDesc, IID_PPV_ARGS(m_imguiSrvHeap.put())));

        D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
        srvHeapDesc.NumDescriptors = 1;
        srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        DX::CheckByResult(device->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(m_srvHeap.put())));

        VertexPositionUV quadVertices[] = {
            { { -1.0f,  1.0f, 0.0f }, { 0.0f, 0.0f } },
            { {  1.0f,  1.0f, 0.0f }, { 1.0f, 0.0f } },
            { { -1.0f, -1.0f, 0.0f }, { 0.0f, 1.0f } },
            { {  1.0f, -1.0f, 0.0f }, { 1.0f, 1.0f } }
        };

        const UINT vertexBufferSize = sizeof(quadVertices);
        CD3DX12_HEAP_PROPERTIES heapProps(D3D12_HEAP_TYPE_UPLOAD);
        auto vBufferDesc = CD3DX12_RESOURCE_DESC::Buffer(vertexBufferSize);
        DX::CheckByResult(device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &vBufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(m_vertexBuffer.put())));

        UINT8* pVertexDataBegin;
        CD3DX12_RANGE readRange(0, 0);
        DX::CheckByResult(m_vertexBuffer->Map(0, &readRange, reinterpret_cast<void**>(&pVertexDataBegin)));
        memcpy(pVertexDataBegin, quadVertices, sizeof(quadVertices));
        m_vertexBuffer->Unmap(0, nullptr);

        m_vertexBufferView.BufferLocation = m_vertexBuffer->GetGPUVirtualAddress();
        m_vertexBufferView.StrideInBytes = sizeof(VertexPositionUV);
        m_vertexBufferView.SizeInBytes = vertexBufferSize;

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO(); (void)io;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        ApplyXboxTheme();

        ImGui_ImplDX12_InitInfo initInfo = {};
        initInfo.Device = device;
        initInfo.CommandQueue = m_deviceResources->GetCommandQueue();
        initInfo.NumFramesInFlight = 3;
        initInfo.RTVFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
        initInfo.DSVFormat = DXGI_FORMAT_UNKNOWN;
        initInfo.SrvDescriptorHeap = m_imguiSrvHeap.get();
        initInfo.LegacySingleSrvCpuDescriptor = m_imguiSrvHeap->GetCPUDescriptorHandleForHeapStart();
        initInfo.LegacySingleSrvGpuDescriptor = m_imguiSrvHeap->GetGPUDescriptorHandleForHeapStart();
        ImGui_ImplDX12_Init(&initInfo);
    }

    void Sample3DSceneRenderer::UpdateEmulatorFrame(const void* data, UINT width, UINT height, UINT pitch)
    {
        auto device = m_deviceResources->GetD3DDevice();

        if (m_emulatorTexture == nullptr || m_textureWidth != width || m_textureHeight != height)
        {
            m_textureWidth = width;
            m_textureHeight = height;

            D3D12_RESOURCE_DESC textureDesc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_B8G8R8A8_UNORM, width, height);

            CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);
            DX::CheckByResult(device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(m_emulatorTexture.put())));

            D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
            srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            srvDesc.Format = textureDesc.Format;
            srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Texture2D.MipLevels = 1;
            device->CreateShaderResourceView(m_emulatorTexture.get(), &srvDesc, m_srvHeap->GetCPUDescriptorHandleForHeapStart());

            const UINT64 uploadBufferSize = GetRequiredIntermediateSize(m_emulatorTexture.get(), 0, 1);
            CD3DX12_HEAP_PROPERTIES uploadHeap(D3D12_HEAP_TYPE_UPLOAD);
            auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadBufferSize);
            DX::CheckByResult(device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(m_textureUploadHeap.put())));
        }

        if (m_emulatorTexture && m_textureUploadHeap)
        {
            UINT8* pData;
            DX::CheckByResult(m_textureUploadHeap->Map(0, nullptr, reinterpret_cast<void**>(&pData)));
            for (UINT y = 0; y < height; y++)
            {
                memcpy(pData + (y * pitch), static_cast<const UINT8*>(data) + (y * pitch), width * 4);
            }
            m_textureUploadHeap->Unmap(0, nullptr);
            m_frameReady = true;
        }
    }

    void Sample3DSceneRenderer::Update(DX::StepTimer const& timer)
    {
        PollGamepad();

        ImGui_ImplDX12_NewFrame();
        ImGui::NewFrame();

        if (m_showMenu)
        {
            ImGui::SetNextWindowSize(ImVec2(800, 600), ImGuiCond_FirstUseEver);
            ImGui::Begin("OmniFront Memory", &m_showMenu, ImGuiWindowFlags_NoCollapse);

            if (m_isScanning)
            {
                ImGui::Text("Scanning Xbox Local Storage...");
            }
            else
            {
                std::lock_guard<std::mutex> lock(m_gamesMutex);
                if (m_gamesList.empty())
                {
                    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "No compatible ROMs found.");
                    ImGui::Text("Upload .z64, .n64, .bin, or .iso files to LocalState.");
                }
                else
                {
                    for (const auto& game : m_gamesList)
                    {
                        if (ImGui::Button(game.DisplayName.c_str(), ImVec2(-1, 40)))
                        {
                            std::wstring corePath = L"mupen64plus_next_libretro.dll";
                            bool launched = LoadAndStartGame(corePath, game.FilePath);

                            if (launched)
                            {
                                m_showMenu = false;
                            }
                        }
                    }
                }
            }
            ImGui::End();
        }
    }

    void Sample3DSceneRenderer::Render()
    {
        if (!m_commandList) return;

        if (m_frameReady && m_emulatorTexture != nullptr)
        {
            auto barrierCopy = CD3DX12_RESOURCE_BARRIER::Transition(m_emulatorTexture.get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
            m_commandList->ResourceBarrier(1, &barrierCopy);

            CD3DX12_TEXTURE_COPY_LOCATION dst(m_emulatorTexture.get(), 0);
            CD3DX12_TEXTURE_COPY_LOCATION src(m_textureUploadHeap.get());
            m_commandList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

            auto barrierShader = CD3DX12_RESOURCE_BARRIER::Transition(m_emulatorTexture.get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            m_commandList->ResourceBarrier(1, &barrierShader);

            m_frameReady = false;
        }

        m_commandList->SetGraphicsRootSignature(m_rootSignature.get());

        ID3D12DescriptorHeap* ppHeaps[] = { m_srvHeap.get() };
        m_commandList->SetDescriptorHeaps(_countof(ppHeaps), ppHeaps);
        m_commandList->SetGraphicsRootDescriptorTable(0, m_srvHeap->GetGPUDescriptorHandleForHeapStart());

        m_commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        m_commandList->IASetVertexBuffers(0, 1, &m_vertexBufferView);
        m_commandList->DrawInstanced(4, 1, 0, 0);

        ImGui::Render();
        ID3D12DescriptorHeap* imguiHeaps[] = { m_imguiSrvHeap.get() };
        m_commandList->SetDescriptorHeaps(_countof(imguiHeaps), imguiHeaps);
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), m_commandList.get());
    }

    void Sample3DSceneRenderer::CreateWindowSizeDependentResources() {}
    void Sample3DSceneRenderer::SaveState() {}
}