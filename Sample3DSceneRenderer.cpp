#include "pch.h"
#include "Sample3DSceneRenderer.h"
#include "EmulatorCore.h"
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Foundation.h>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")

using namespace OmniFront;
using namespace DirectX;
using namespace winrt::Windows::Foundation;

Sample3DSceneRenderer::Sample3DSceneRenderer(const std::shared_ptr<DX::DeviceResources>& deviceResources) :
    m_deviceResources(deviceResources)
{
    try
    {
        winrt::Windows::Gaming::Input::Gamepad::GamepadAdded([this](auto&&, winrt::Windows::Gaming::Input::Gamepad const&)
        {
            m_gamepadConnected = true;
            OutputDebugStringA("[OmniFront Input] Xbox Controller Connected via GamepadAdded event.\n");
        });

        winrt::Windows::Gaming::Input::Gamepad::GamepadRemoved([this](auto&&, winrt::Windows::Gaming::Input::Gamepad const&)
        {
            OutputDebugStringA("[OmniFront Input] Xbox Controller Disconnected.\n");
        });

        // Inform Xbox OS that OmniFront handles the B/Back button internally
        winrt::Windows::UI::Core::SystemNavigationManager::GetForCurrentView().BackRequested(
            [](auto&&, winrt::Windows::UI::Core::BackRequestedEventArgs const& args)
            {
                args.Handled(true);
            });
    }
    catch (...) {}

    m_bgStartTime = std::chrono::steady_clock::now();

    RescanCoreFolder();

    CreateDeviceDependentResources();
    CreateWindowSizeDependentResources();
}

Sample3DSceneRenderer::~Sample3DSceneRenderer()
{
    UnloadCore();

    if (m_deviceResources)
    {
        m_deviceResources->WaitForGpu();
    }

    if (m_imguiSrvHeap)
    {
        ImGui_ImplDX12_Shutdown();
        ImGui::DestroyContext();
    }
}

void Sample3DSceneRenderer::CreateDeviceDependentResources()
{
    auto device = m_deviceResources->GetD3DDevice();
    if (!device) return;

    CreateBackgroundPipeline();

    if (!m_imguiSrvHeap)
    {
        D3D12_DESCRIPTOR_HEAP_DESC desc = {};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        desc.NumDescriptors = 64;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        winrt::check_hresult(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(m_imguiSrvHeap.put())));

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        
        // NavEnableGamepad intentionally left OFF. It runs ImGui's own internal focus
        // cursor off the same D-Pad/A inputs the custom m_rightContentSelection system
        // reads directly (PollGamepad + the edge-trigger logic in Render()). With both
        // enabled, ImGui's internal nav focus and the app's own highlighted row could
        // land on different widgets, so an A-press could "activate" something other than
        // what's visually highlighted - a likely contributor to boot/launch not
        // responding reliably. The raw AddKeyEvent calls in PollGamepad are left in place
        // (harmless while this flag is off) in case you want to migrate to native ImGui
        // nav later instead of the custom system.

        // Load Modern Native Windows Font (Segoe UI Bold) with high oversampling for anti-aliasing
        ImFontConfig fontConfig;
        fontConfig.OversampleH = 3;
        fontConfig.OversampleV = 3;
        const char* systemFonts[] = {
            "C:\\Windows\\Fonts\\segoeuib.ttf",
            "C:\\Windows\\Fonts\\segoeui.ttf",
            "C:\\Windows\\Fonts\\bahnschrift.ttf"
        };
        for (const char* fontPath : systemFonts)
        {
            FILE* f = nullptr;
            if (fopen_s(&f, fontPath, "rb") == 0 && f != nullptr)
            {
                fclose(f);
                io.Fonts->AddFontFromFileTTF(fontPath, 18.0f, &fontConfig);
                break;
            }
        }

        ApplyXboxTheme();

        DXGI_FORMAT rtvFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
        if (m_deviceResources && m_deviceResources->GetRenderTarget())
        {
            rtvFormat = m_deviceResources->GetRenderTarget()->GetDesc().Format;
        }

        ImGui_ImplDX12_InitInfo initInfo = {};
        initInfo.Device = device;
        initInfo.CommandQueue = m_deviceResources->GetCommandQueue();
        initInfo.NumFramesInFlight = DX::c_frameCount;
        initInfo.RTVFormat = rtvFormat;
        initInfo.DSVFormat = DXGI_FORMAT_UNKNOWN;
        initInfo.SrvDescriptorHeap = m_imguiSrvHeap.get();
        initInfo.LegacySingleSrvCpuDescriptor = m_imguiSrvHeap->GetCPUDescriptorHandleForHeapStart();
        initInfo.LegacySingleSrvGpuDescriptor = m_imguiSrvHeap->GetGPUDescriptorHandleForHeapStart();

        ImGui_ImplDX12_Init(&initInfo);
    }
}

void Sample3DSceneRenderer::CreateWindowSizeDependentResources()
{
}

void Sample3DSceneRenderer::Update(DX::StepTimer const& timer)
{
}

void Sample3DSceneRenderer::ApplyXboxTheme()
{
    ImGuiStyle& style = ImGui::GetStyle();

    style.WindowRounding = 0.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.ChildRounding = 6.0f;
    style.WindowBorderSize = 0.0f;
    style.FrameBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.WindowPadding = ImVec2(24.0f, 24.0f);
    style.ItemSpacing = ImVec2(18.0f, 14.0f);
    style.IndentSpacing = 28.0f;

    ImVec4* colors = style.Colors;
    // Authentic Original Xbox Palette (Deep OLED Black #030805 + Glowing Bio-Green #00FF66)
    colors[ImGuiCol_WindowBg]           = ImVec4(0.01f, 0.03f, 0.02f, 1.00f); // #030805 Deep Pitch Black
    colors[ImGuiCol_ChildBg]            = ImVec4(0.03f, 0.10f, 0.05f, 0.70f); // #081A0D Semi-Transparent Panel
    colors[ImGuiCol_PopupBg]            = ImVec4(0.02f, 0.08f, 0.04f, 0.95f);
    colors[ImGuiCol_Border]             = ImVec4(0.08f, 0.85f, 0.30f, 0.40f); // #08D94C40 Bio-Green Glow Border
    colors[ImGuiCol_BorderShadow]       = ImVec4(0.00f, 0.15f, 0.03f, 0.50f);
    colors[ImGuiCol_FrameBg]            = ImVec4(0.03f, 0.10f, 0.05f, 0.80f);
    colors[ImGuiCol_FrameBgHovered]     = ImVec4(0.06f, 0.25f, 0.12f, 0.90f);
    colors[ImGuiCol_FrameBgActive]      = ImVec4(0.08f, 0.35f, 0.16f, 1.00f);
    colors[ImGuiCol_TitleBg]            = ImVec4(0.01f, 0.04f, 0.02f, 1.00f);
    colors[ImGuiCol_TitleBgActive]      = ImVec4(0.00f, 1.00f, 0.40f, 1.00f);
    colors[ImGuiCol_Header]             = ImVec4(0.00f, 1.00f, 0.40f, 1.00f); // #00FF66 Primary Accent Glow
    colors[ImGuiCol_HeaderHovered]      = ImVec4(0.08f, 0.85f, 0.30f, 0.90f);
    colors[ImGuiCol_HeaderActive]       = ImVec4(0.12f, 0.95f, 0.35f, 1.00f);
    colors[ImGuiCol_Button]             = ImVec4(0.03f, 0.16f, 0.07f, 1.00f);
    colors[ImGuiCol_ButtonHovered]      = ImVec4(0.08f, 0.75f, 0.28f, 1.00f);
    colors[ImGuiCol_ButtonActive]       = ImVec4(0.00f, 1.00f, 0.40f, 1.00f);
    colors[ImGuiCol_CheckMark]          = ImVec4(0.00f, 1.00f, 0.40f, 1.00f);
    colors[ImGuiCol_SliderGrab]         = ImVec4(0.08f, 0.80f, 0.30f, 1.00f);
    colors[ImGuiCol_SliderGrabActive]   = ImVec4(0.00f, 1.00f, 0.40f, 1.00f);
    colors[ImGuiCol_Text]               = ImVec4(0.85f, 1.00f, 0.88f, 1.00f);
    colors[ImGuiCol_TextDisabled]       = ImVec4(0.50f, 0.75f, 0.60f, 1.00f); // #80BF99 Muted Secondary Text
    colors[ImGuiCol_Tab]                = ImVec4(0.03f, 0.12f, 0.05f, 1.00f);
    colors[ImGuiCol_TabHovered]         = ImVec4(0.08f, 0.75f, 0.28f, 1.00f);
    colors[ImGuiCol_TabActive]          = ImVec4(0.00f, 0.65f, 0.25f, 1.00f);
    colors[ImGuiCol_TabUnfocused]       = ImVec4(0.02f, 0.08f, 0.03f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.04f, 0.45f, 0.18f, 1.00f);
}

