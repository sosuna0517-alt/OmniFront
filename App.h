#pragma once
#include "pch.h"

#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.UI.Core.h>
#include "OmniFrontMain.h"

namespace OmniFront
{
    struct App : winrt::implements<App,
        winrt::Windows::ApplicationModel::Core::IFrameworkViewSource,
        winrt::Windows::ApplicationModel::Core::IFrameworkView>
    {
        App() = default;

        winrt::Windows::ApplicationModel::Core::IFrameworkView CreateView();

        void Initialize(winrt::Windows::ApplicationModel::Core::CoreApplicationView const& applicationView);
        void SetWindow(winrt::Windows::UI::Core::CoreWindow const& window);
        void Load(winrt::hstring const& entryPoint);
        void Run();
        void Uninitialize();

    private:
        std::unique_ptr<OmniFrontMain> m_main;
        bool m_windowClosed = false;
    };
}
