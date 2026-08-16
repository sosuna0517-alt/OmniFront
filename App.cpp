#include "pch.h"
#include "App.h"
#include "OmniFrontMain.h"
#include "Common/DeviceResources.h"
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include "imgui.h"

using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::System;
using namespace winrt::Windows::Foundation;

namespace OmniFront
{
    static void SetupXboxInputHooks(CoreWindow const& window)
    {
        auto handleKey = [](VirtualKey key, bool isDown)
        {
            ImGuiIO& io = ImGui::GetIO();
            switch (key)
            {
            // Xbox Face Buttons & Navigation Keys
            case VirtualKey::GamepadA:
            case VirtualKey::Accept:
            case VirtualKey::Space:
                io.AddKeyEvent(ImGuiKey_GamepadFaceDown, isDown);
                break;

            case VirtualKey::GamepadB:
            case VirtualKey::Cancel:
            case VirtualKey::Escape:
                io.AddKeyEvent(ImGuiKey_GamepadFaceRight, isDown);
                break;

            case VirtualKey::GamepadX:
                io.AddKeyEvent(ImGuiKey_GamepadFaceLeft, isDown);
                break;

            case VirtualKey::GamepadY:
                io.AddKeyEvent(ImGuiKey_GamepadFaceUp, isDown);
                break;

            // D-Pad Directional Keys
            case VirtualKey::GamepadDPadUp:
            case VirtualKey::Up:
                io.AddKeyEvent(ImGuiKey_GamepadDpadUp, isDown);
                break;
            case VirtualKey::GamepadDPadDown:
            case VirtualKey::Down:
                io.AddKeyEvent(ImGuiKey_GamepadDpadDown, isDown);
                break;
            case VirtualKey::GamepadDPadLeft:
            case VirtualKey::Left:
                io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, isDown);
                break;
            case VirtualKey::GamepadDPadRight:
            case VirtualKey::Right:
                io.AddKeyEvent(ImGuiKey_GamepadDpadRight, isDown);
                break;

            // Bumpers & Menu Keys
            case VirtualKey::GamepadLeftShoulder:
                io.AddKeyEvent(ImGuiKey_GamepadL1, isDown);
                break;
            case VirtualKey::GamepadRightShoulder:
                io.AddKeyEvent(ImGuiKey_GamepadR1, isDown);
                break;
            case VirtualKey::GamepadMenu:
                io.AddKeyEvent(ImGuiKey_GamepadStart, isDown);
                break;
            case VirtualKey::GamepadView:
                io.AddKeyEvent(ImGuiKey_GamepadBack, isDown);
                break;
            default:
                break;
            }
        };

        window.KeyDown([handleKey](CoreWindow const&, KeyEventArgs const& args)
        {
            handleKey(args.VirtualKey(), true);
            args.Handled(true); // Prevents Xbox OS from swallowing or misrouting controller buttons
        });

        window.KeyUp([handleKey](CoreWindow const&, KeyEventArgs const& args)
        {
            handleKey(args.VirtualKey(), false);
            args.Handled(true); // Prevents Xbox OS from swallowing or misrouting controller buttons
        });
    }

    winrt::Windows::ApplicationModel::Core::IFrameworkView App::CreateView()
    {
        return *this;
    }

    void App::Initialize(CoreApplicationView const& applicationView)
    {
    }

    void App::SetWindow(CoreWindow const& window)
    {
        // Disable Xbox virtual mouse pointer mode so raw controller events reach the app
        window.PointerCursor(nullptr);

        // Register CoreWindow Xbox Input Hooks with args.Handled(true)
        SetupXboxInputHooks(window);

        window.Closed([this](auto&&, auto&&)
        {
            m_windowClosed = true;
        });

        auto deviceResources = std::make_shared<DX::DeviceResources>();
        deviceResources->SetWindow(window);

        // Elevated to class member to persist the game loop
        m_main = std::make_unique<OmniFrontMain>();
        m_main->CreateRenderers(deviceResources);

        window.Activate();
    }

    void App::Load(winrt::hstring const& entryPoint)
    {
    }

    void App::Run()
    {
        CoreWindow window = CoreWindow::GetForCurrentThread();
        CoreDispatcher dispatcher = window.Dispatcher();

        try
        {
            // Master application loop
            while (!m_windowClosed)
            {
                dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);

                if (m_main)
                {
                    m_main->Update();
                    m_main->Render();
                }
            }
        }
        catch (winrt::hresult_error const& ex)
        {
            OutputDebugStringW(ex.message().c_str());
        }
        catch (...)
        {
            OutputDebugStringW(L"Unhandled exception in App::Run\n");
        }
    }

    void App::Uninitialize()
    {
    }
}

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    CoreApplication::Run(winrt::make<OmniFront::App>());
    return 0;
}