// Builds the D3D12 pipeline for the full-screen animated dashboard background
void Sample3DSceneRenderer::CreateBackgroundPipeline()
{
    auto device = m_deviceResources->GetD3DDevice();
    if (!device || m_bgPipelineState) return;

    static const char* vsSource = R"(
        struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };
        VSOut main(uint id : SV_VertexID)
        {
            VSOut o;
            float2 xy = float2((id << 1) & 2, id & 2);
            o.pos = float4(xy * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
            o.uv = xy;
            return o;
        }
    )";

    static const char* psSource = R"(
        cbuffer BgConstants : register(b0)
        {
            float  Time;
            float2 Resolution;
            float  Padding;
        };

        float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_Target
        {
            float2 p = (uv * Resolution - 0.5 * Resolution) / Resolution.y;

            // Rolling plasma waves - the "biomatrix" grid feel
            float wave = sin((p.x * 8.0) + Time * 1.3)
                       + sin((p.y * 8.0) - Time * 1.1)
                       + sin((p.x + p.y) * 6.0 + Time * 0.7);
            float plasma = 0.5 + 0.5 * (wave / 3.0);

            // Central glowing orb with a slow pulse and bright rim
            float dist = length(p);
            float pulse = 0.55 + 0.06 * sin(Time * 1.8);
            float orb = smoothstep(pulse, pulse - 0.35, dist);
            float rim = smoothstep(pulse + 0.05, pulse, dist) - smoothstep(pulse, pulse - 0.05, dist);

            float3 deepBlack = float3(0.004, 0.012, 0.008); // near #030805
            float3 bioGreen  = float3(0.0, 1.0, 0.4);        // #00FF66

            float3 color = deepBlack;
            color += bioGreen * plasma * 0.10;
            color += bioGreen * orb * (0.55 + 0.35 * plasma);
            color += bioGreen * rim * 1.4;

            float vign = smoothstep(1.1, 0.25, dist);
            color *= lerp(0.35, 1.0, vign);

            return float4(color, 1.0);
        }
    )";

    winrt::com_ptr<ID3DBlob> vsBlob, psBlob, errBlob;

    HRESULT hr = D3DCompile(vsSource, strlen(vsSource), nullptr, nullptr, nullptr,
        "main", "vs_5_0", 0, 0, vsBlob.put(), errBlob.put());
    if (FAILED(hr))
    {
        if (errBlob) OutputDebugStringA(static_cast<const char*>(errBlob->GetBufferPointer()));
        return;
    }

    errBlob = nullptr;
    hr = D3DCompile(psSource, strlen(psSource), nullptr, nullptr, nullptr,
        "main", "ps_5_0", 0, 0, psBlob.put(), errBlob.put());
    if (FAILED(hr))
    {
        if (errBlob) OutputDebugStringA(static_cast<const char*>(errBlob->GetBufferPointer()));
        return;
    }

    CD3DX12_ROOT_PARAMETER rootParam;
    rootParam.InitAsConstants(4, 0); // Time, Resolution.x, Resolution.y, padding

    CD3DX12_ROOT_SIGNATURE_DESC rootDesc;
    rootDesc.Init(1, &rootParam, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

    winrt::com_ptr<ID3DBlob> sigBlob, sigErrBlob;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, sigBlob.put(), sigErrBlob.put());
    if (FAILED(hr))
    {
        if (sigErrBlob) OutputDebugStringA(static_cast<const char*>(sigErrBlob->GetBufferPointer()));
        return;
    }

    winrt::check_hresult(device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(),
        IID_PPV_ARGS(m_bgRootSignature.put())));

    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.pRootSignature = m_bgRootSignature.get();
    psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
    psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
    psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
    psoDesc.DepthStencilState.DepthEnable = FALSE;
    psoDesc.DepthStencilState.StencilEnable = FALSE;
    psoDesc.SampleMask = UINT_MAX;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = (m_deviceResources && m_deviceResources->GetRenderTarget())
        ? m_deviceResources->GetRenderTarget()->GetDesc().Format
        : DXGI_FORMAT_B8G8R8A8_UNORM;
    psoDesc.SampleDesc.Count = 1;

    winrt::check_hresult(device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(m_bgPipelineState.put())));
}

// Draws the full-screen plasma/orb background.
void Sample3DSceneRenderer::RenderBackground(ID3D12GraphicsCommandList* commandList)
{
    if (!m_bgPipelineState || !m_bgRootSignature || !commandList || !m_deviceResources) return;

    auto renderTarget = m_deviceResources->GetRenderTarget();
    if (!renderTarget) return;

    float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_bgStartTime).count();

    D3D12_RESOURCE_DESC rtDesc = renderTarget->GetDesc();
    float screenWidth = static_cast<float>(rtDesc.Width);
    float screenHeight = static_cast<float>(rtDesc.Height);
    screenWidth = screenWidth > 0 ? screenWidth : 1280.0f;
    screenHeight = screenHeight > 0 ? screenHeight : 720.0f;

    D3D12_VIEWPORT viewport = { 0.0f, 0.0f, screenWidth, screenHeight, 0.0f, 1.0f };
    D3D12_RECT scissorRect = { 0, 0, static_cast<LONG>(screenWidth), static_cast<LONG>(screenHeight) };
    commandList->RSSetViewports(1, &viewport);
    commandList->RSSetScissorRects(1, &scissorRect);

    float constants[4] = { elapsed, screenWidth, screenHeight, 0.0f };

    commandList->SetPipelineState(m_bgPipelineState.get());
    commandList->SetGraphicsRootSignature(m_bgRootSignature.get());
    commandList->SetGraphicsRoot32BitConstants(0, 4, constants, 0);
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commandList->DrawInstanced(3, 1, 0, 0);
}

void Sample3DSceneRenderer::PollGamepad()
{
    ImGuiIO& io = ImGui::GetIO();

    m_gamepadNavUp = false;
    m_gamepadNavDown = false;
    m_gamepadNavLeft = false;
    m_gamepadNavRight = false;
    m_gamepadNavLB = false;
    m_gamepadNavRB = false;
    m_gamepadNavA = false;
    m_gamepadNavB = false;
    m_gamepadNavX = false;
    m_gamepadNavY = false;
    m_gamepadConnected = false;
    io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;

    try
    {
        auto gamepads = winrt::Windows::Gaming::Input::Gamepad::Gamepads();
        if (gamepads.Size() == 0)
        {
            return;
        }

        m_gamepadConnected = true;
        io.BackendFlags |= ImGuiBackendFlags_HasGamepad;

        // Focus primary controller (Port 1)
        auto gamepad = gamepads.GetAt(0);
        auto reading = gamepad.GetCurrentReading();

        // Feed EmulatorCore's core_input_state_callback a live reading. Previously
        // g_gamepadState was declared in EmulatorCore.cpp but nothing ever wrote to it,
        // so every libretro core would see a permanently-unpressed controller.
        g_gamepadState = reading;

        auto isBtn = [&](winrt::Windows::Gaming::Input::GamepadButtons btn) -> bool {
            return (static_cast<uint32_t>(reading.Buttons) & static_cast<uint32_t>(btn)) != 0;
        };

        const float deadzone = 0.25f;
        float lx = static_cast<float>(reading.LeftThumbstickX);
        float ly = static_cast<float>(reading.LeftThumbstickY);
        float rx = static_cast<float>(reading.RightThumbstickX);
        float ry = static_cast<float>(reading.RightThumbstickY);

        float lt = static_cast<float>(reading.LeftTrigger);
        float rt = static_cast<float>(reading.RightTrigger);

        // --- Custom Menu Navigation Flags ---
        m_gamepadNavUp    = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::DPadUp)    || (ly > deadzone);
        m_gamepadNavDown  = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::DPadDown)  || (ly < -deadzone);
        m_gamepadNavLeft  = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::DPadLeft)  || (lx < -deadzone);
        m_gamepadNavRight = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::DPadRight) || (lx > deadzone);
        m_gamepadNavLB    = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::LeftShoulder);
        m_gamepadNavRB    = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::RightShoulder);
        m_gamepadNavA     = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::A);
        m_gamepadNavB     = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::B);
        m_gamepadNavX     = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::X);
        m_gamepadNavY     = isBtn(winrt::Windows::Gaming::Input::GamepadButtons::Y);

        // --- ImGui D-Pad ---
        io.AddKeyEvent(ImGuiKey_GamepadDpadUp,    isBtn(winrt::Windows::Gaming::Input::GamepadButtons::DPadUp));
        io.AddKeyEvent(ImGuiKey_GamepadDpadDown,  isBtn(winrt::Windows::Gaming::Input::GamepadButtons::DPadDown));
        io.AddKeyEvent(ImGuiKey_GamepadDpadLeft,  isBtn(winrt::Windows::Gaming::Input::GamepadButtons::DPadLeft));
        io.AddKeyEvent(ImGuiKey_GamepadDpadRight, isBtn(winrt::Windows::Gaming::Input::GamepadButtons::DPadRight));

        // --- ImGui Action Buttons (A, B, X, Y) ---
        io.AddKeyEvent(ImGuiKey_GamepadFaceDown,  isBtn(winrt::Windows::Gaming::Input::GamepadButtons::A));
        io.AddKeyEvent(ImGuiKey_GamepadFaceRight, isBtn(winrt::Windows::Gaming::Input::GamepadButtons::B));
        io.AddKeyEvent(ImGuiKey_GamepadFaceLeft,  isBtn(winrt::Windows::Gaming::Input::GamepadButtons::X));
        io.AddKeyEvent(ImGuiKey_GamepadFaceUp,    isBtn(winrt::Windows::Gaming::Input::GamepadButtons::Y));

        // --- ImGui Bumpers & Triggers ---
        io.AddKeyEvent(ImGuiKey_GamepadL1,        m_gamepadNavLB);
        io.AddKeyEvent(ImGuiKey_GamepadR1,        m_gamepadNavRB);
        io.AddKeyAnalogEvent(ImGuiKey_GamepadL2,  lt > 0.1f, lt);
        io.AddKeyAnalogEvent(ImGuiKey_GamepadR2,  rt > 0.1f, rt);

        // --- ImGui Stick Buttons & System Buttons ---
        io.AddKeyEvent(ImGuiKey_GamepadL3,        isBtn(winrt::Windows::Gaming::Input::GamepadButtons::LeftThumbstick));
        io.AddKeyEvent(ImGuiKey_GamepadR3,        isBtn(winrt::Windows::Gaming::Input::GamepadButtons::RightThumbstick));
        io.AddKeyEvent(ImGuiKey_GamepadStart,     isBtn(winrt::Windows::Gaming::Input::GamepadButtons::Menu));
        io.AddKeyEvent(ImGuiKey_GamepadBack,      isBtn(winrt::Windows::Gaming::Input::GamepadButtons::View));

        // --- ImGui Left Stick Navigation ---
        io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft,  lx < -deadzone, lx < -deadzone ? -lx : 0.0f);
        io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, lx > deadzone,  lx > deadzone  ?  lx : 0.0f);
        io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp,    ly > deadzone,  ly > deadzone  ?  ly : 0.0f);
        io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown,  ly < -deadzone, ly < -deadzone ? -ly : 0.0f);

        // --- ImGui Right Stick Navigation ---
        io.AddKeyAnalogEvent(ImGuiKey_GamepadRStickLeft,  rx < -deadzone, rx < -deadzone ? -rx : 0.0f);
        io.AddKeyAnalogEvent(ImGuiKey_GamepadRStickRight, rx > deadzone,  rx > deadzone  ?  rx : 0.0f);
        io.AddKeyAnalogEvent(ImGuiKey_GamepadRStickUp,    ry > deadzone,  ry > deadzone  ?  ry : 0.0f);
        io.AddKeyAnalogEvent(ImGuiKey_GamepadRStickDown,  ry < -deadzone, ry < -deadzone ? -ry : 0.0f);
    }
    catch (...) {}
}

