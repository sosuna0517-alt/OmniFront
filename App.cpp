#include "pch.h"
#include "App.h"
#include "OmniFrontMain.h"
#include "Common/DeviceResources.h"

using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::Foundation;

namespace OmniFront
{
    winrt::Windows::ApplicationModel::Core::IFrameworkView App::CreateView()
    {
        return *this;
    }

    void App::Initialize(CoreApplicationView const& applicationView)
    {
    }

    void App::SetWindow(CoreWindow const& window)
    {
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

        // Master application loop
        while (!m_windowClosed)
        {
            dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);

            if (m_main)
            {
                m_main->Update();
                if (m_main->Render())
                {
                    // DirectX 12 presentation will be triggered here
                    // m_swapChain->Present(1, 0); 
                }
            }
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