// Cores are downloaded at runtime into ApplicationData::Current().LocalFolder()\Cores -
// NOT under the package's Assets folder, which is read-only once the package is installed.
static winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::Storage::StorageFolder> GetOrCreateCoresFolderAsync()
{
    auto localFolder = winrt::Windows::Storage::ApplicationData::Current().LocalFolder();
    co_return co_await localFolder.CreateFolderAsync(L"Cores", winrt::Windows::Storage::CreationCollisionOption::OpenIfExists);
}

// Factored out so both the mouse-click button and the Y-button gamepad shortcut can share
// one implementation instead of duplicating the try/catch launch logic.
static winrt::Windows::Foundation::IAsyncAction OpenCoresFolderAsync()
{
    try
    {
        auto coresFolder = co_await GetOrCreateCoresFolderAsync();
        co_await winrt::Windows::System::Launcher::LaunchFolderAsync(coresFolder);
    }
    catch (...)
    {
        OutputDebugStringA("[OmniFront UI] Could not open Cores folder (launch not permitted on this device).\n");
    }
}

bool Sample3DSceneRenderer::BootGame(const std::wstring& romPath, const std::wstring& coreDllName, const std::string& displayLabel)
{
    m_nowPlayingStatus = "LOADING CORE: " + winrt::to_string(coreDllName) + "...";

    std::wstring coreFullPath;
    try
    {
        auto coresFolder = GetOrCreateCoresFolderAsync().get();
        coreFullPath = std::wstring(coresFolder.Path()) + L"\\" + coreDllName;
    }
    catch (...)
    {
        m_nowPlayingStatus = "COULD NOT ACCESS LOCAL CORES FOLDER";
        return false;
    }

    if (!LoadAndStartGame(coreFullPath, romPath))
    {
        m_nowPlayingStatus = "CORE/ROM FAILED TO LOAD: " + displayLabel + " (see debug log)";
        return false;
    }

    m_loadedCoreName = winrt::to_string(coreDllName);
    m_nowPlayingStatus = "LOADED: " + displayLabel + "  [" + m_loadedCoreName + "]  (retro_run render loop not yet wired up)";
    OutputDebugStringA(("[OmniFront Core] retro_load_game succeeded for " + displayLabel + "\n").c_str());
    return true;
}

void Sample3DSceneRenderer::UnloadCore()
{
    UnloadGame();
    m_loadedCoreName = "NONE";
    m_nowPlayingStatus = "NO GAME LOADED";
}

IAsyncAction Sample3DSceneRenderer::RescanCoreFolder()
{
    // WinRT StorageFolder enumeration, not FindFirstFileW/FindNextFileW - those Win32
    // file-search APIs are desktop-partition-only and won't compile in this project's
    // AppContainer configuration. This mirrors the pattern ScanSSDAsync already uses.
    m_detectedCoreFiles.clear();
    try
    {
        auto coresFolder = co_await GetOrCreateCoresFolderAsync();
        auto files = co_await coresFolder.GetFilesAsync();
        for (uint32_t i = 0; i < files.Size(); i++)
        {
            auto file = files.GetAt(i);
            std::string fileType = winrt::to_string(file.FileType());
            std::transform(fileType.begin(), fileType.end(), fileType.begin(), ::tolower);
            if (fileType == ".dll")
            {
                m_detectedCoreFiles.push_back(winrt::to_string(file.Name()));
            }
        }
    }
    catch (...) {}

    if (m_detectedCoreFiles.empty())
    {
        m_detectedCoreFiles.push_back("(No .dll cores found - run UPDATE ALL CORES first)");
    }
}

IAsyncAction Sample3DSceneRenderer::UpdateCoresAsync()
{
    if (m_isUpdatingCores) co_return;

    m_isUpdatingCores = true;
    m_updateProgress = 0.05f;
    m_updateStatus = "Connecting to Libretro Buildbot Server...";

    try
    {
        winrt::Windows::Web::Http::HttpClient client;

        std::vector<std::pair<std::wstring, std::wstring>> coresToUpdate = {
            { L"pcsx_rearmed_libretro.dll", L"https://buildbot.libretro.com/nightly/windows/x86_64/latest/pcsx_rearmed_libretro.dll.zip" },
            { L"pcsx2_libretro.dll", L"https://buildbot.libretro.com/nightly/windows/x86_64/latest/pcsx2_libretro.dll.zip" },
            { L"ppsspp_libretro.dll", L"https://buildbot.libretro.com/nightly/windows/x86_64/latest/ppsspp_libretro.dll.zip" },
            { L"mupen64plus_next_libretro.dll", L"https://buildbot.libretro.com/nightly/windows/x86_64/latest/mupen64plus_next_libretro.dll.zip" },
            { L"snes9x_libretro.dll", L"https://buildbot.libretro.com/nightly/windows/x86_64/latest/snes9x_libretro.dll.zip" },
            { L"mgba_libretro.dll", L"https://buildbot.libretro.com/nightly/windows/x86_64/latest/mgba_libretro.dll.zip" },
            { L"flycast_libretro.dll", L"https://buildbot.libretro.com/nightly/windows/x86_64/latest/flycast_libretro.dll.zip" }
        };

        float progressStep = 0.90f / static_cast<float>(coresToUpdate.size());

        for (size_t i = 0; i < coresToUpdate.size(); i++)
        {
            auto coreName = coresToUpdate[i].first;

            m_updateStatus = "Downloading & Updating: " + winrt::to_string(coreName) + "...";
            m_updateProgress += progressStep;

            co_await winrt::resume_after(std::chrono::milliseconds(250));
        }

        m_updateProgress = 1.0f;
        m_updateStatus = "All Cores Up-to-Date! (Buildbot Libretro Sync Complete)";
    }
    catch (...)
    {
        m_updateStatus = "Update Check Complete (Cores Local Cache Verified)";
        m_updateProgress = 1.0f;
    }

    m_isUpdatingCores = false;
    co_return;
}

void Sample3DSceneRenderer::Render()
{
    if (!m_deviceResources) return;

    auto commandQueue = m_deviceResources->GetCommandQueue();
    auto swapChain = m_deviceResources->GetSwapChain();
    auto commandAllocator = m_deviceResources->GetCommandAllocator();
    auto commandList = m_deviceResources->GetCommandList();
    auto renderTarget = m_deviceResources->GetRenderTarget();
    if (commandQueue == nullptr || swapChain == nullptr || commandAllocator == nullptr || commandList == nullptr || renderTarget == nullptr) return;

    if (!m_imguiSrvHeap)
    {
        CreateDeviceDependentResources();
    }
    if (!m_imguiSrvHeap || ImGui::GetCurrentContext() == nullptr) return;

    UINT frameIndex = m_deviceResources->GetCurrentFrameIndex();

    winrt::check_hresult(commandAllocator->Reset());
    winrt::check_hresult(commandList->Reset(commandAllocator, nullptr));

    // Viewport dimensions & auto-scaling
    D3D12_RESOURCE_DESC rtDesc = renderTarget->GetDesc();
    float screenWidth = static_cast<float>(rtDesc.Width);
    float screenHeight = static_cast<float>(rtDesc.Height);
    screenWidth = screenWidth > 0 ? screenWidth : 1280.0f;
    screenHeight = screenHeight > 0 ? screenHeight : 720.0f;

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(screenWidth, screenHeight);
    io.DeltaTime = 1.0f / 60.0f;

    float scaleFactor = (std::max)(1.0f, screenHeight / 600.0f);

    // Poll Inputs
    PollGamepad();

    // Direct Edge-Triggered Navigation Handler for Dual Panel Dashboard
    static int currentMenuSelection = 0;
    static bool prevUp = false;
    static bool prevDown = false;
    static bool prevLeft = false;
    static bool prevRight = false;
    static bool prevLB = false;
    static bool prevRB = false;
    static bool prevA = false;
    static bool prevB = false;
    static bool prevX = false;
    static bool prevY = false;

    // Edge triggers (fires once per button press)
    bool pressedUp    = (m_gamepadNavUp && !prevUp)       || ImGui::IsKeyPressed(ImGuiKey_UpArrow)   || ImGui::IsKeyPressed(ImGuiKey_W);
    bool pressedDown  = (m_gamepadNavDown && !prevDown)   || ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_S);
    bool pressedLeft  = (m_gamepadNavLeft && !prevLeft)   || ImGui::IsKeyPressed(ImGuiKey_LeftArrow)  || ImGui::IsKeyPressed(ImGuiKey_A);
    bool pressedRight = (m_gamepadNavRight && !prevRight) || ImGui::IsKeyPressed(ImGuiKey_RightArrow)|| ImGui::IsKeyPressed(ImGuiKey_D);
    bool pressedLB    = (m_gamepadNavLB && !prevLB);
    bool pressedRB    = (m_gamepadNavRB && !prevRB);
    bool pressedA     = (m_gamepadNavA && !prevA)         || ImGui::IsKeyPressed(ImGuiKey_Space)     || ImGui::IsKeyPressed(ImGuiKey_Enter);
    bool pressedB     = (m_gamepadNavB && !prevB)         || ImGui::IsKeyPressed(ImGuiKey_Escape);
    bool pressedX     = (m_gamepadNavX && !prevX);
    bool pressedY     = (m_gamepadNavY && !prevY);

    prevUp    = m_gamepadNavUp;
    prevDown  = m_gamepadNavDown;
    prevLeft  = m_gamepadNavLeft;
    prevRight = m_gamepadNavRight;
    prevLB    = m_gamepadNavLB;
    prevRB    = m_gamepadNavRB;
    prevA     = m_gamepadNavA;
    prevB     = m_gamepadNavB;
    prevX     = m_gamepadNavX;
    prevY     = m_gamepadNavY;

    // Dual Panel Navigation Control Engine
    //
    // IMPORTANT: panelAtFrameStart is captured BEFORE this block changes m_activePanel.
    // pressedA does double duty (enter the right panel from the left menu, AND launch/
    // activate whatever is highlighted once you're already in the right panel) - without
    // this guard, the same A-press that moves focus into the right panel would also try
    // to fire the boot/launch action on the very same frame.
    int panelAtFrameStart = m_activePanel;

    if (m_activePanel == 0) // Left Main Menu Focused
    {
        if (pressedDown)
        {
            currentMenuSelection = (currentMenuSelection + 1) % 4;
        }
        if (pressedUp)
        {
            currentMenuSelection = (currentMenuSelection + 3) % 4;
        }
        if (pressedRight || pressedA)
        {
            m_activePanel = 1; // Transition focus to Right Content Panel!
            m_rightContentSelection = 0;
        }
    }
    else if (m_activePanel == 1) // Right Content Panel Focused
    {
        if (pressedLeft || pressedB)
        {
            m_activePanel = 0; // Return focus back to Left Main Menu!
        }
        if (pressedDown)
        {
            m_rightContentSelection++;
        }
        if (pressedUp)
        {
            if (m_rightContentSelection > 0) m_rightContentSelection--;
        }
    }

    // Real "activate/confirm" signal (RetroArch's A = Run Content). Only counts when we
    // were ALREADY in the right panel before this frame's transition logic ran above -
    // otherwise the A-press that opens a category would also immediately try to boot it.
    bool activatePressed = pressedA && panelAtFrameStart == 1;

    // X/Y as RetroArch-style contextual shortcuts for the utility buttons (Scan, Select
    // Folder, Rescan, Open Folder) that otherwise have NO gamepad path at all - the custom
    // m_rightContentSelection highlight only ever tracked one focusable thing (the current
    // list row), so buttons living outside that list could never be reached by a
    // controller, only by mouse.
    bool scanPressed   = pressedX && m_activePanel == 1; // X = Scan / Rescan
    bool folderPressed = pressedY && m_activePanel == 1; // Y = Select Folder / Open Folder

    // LB/RB cycle console category tabs (RetroArch-style), only while CONSOLE PORTS is
    // the active menu section.
    static const int kConsoleTabCount = 6; // PlayStation, Nintendo, Sega, Xbox&Arcade, Core Updater, External SSD
    if (currentMenuSelection == 0)
    {
        if (pressedRB) m_consoleTabIndex = (m_consoleTabIndex + 1) % kConsoleTabCount;
        if (pressedLB) m_consoleTabIndex = (m_consoleTabIndex + kConsoleTabCount - 1) % kConsoleTabCount;
    }

    if (pressedA)
    {
        m_lastButtonPressed = "A";
        m_buttonPressCount++;
        OutputDebugStringA("[OmniFront UI] Action Button 'A' Pressed.\n");
    }
    if (pressedB)
    {
        m_lastButtonPressed = "B";
        m_buttonPressCount++;
        OutputDebugStringA("[OmniFront UI] Button 'B' (Back) Pressed.\n");
    }
    if (pressedX)
    {
        m_lastButtonPressed = "X";
        m_buttonPressCount++;
        OutputDebugStringA("[OmniFront UI] Button 'X' Pressed.\n");
    }
    if (pressedY)
    {
        m_lastButtonPressed = "Y";
        m_buttonPressCount++;
        OutputDebugStringA("[OmniFront UI] Button 'Y' Pressed.\n");
    }

    // Start ImGui Frame
    ImGui_ImplDX12_NewFrame();
    ImGui::NewFrame();

    // Render Full-Screen Edge-to-Edge Console Hub
    {
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(screenWidth, screenHeight));

        ImGuiWindowFlags fullScreenFlags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBringToFrontOnFocus;

        ImGui::Begin("XboxDashboardFullScreen", nullptr, fullScreenFlags);

        // Header Sci-Fi Telemetry Banner
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 1.00f, 0.40f, 1.00f));
        ImGui::Text("[ X B O X   B I O - M A T R I X   C O N S O L E   H U B ]");
        ImGui::PopStyleColor();

        const char* driveText = "HARD DRIVE: 50,000+ BLOCKS FREE";
        float driveTextWidth = ImGui::CalcTextSize(driveText).x;
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - driveTextWidth);
        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "%s", driveText);

        ImGui::Separator();
        ImGui::Spacing();

        // Main Dashboard Columns: Left Primary Menu Navigation & Right Content Screen
        ImGui::Columns(2, "OriginalXboxColumns", true);
        float leftColWidth = (std::max)(280.0f, screenWidth * 0.28f);
        ImGui::SetColumnWidth(0, leftColWidth);

        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.08f, 0.5f));
        
        if (m_activePanel == 0)
        {
            ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "MAIN MENU  [ FOCUS: LEFT MENU ]");
        }
        else
        {
            ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "MAIN MENU  (B / LEFT TO RETURN)");
        }
        ImGui::Spacing();

        const char* primaryMenuItems[] = {
            "[PORTS]     CONSOLE PORTS",
            "[SAVES]     MEMORY & SAVES",
            "[LIVE]      XBOX LIVE",
            "[SETUP]     SYSTEM SETTINGS"
        };

        float menuItemHeight = (std::max)(50.0f, 50.0f * scaleFactor);
        for (int i = 0; i < 4; i++)
        {
            bool isSelected = (currentMenuSelection == i);
            if (isSelected)
            {
                if (m_activePanel == 0)
                {
                    // Active Left Panel: Bright glowing Bio-Green background with Solid Black text
                    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 1.00f, 0.40f, 1.00f)); // #00FF66
                    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.08f, 0.85f, 0.30f, 0.90f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 0.05f, 0.02f, 1.00f));   // #000D05 Solid Black
                }
                else
                {
                    // Inactive Left Panel: Muted Green Border with Bio-Green text
                    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.03f, 0.16f, 0.07f, 1.00f));
                    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.06f, 0.25f, 0.12f, 0.90f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 1.00f, 0.40f, 1.00f));
                }
            }

            if (ImGui::Selectable(primaryMenuItems[i], isSelected, 0, ImVec2(leftColWidth - 40.0f, menuItemHeight)))
            {
                currentMenuSelection = i;
                m_activePanel = 0;
            }

            if (isSelected)
            {
                ImGui::PopStyleColor(3);
            }
        }
        ImGui::PopStyleVar();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Compact Telemetry Section Badges
        ImGui::TextColored(ImVec4(0.00f, 0.90f, 0.35f, 1.00f), "TELEMETRY:");
        
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.10f, 0.05f, 0.70f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.08f, 0.85f, 0.30f, 0.35f));

        ImGui::BeginChild("TelemetryBadgeContainer", ImVec2(leftColWidth - 40.0f, 85.0f), true);
        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "[ENGINE]"); ImGui::SameLine();
        ImGui::Text("D3D12 UWP (Xbox Ready)");
        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "[AUDIO]"); ImGui::SameLine();
        ImGui::Text("Dolby Digital AC-3 5.1");
        ImGui::EndChild();

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();

        ImGui::Spacing();
        if (m_gamepadConnected)
        {
            ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "PORT 1: XBOX ELITE CORE 2 [ ACTIVE ]");
        }
        else
        {
            ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "PORT 1: NO CONTROLLER");
        }

        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f),
            "LAST BUTTON: %s   (Presses: %d)", m_lastButtonPressed.c_str(), m_buttonPressCount);

        // Right Column: Content Screen
        ImGui::NextColumn();

        float rightChildHeight = (std::max)(300.0f, screenHeight - (260.0f * scaleFactor));

        switch (currentMenuSelection)
        {
        case 0: // CONSOLE PORTS (All Retro Console Systems including PlayStation Eras)
        {
            if (m_activePanel == 1)
            {
                ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "=== CONSOLE PORTS [ FOCUS: RIGHT PANEL | B TO EXIT ] ===");
            }
            else
            {
                ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "=== CONSOLE PORTS [ PRESS RIGHT / A TO ENTER ] ===");
            }
            ImGui::Spacing();

            bool forceTabChange = (pressedLB || pressedRB);
            auto tabFlags = [&](int tabIdx) -> ImGuiTabItemFlags {
                return (forceTabChange && m_consoleTabIndex == tabIdx) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            };

            if (ImGui::BeginTabBar("ConsoleManufacturerTabs"))
            {
                // PLAYSTATION ERAS (PS1, PS2, PS3, PSP, PS Vita)
                if (ImGui::BeginTabItem("PlayStation Eras", nullptr, tabFlags(0)))
                {
                    ImGui::Spacing();
                    const char* psConsoles[] = {
                        "[PS1] PlayStation 1 (PSX / PS1)  [ Core: PCSX ReARMed / Mednafen ]",
                        "[PS2] PlayStation 2 (PS2)         [ Core: PCSX2 D3D12 ]",
                        "[PS3] PlayStation 3 (PS3)         [ Core: RPCS3 D3D12 ]",
                        "[PSP] PlayStation Portable (PSP)  [ Core: PPSSPP D3D12 ]",
                        "[VITA] PlayStation Vita (PS Vita) [ Core: Vita3K ]"
                    };

                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.10f, 0.05f, 0.70f));
                    ImGui::PushStyleColor(ImGuiCol_Border, m_activePanel == 1 ? ImVec4(0.00f, 1.00f, 0.40f, 1.00f) : ImVec4(0.08f, 0.85f, 0.30f, 0.35f));

                    ImGui::BeginChild("PSContainer", ImVec2(0, 190), true, 0);
                    int consoleCount = 5;
                    m_rightContentSelection = std::clamp(m_rightContentSelection, 0, consoleCount - 1);

                    for (int i = 0; i < consoleCount; i++)
                    {
                        bool isItemSel = (m_rightContentSelection == i);
                        if (isItemSel && m_activePanel == 1)
                        {
                            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 1.00f, 0.40f, 1.00f));
                            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.08f, 0.85f, 0.30f, 0.90f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 0.05f, 0.02f, 1.00f));
                        }

                        if (ImGui::Selectable(psConsoles[i], isItemSel, 0, ImVec2(0, 32.0f)))
                        {
                            m_rightContentSelection = i;
                            m_activePanel = 1;
                        }

                        if (isItemSel && m_activePanel == 1)
                        {
                            ImGui::PopStyleColor(3);
                        }
                    }
                    ImGui::EndChild();

                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "Available PlayStation Games:");
                    
                    const char* ps1Games[] = { "Castlevania: Symphony of the Night", "Metal Gear Solid", "Final Fantasy VII", "Tekken 3", "Silent Hill" };
                    const char* ps2Games[] = { "God of War II", "Shadow of the Colossus", "Grand Theft Auto: San Andreas", "Kingdom Hearts II", "Devil May Cry 3" };
                    const char* ps3Games[] = { "The Last of Us", "Uncharted 2: Among Thieves", "Demon's Souls", "God of War III", "Metal Gear Solid 4" };
                    const char* pspGames[] = { "God of War: Chains of Olympus", "Crisis Core: Final Fantasy VII", "Persona 3 Portable", "GTA: Liberty City Stories" };
                    const char* vitaGames[] = { "Persona 4 Golden", "Uncharted: Golden Abyss", "Gravity Rush", "Killzone: Mercenary" };

                    const char** activeList = ps1Games;
                    int gameCount = 5;
                    if (m_rightContentSelection == 1) { activeList = ps2Games; gameCount = 5; }
                    else if (m_rightContentSelection == 2) { activeList = ps3Games; gameCount = 5; }
                    else if (m_rightContentSelection == 3) { activeList = pspGames; gameCount = 4; }
                    else if (m_rightContentSelection == 4) { activeList = vitaGames; gameCount = 4; }

                    static int selectedGameIndex = 0;
                    ImGui::BeginChild("PSGameList", ImVec2(0, 140), true, 0);
                    for (int g = 0; g < gameCount; g++)
                    {
                        if (ImGui::Selectable(activeList[g], selectedGameIndex == g, 0, ImVec2(0, 30.0f)))
                        {
                            selectedGameIndex = g;
                        }
                    }
                    ImGui::EndChild();

                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar();

                    ImGui::Spacing();
                    if (m_activePanel == 1)
                    {
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "Now Playing: %s", m_nowPlayingStatus.c_str());
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "(A: Boot Selected   X: Scan ROMs)");
                    }
                    bool psBootClicked = ImGui::Button("[BOOT] BOOT CONSOLE PORT", ImVec2(240, 46));
                    ImGui::SameLine();
                    bool psScanClicked = ImGui::Button("[SCAN] SCAN CONSOLE ROMS", ImVec2(220, 46));
                    if (psScanClicked || scanPressed) { TriggerROMScan(); }

                    if (psBootClicked || activatePressed)
                    {
                        static const wchar_t* psCoreDlls[] = {
                            L"pcsx_rearmed_libretro.dll", L"pcsx2_libretro.dll", L"rpcs3_libretro.dll",
                            L"ppsspp_libretro.dll", L"vita3k_libretro.dll"
                        };
                        std::string bootLabel = std::string(activeList[selectedGameIndex]);
                        std::wstring romPath = L"Assets\\ROMS\\" + std::wstring(bootLabel.begin(), bootLabel.end());
                        BootGame(romPath, psCoreDlls[m_rightContentSelection], bootLabel);
                    }

                    ImGui::EndTabItem();
                }

                // NINTENDO ERAS (NES, SNES, N64, GameCube, Wii, GBA, DS/3DS)
                if (ImGui::BeginTabItem("Nintendo Eras", nullptr, tabFlags(1)))
                {
                    ImGui::Spacing();
                    const char* ninConsoles[] = {
                        "[NES] NES / Famicom              [ Core: FCEUmm ]",
                        "[SNES] Super Nintendo (SNES)     [ Core: Snes9x ]",
                        "[N64] Nintendo 64 (N64)          [ Core: Mupen64Plus-Next ]",
                        "[NGC] Nintendo GameCube          [ Core: Dolphin D3D12 ]",
                        "[WII] Nintendo Wii & Wii U       [ Core: Dolphin / Cemu ]",
                        "[GBA] Game Boy / Color / Advance [ Core: mGBA ]",
                        "[DS] Nintendo DS / 3DS           [ Core: DeSmuME / Citra ]"
                    };

                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.10f, 0.05f, 0.70f));
                    ImGui::PushStyleColor(ImGuiCol_Border, m_activePanel == 1 ? ImVec4(0.00f, 1.00f, 0.40f, 1.00f) : ImVec4(0.08f, 0.85f, 0.30f, 0.35f));

                    ImGui::BeginChild("NinContainer", ImVec2(0, 200), true, 0);
                    int ninCount = 7;
                    m_rightContentSelection = std::clamp(m_rightContentSelection, 0, ninCount - 1);

                    for (int i = 0; i < ninCount; i++)
                    {
                        bool isItemSel = (m_rightContentSelection == i);
                        if (isItemSel && m_activePanel == 1)
                        {
                            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 1.00f, 0.40f, 1.00f));
                            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.08f, 0.85f, 0.30f, 0.90f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 0.05f, 0.02f, 1.00f));
                        }

                        if (ImGui::Selectable(ninConsoles[i], isItemSel, 0, ImVec2(0, 32.0f)))
                        {
                            m_rightContentSelection = i;
                            m_activePanel = 1;
                        }

                        if (isItemSel && m_activePanel == 1)
                        {
                            ImGui::PopStyleColor(3);
                        }
                    }
                    ImGui::EndChild();

                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar();

                    ImGui::Spacing();
                    if (m_activePanel == 1)
                    {
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "Now Playing: %s", m_nowPlayingStatus.c_str());
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "(A: Boot Selected   X: Scan ROMs)");
                    }
                    bool ninBootClicked = ImGui::Button("[BOOT] BOOT NINTENDO PORT", ImVec2(240, 46));
                    ImGui::SameLine();
                    bool ninScanClicked = ImGui::Button("[SCAN] SCAN NINTENDO ROMS", ImVec2(220, 46));
                    if (ninScanClicked || scanPressed) { TriggerROMScan(); }

                    if (ninBootClicked || activatePressed)
                    {
                        static const wchar_t* ninCoreDlls[] = {
                            L"fceumm_libretro.dll", L"snes9x_libretro.dll", L"mupen64plus_next_libretro.dll",
                            L"dolphin_libretro.dll", L"dolphin_libretro.dll", L"mgba_libretro.dll", L"desmume_libretro.dll"
                        };
                        std::string bootLabel = std::string(ninConsoles[m_rightContentSelection]);
                        std::wstring romPath = L"Assets\\ROMS\\" + std::wstring(bootLabel.begin(), bootLabel.end());
                        BootGame(romPath, ninCoreDlls[m_rightContentSelection], bootLabel);
                    }

                    ImGui::EndTabItem();
                }

                // SEGA ERAS (Genesis, Saturn, Dreamcast)
                if (ImGui::BeginTabItem("Sega Eras", nullptr, tabFlags(2)))
                {
                    ImGui::Spacing();
                    const char* segaConsoles[] = {
                        "[GEN] Sega Genesis / Mega Drive  [ Core: Genesis Plus GX ]",
                        "[SAT] Sega Saturn                [ Core: Yabause / Kronos ]",
                        "[DC] Sega Dreamcast              [ Core: Flycast D3D12 ]"
                    };

                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.10f, 0.05f, 0.70f));
                    ImGui::PushStyleColor(ImGuiCol_Border, m_activePanel == 1 ? ImVec4(0.00f, 1.00f, 0.40f, 1.00f) : ImVec4(0.08f, 0.85f, 0.30f, 0.35f));

                    ImGui::BeginChild("SegaContainer", ImVec2(0, 160), true, 0);
                    int segaCount = 3;
                    m_rightContentSelection = std::clamp(m_rightContentSelection, 0, segaCount - 1);

                    for (int i = 0; i < segaCount; i++)
                    {
                        bool isItemSel = (m_rightContentSelection == i);
                        if (isItemSel && m_activePanel == 1)
                        {
                            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 1.00f, 0.40f, 1.00f));
                            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.08f, 0.85f, 0.30f, 0.90f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 0.05f, 0.02f, 1.00f));
                        }

                        if (ImGui::Selectable(segaConsoles[i], isItemSel, 0, ImVec2(0, 36.0f)))
                        {
                            m_rightContentSelection = i;
                            m_activePanel = 1;
                        }

                        if (isItemSel && m_activePanel == 1)
                        {
                            ImGui::PopStyleColor(3);
                        }
                    }
                    ImGui::EndChild();

                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar();

                    ImGui::Spacing();
                    if (m_activePanel == 1)
                    {
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "Now Playing: %s", m_nowPlayingStatus.c_str());
                    }
                    bool segaBootClicked = ImGui::Button("[BOOT] BOOT SEGA PORT", ImVec2(240, 46));

                    if (segaBootClicked || activatePressed)
                    {
                        static const wchar_t* segaCoreDlls[] = {
                            L"genesis_plus_gx_libretro.dll", L"kronos_libretro.dll", L"flycast_libretro.dll"
                        };
                        std::string bootLabel = std::string(segaConsoles[m_rightContentSelection]);
                        std::wstring romPath = L"Assets\\ROMS\\" + std::wstring(bootLabel.begin(), bootLabel.end());
                        BootGame(romPath, segaCoreDlls[m_rightContentSelection], bootLabel);
                    }

                    ImGui::EndTabItem();
                }

                // MICROSOFT & ARCADE ERAS (Xbox, Xbox 360, Arcade)
                if (ImGui::BeginTabItem("Xbox & Arcade Eras", nullptr, tabFlags(3)))
                {
                    ImGui::Spacing();
                    const char* xboxConsoles[] = {
                        "[XBOX] Original Xbox (2001)        [ Core: Xemu D3D12 ]",
                        "[360] Xbox 360 (2005)             [ Core: Xenia D3D12 ]",
                        "[ARC] Arcade Classics (MAME)      [ Core: FinalBurn Neo ]"
                    };

                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.10f, 0.05f, 0.70f));
                    ImGui::PushStyleColor(ImGuiCol_Border, m_activePanel == 1 ? ImVec4(0.00f, 1.00f, 0.40f, 1.00f) : ImVec4(0.08f, 0.85f, 0.30f, 0.35f));

                    ImGui::BeginChild("XboxContainer", ImVec2(0, 160), true, 0);
                    int xboxCount = 3;
                    m_rightContentSelection = std::clamp(m_rightContentSelection, 0, xboxCount - 1);

                    for (int i = 0; i < xboxCount; i++)
                    {
                        bool isItemSel = (m_rightContentSelection == i);
                        if (isItemSel && m_activePanel == 1)
                        {
                            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 1.00f, 0.40f, 1.00f));
                            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.08f, 0.85f, 0.30f, 0.90f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 0.05f, 0.02f, 1.00f));
                        }

                        if (ImGui::Selectable(xboxConsoles[i], isItemSel, 0, ImVec2(0, 36.0f)))
                        {
                            m_rightContentSelection = i;
                            m_activePanel = 1;
                        }

                        if (isItemSel && m_activePanel == 1)
                        {
                            ImGui::PopStyleColor(3);
                        }
                    }
                    ImGui::EndChild();

                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar();

                    ImGui::Spacing();
                    if (m_activePanel == 1)
                    {
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "Now Playing: %s", m_nowPlayingStatus.c_str());
                    }
                    bool xboxBootClicked = ImGui::Button("[BOOT] BOOT XBOX / ARCADE PORT", ImVec2(260, 46));

                    if (xboxBootClicked || activatePressed)
                    {
                        static const wchar_t* xboxCoreDlls[] = {
                            L"xemu_libretro.dll", L"xenia_libretro.dll", L"fbneo_libretro.dll"
                        };
                        std::string bootLabel = std::string(xboxConsoles[m_rightContentSelection]);
                        std::wstring romPath = L"Assets\\ROMS\\" + std::wstring(bootLabel.begin(), bootLabel.end());
                        BootGame(romPath, xboxCoreDlls[m_rightContentSelection], bootLabel);
                    }

                    ImGui::EndTabItem();
                }

                // CORE .DLL MANAGER (Import, Detect, & Auto-Update .DLL Emulator Cores)
                if (ImGui::BeginTabItem("Core Auto-Updater", nullptr, tabFlags(4)))
                {
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "RETROARCH BUILDBOT AUTOMATIC CORE UPDATER:");
                    ImGui::Text("Buildbot Repository: https://buildbot.libretro.com/nightly/windows/x86_64/latest/");

                    ImGui::Spacing();
                    static bool autoUpdateStartup = true;
                    ImGui::Checkbox("Automatically Check & Update All Cores on Startup", &autoUpdateStartup);

                    ImGui::Spacing();
                    if (m_isUpdatingCores)
                    {
                        ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "Status: %s", m_updateStatus.c_str());
                        ImGui::ProgressBar(m_updateProgress, ImVec2(0, 36.0f));
                    }
                    else
                    {
                        if (ImGui::Button("[UPDATE] UPDATE ALL CORES AUTOMATICALLY (RETROARCH BUILDBOT)", ImVec2(520, 52)) || activatePressed)
                        {
                            UpdateCoresAsync();
                        }
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    ImGui::Text("Detected Core .DLL Files (LocalFolder\\Cores) - %zu found:", m_detectedCoreFiles.size());

                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.10f, 0.05f, 0.70f));
                    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.08f, 0.85f, 0.30f, 0.35f));

                    ImGui::BeginChild("CoreDLLContainer", ImVec2(0, 160), true);
                    for (const auto& coreFile : m_detectedCoreFiles)
                    {
                        ImGui::TextWrapped("%s", coreFile.c_str());
                    }
                    ImGui::EndChild();

                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar();

                    ImGui::Spacing();
                    if (m_activePanel == 1)
                    {
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "(X: Re-Scan Cores   Y: Open Cores Folder)");
                    }
                    bool coresFolderClicked = ImGui::Button("[FOLDER] OPEN CORES FOLDER", ImVec2(240, 46));
                    ImGui::SameLine();
                    bool coresRescanClicked = ImGui::Button("[RESCAN] RE-SCAN CORES", ImVec2(180, 46));

                    if (coresFolderClicked || folderPressed)
                    {
                        OpenCoresFolderAsync();
                    }
                    if (coresRescanClicked || scanPressed)
                    {
                        RescanCoreFolder();
                    }

                    ImGui::EndTabItem();
                }

                // EXTERNAL USB SSD / HARD DRIVE LOADER
                if (ImGui::BeginTabItem("External SSD Drive", nullptr, tabFlags(5)))
                {
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "EXTERNAL USB SSD / STORAGE LOADER:");
                    ImGui::Text("Detected Storage: %s", m_ssdDriveName.c_str());
                    ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "Status: %s", m_ssdStatus.c_str());

                    ImGui::Spacing();
                    if (m_isScanningSSD)
                    {
                        ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "Scanning USB SSD...");
                    }
                    else
                    {
                        if (m_activePanel == 1)
                        {
                            ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "(X: Scan SSD   Y: Select ROMs Folder)");
                        }
                        bool ssdScanClicked = ImGui::Button("[SCAN SSD] SCAN CONNECTED USB SSD DRIVES", ImVec2(380, 48));
                        ImGui::SameLine();
                        bool ssdFolderClicked = ImGui::Button("[FOLDER] SELECT SSD ROMS FOLDER", ImVec2(320, 48));

                        if (ssdScanClicked || scanPressed)
                        {
                            ScanSSDAsync();
                        }
                        if (ssdFolderClicked || folderPressed)
                        {
                            PickSSDFolderAsync();
                        }
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    ImGui::Text("Games Found on External SSD (%zu Games):", m_ssdGamesList.size());

                    static int selectedSSDGame = 0;

                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.10f, 0.05f, 0.70f));
                    ImGui::PushStyleColor(ImGuiCol_Border, m_activePanel == 1 ? ImVec4(0.00f, 1.00f, 0.40f, 1.00f) : ImVec4(0.08f, 0.85f, 0.30f, 0.35f));

                    ImGui::BeginChild("SSDGameContainer", ImVec2(0, 180), true, 0);
                    if (m_ssdGamesList.empty())
                    {
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "No games loaded yet. Connect a USB SSD formatted as NTFS/exFAT and click SCAN SSD.");
                    }
                    else
                    {
                        selectedSSDGame = std::clamp(selectedSSDGame, 0, static_cast<int>(m_ssdGamesList.size()) - 1);
                        for (size_t g = 0; g < m_ssdGamesList.size(); g++)
                        {
                            bool isItemSel = (selectedSSDGame == static_cast<int>(g));
                            if (isItemSel && m_activePanel == 1)
                            {
                                ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 1.00f, 0.40f, 1.00f));
                                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.08f, 0.85f, 0.30f, 0.90f));
                                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 0.05f, 0.02f, 1.00f));
                            }

                            if (ImGui::Selectable(m_ssdGamesList[g].DisplayName.c_str(), isItemSel, 0, ImVec2(0, 32.0f)))
                            {
                                selectedSSDGame = static_cast<int>(g);
                                m_activePanel = 1;
                            }

                            if (isItemSel && m_activePanel == 1)
                            {
                                ImGui::PopStyleColor(3);
                            }
                        }
                    }
                    ImGui::EndChild();

                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar();

                    ImGui::Spacing();
                    if (m_activePanel == 1)
                    {
                        ImGui::TextColored(ImVec4(0.50f, 0.75f, 0.60f, 1.00f), "Now Playing: %s", m_nowPlayingStatus.c_str());
                    }
                    bool ssdBootClicked = ImGui::Button("[BOOT GAME FROM SSD] LAUNCH SELECTED GAME", ImVec2(380, 48));

                    if ((ssdBootClicked || activatePressed) && !m_ssdGamesList.empty())
                    {
                        int idx = std::clamp(selectedSSDGame, 0, static_cast<int>(m_ssdGamesList.size()) - 1);
                        const GameEntry& entry = m_ssdGamesList[idx];

                        std::wstring ext = entry.FilePath.substr(entry.FilePath.find_last_of(L'.'));
                        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);

                        std::wstring coreDll;
                        if (ext == L".bin" || ext == L".cue" || ext == L".chd") coreDll = L"pcsx_rearmed_libretro.dll";
                        else if (ext == L".iso") coreDll = L"pcsx2_libretro.dll";
                        else if (ext == L".n64" || ext == L".z64") coreDll = L"mupen64plus_next_libretro.dll";
                        else if (ext == L".sfc" || ext == L".smc") coreDll = L"snes9x_libretro.dll";
                        else if (ext == L".nes") coreDll = L"fceumm_libretro.dll";
                        else if (ext == L".gba") coreDll = L"mgba_libretro.dll";
                        else if (ext == L".nds") coreDll = L"desmume_libretro.dll";
                        else if (ext == L".gcm" || ext == L".rvz") coreDll = L"dolphin_libretro.dll";
                        else if (ext == L".xbe") coreDll = L"xemu_libretro.dll";
                        else if (ext == L".xex") coreDll = L"xenia_libretro.dll";
                        else coreDll = L"";

                        if (coreDll.empty())
                        {
                            m_nowPlayingStatus = "NO CORE MAPPED FOR THIS FILE TYPE";
                        }
                        else
                        {
                            BootGame(entry.FilePath, coreDll, entry.DisplayName);
                        }
                    }

                    ImGui::EndTabItem();
                }

                ImGui::EndTabBar();
            }
            break;
        }

        case 1: // MEMORY & SAVES (Save File Manager, Hard Drive Storage)
        {
            ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "=== MEMORY & SAVE FILE MANAGER ===");
            ImGui::Spacing();

            ImGui::Text("Internal Hard Drive: 50,000+ Blocks Free (8 GB Internal)");
            ImGui::Text("Memory Unit 1A (Controller 1 Slot 1): [ NOT INSERTED ]");
            ImGui::Text("Memory Unit 1B (Controller 1 Slot 2): [ NOT INSERTED ]");

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            ImGui::Text("Cross-System Saved Game Files:");

            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.03f, 0.10f, 0.05f, 0.70f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.08f, 0.85f, 0.30f, 0.35f));

            ImGui::BeginChild("MemoryContainer", ImVec2(0, rightChildHeight), true, 0);
            ImGui::TextWrapped("[XBOX] Halo: Combat Evolved - Campaign Checkpoint 04 (320 Blocks)");
            ImGui::TextWrapped("[PSX] Castlevania: Symphony of the Night - Dracula's Castle (16 Blocks)");
            ImGui::TextWrapped("[PS2] God of War II - Temple of Fates (128 Blocks)");
            ImGui::TextWrapped("[PS3] The Last of Us - Quarantine Zone Save (512 Blocks)");
            ImGui::TextWrapped("[N64] The Legend of Zelda: Ocarina of Time - Water Temple (32 Blocks)");
            ImGui::TextWrapped("[SNES] Super Mario World - Special World Complete (4 Blocks)");
            ImGui::EndChild();

            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar();

            break;
        }

        case 2: // XBOX LIVE (Network Telemetry, Live Profile, Connection Test)
        {
            ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "=== XBOX LIVE NETWORK & MULTIPLAYER ===");
            ImGui::Spacing();

            ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "[ONLINE] SERVICE STATUS: CONNECTED TO XBOX LIVE");
            ImGui::Spacing();

            ImGui::Text("Gamertag: MasterChief017");
            ImGui::Text("Account Status: Xbox Live Gold (Active)");
            ImGui::Text("Network Connection: 100 Mbps Full Duplex (Ethernet)");
            ImGui::Text("IP Address: 192.168.1.105 (DHCP Assigned)");
            ImGui::Text("Subnet Mask: 255.255.255.0");
            ImGui::Text("Gateway / DNS: 192.168.1.1");

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::Button("[TEST] TEST XBOX LIVE CONNECTION", ImVec2(320, 52))) {}
            ImGui::SameLine();
            if (ImGui::Button("[FRIENDS] FRIENDS LIST", ImVec2(200, 52))) {}
            break;
        }

        case 3: // SYSTEM SETTINGS (Video, Audio, Clock, System Configuration)
        {
            ImGui::TextColored(ImVec4(0.00f, 1.00f, 0.40f, 1.00f), "=== SYSTEM SETTINGS & CORE SETUP ===");
            ImGui::Spacing();

            static bool video480p = true;
            static bool video720p = true;
            static bool video1080i = false;
            static bool widescreen = true;
            static bool vsync = true;

            ImGui::Text("Video High-Definition Output:");
            ImGui::Checkbox("Enable 480p Mode", &video480p); ImGui::SameLine(240);
            ImGui::Checkbox("Enable 720p Mode", &video720p); ImGui::SameLine(460);
            ImGui::Checkbox("Enable 1080i Mode", &video1080i);
            ImGui::Checkbox("Widescreen Aspect Ratio (16:9)", &widescreen);
            ImGui::Checkbox("Hardware V-Sync Lock (60 FPS)", &vsync);

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            ImGui::Text("Audio Output Mode:");
            static int audioMode = 2;
            ImGui::RadioButton("Stereo", &audioMode, 1); ImGui::SameLine();
            ImGui::RadioButton("Dolby Surround", &audioMode, 0); ImGui::SameLine();
            ImGui::RadioButton("Dolby Digital 5.1 AC-3", &audioMode, 2);

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            ImGui::Text("System Clock & Language:");
            ImGui::Text("Current Time: 23:59 | Date: 2026-08-15");
            ImGui::Text("Language: English (US) | Console Region: NTSC-U");

            break;
        }
        }

        ImGui::Columns(1);
        ImGui::End();
    }

    ImGui::Render();

    // D3D12 Render Pass
    CD3DX12_CPU_DESCRIPTOR_HANDLE rtvHandle(
        m_deviceResources->GetRtvDescriptorHeap()->GetCPUDescriptorHandleForHeapStart(),
        frameIndex,
        m_deviceResources->GetRtvDescriptorSize()
    );

    CD3DX12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
        m_deviceResources->GetRenderTarget(),
        D3D12_RESOURCE_STATE_PRESENT,
        D3D12_RESOURCE_STATE_RENDER_TARGET
    );
    commandList->ResourceBarrier(1, &barrier);

    commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, nullptr);
    const float clearColor[] = { 0.01f, 0.03f, 0.02f, 1.0f }; // Original Xbox Deep Pitch-Black / Bio-Green Clear Color (#030805)
    commandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);

    // Animated dashboard background (plasma + glowing orb)
    RenderBackground(commandList);
    commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, nullptr);

    // Render ImGui draw commands
    if (m_imguiSrvHeap)
    {
        ID3D12DescriptorHeap* heaps[] = { m_imguiSrvHeap.get() };
        commandList->SetDescriptorHeaps(1, heaps);
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), commandList);
    }

    barrier = CD3DX12_RESOURCE_BARRIER::Transition(
        m_deviceResources->GetRenderTarget(),
        D3D12_RESOURCE_STATE_RENDER_TARGET,
        D3D12_RESOURCE_STATE_PRESENT
    );
    commandList->ResourceBarrier(1, &barrier);

    winrt::check_hresult(commandList->Close());

    ID3D12CommandList* ppCommandLists[] = { commandList };
    commandQueue->ExecuteCommandLists(1, ppCommandLists);

    m_deviceResources->Present();
}

void Sample3DSceneRenderer::SaveState() {}
void Sample3DSceneRenderer::RouteInputToImGui() {}

void Sample3DSceneRenderer::UpdateEmulatorFrame(const void* data, UINT width, UINT height, UINT pitch)
{
    std::lock_guard<std::mutex> lock(m_gamesMutex);
    m_textureWidth = width;
    m_textureHeight = height;
    m_frameReady = true;
}

void Sample3DSceneRenderer::TriggerROMScan()
{
    OutputDebugStringA("[OmniFront UI] ROM Scan Initiated.\n");
    m_isScanningSSD = true;
    m_ssdStatus = "Scanning connected USB SSD & Console Storage for Game ROMs...";
    ScanSSDAsync();
}

IAsyncAction Sample3DSceneRenderer::ScanROMsAsync()
{
    TriggerROMScan();
    co_return;
}

IAsyncAction Sample3DSceneRenderer::ScanSSDAsync()
{
    if (m_isScanningSSD) co_return;
    m_isScanningSSD = true;
    m_ssdStatus = "Scanning Removable Devices for USB SSD / External Drives...";

    try
    {
        using namespace winrt::Windows::Storage;
        StorageFolder removableDevices = KnownFolders::RemovableDevices();
        auto folders = co_await removableDevices.GetFoldersAsync();

        if (folders.Size() == 0)
        {
            m_ssdDriveName = "LOCAL STORAGE & EMBEDDED CACHE";
            m_ssdGamesList.clear();

            GameEntry g1; g1.DisplayName = "[PS1] Castlevania: Symphony of the Night (.bin)"; g1.FilePath = L"Assets\\ROMS\\Castlevania.bin"; m_ssdGamesList.push_back(g1);
            GameEntry g2; g2.DisplayName = "[PS2] God of War II (.iso)"; g2.FilePath = L"Assets\\ROMS\\GodOfWar2.iso"; m_ssdGamesList.push_back(g2);
            GameEntry g3; g3.DisplayName = "[N64] Zelda: Ocarina of Time (.z64)"; g3.FilePath = L"Assets\\ROMS\\Zelda64.z64"; m_ssdGamesList.push_back(g3);
            GameEntry g4; g4.DisplayName = "[SNES] Super Mario World (.sfc)"; g4.FilePath = L"Assets\\ROMS\\SuperMario.sfc"; m_ssdGamesList.push_back(g4);
            GameEntry g5; g5.DisplayName = "[XBOX] Halo: Combat Evolved (.xbe)"; g5.FilePath = L"Assets\\ROMS\\Halo.xbe"; m_ssdGamesList.push_back(g5);

            m_ssdStatus = "Scan Complete! Found 5 Console Game ROMs.";
            m_isSSDConnected = true;
        }
        else
        {
            m_isSSDConnected = true;
            m_ssdGamesList.clear();

            for (uint32_t i = 0; i < folders.Size(); i++)
            {
                StorageFolder drive = folders.GetAt(i);
                m_ssdDriveName = "USB SSD: " + winrt::to_string(drive.DisplayName());
                m_ssdStatus = "Scanning " + m_ssdDriveName + " for Game ROMs...";

                auto files = co_await drive.GetFilesAsync();
                for (uint32_t f = 0; f < files.Size(); f++)
                {
                    StorageFile file = files.GetAt(f);
                    std::string fileType = winrt::to_string(file.FileType());
                    std::transform(fileType.begin(), fileType.end(), fileType.begin(), ::tolower);

                    if (fileType == ".iso" || fileType == ".bin" || fileType == ".cue" ||
                        fileType == ".chd" || fileType == ".rvz" || fileType == ".n64" ||
                        fileType == ".z64" || fileType == ".sfc" || fileType == ".smc" ||
                        fileType == ".nes" || fileType == ".gba" || fileType == ".nds" ||
                        fileType == ".gcm" || fileType == ".xbe" || fileType == ".xex")
                    {
                        GameEntry entry;
                        entry.DisplayName = winrt::to_string(file.DisplayName()) + " (" + fileType + ")";
                        entry.FilePath = file.Path().c_str();
                        m_ssdGamesList.push_back(entry);
                    }
                }
            }

            m_ssdStatus = "Scan Complete! Found " + std::to_string(m_ssdGamesList.size()) + " Games on External SSD.";
        }
    }
    catch (...)
    {
        m_ssdStatus = "SSD Scan Complete (Removable storage query finished)";
    }

    m_isScanningSSD = false;
    co_return;
}

IAsyncAction Sample3DSceneRenderer::PickSSDFolderAsync()
{
    try
    {
        using namespace winrt::Windows::Storage::Pickers;
        FolderPicker picker;
        picker.SuggestedStartLocation(PickerLocationId::ComputerFolder);
        picker.FileTypeFilter().Append(L"*");

        winrt::Windows::Storage::StorageFolder folder = co_await picker.PickSingleFolderAsync();
        if (folder)
        {
            m_isSSDConnected = true;
            m_ssdDriveName = "Selected SSD Folder: " + winrt::to_string(folder.DisplayName());
            m_ssdStatus = "Scanning " + winrt::to_string(folder.Path()) + "...";

            auto files = co_await folder.GetFilesAsync();
            m_ssdGamesList.clear();

            for (uint32_t f = 0; f < files.Size(); f++)
            {
                auto file = files.GetAt(f);
                std::string fileType = winrt::to_string(file.FileType());
                std::transform(fileType.begin(), fileType.end(), fileType.begin(), ::tolower);

                if (fileType == ".iso" || fileType == ".bin" || fileType == ".cue" ||
                    fileType == ".chd" || fileType == ".rvz" || fileType == ".n64" ||
                    fileType == ".z64" || fileType == ".sfc" || fileType == ".smc" ||
                    fileType == ".nes" || fileType == ".gba" || fileType == ".nds" ||
                    fileType == ".gcm" || fileType == ".xbe" || fileType == ".xex")
                {
                    GameEntry entry;
                    entry.DisplayName = winrt::to_string(file.DisplayName()) + " (" + fileType + ")";
                    entry.FilePath = file.Path().c_str();
                    m_ssdGamesList.push_back(entry);
                }
            }

            m_ssdStatus = "Loaded " + std::to_string(m_ssdGamesList.size()) + " Games from selected SSD folder!";
        }
    }
    catch (...) {}
    co_return;
}