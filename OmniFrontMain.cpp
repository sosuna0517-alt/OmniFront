#include "pch.h"
#include "OmniFrontMain.h"
#include "Common/DirectXHelper.h"

using namespace OmniFront;
using namespace winrt::Windows::Foundation;

#include <memory>
#include <winrt/Windows.System.Threading.h>

extern void (*retro_run_fn)(void);

OmniFrontMain::OmniFrontMain()
{
    m_timer.ResetElapsedTime();
}

void OmniFrontMain::CreateRenderers(const std::shared_ptr<DX::DeviceResources>& deviceResources)
{
    m_sceneRenderer = std::unique_ptr<Sample3DSceneRenderer>(new Sample3DSceneRenderer(deviceResources));
    OnWindowSizeChanged();
}

void OmniFrontMain::Update()
{
    m_timer.Update([&]()
    {
        if (m_sceneRenderer)
        {
            m_sceneRenderer->Update(m_timer);
        }

        if (retro_run_fn != nullptr) 
        {
            retro_run_fn();
        }
    });
}

bool OmniFrontMain::Render()
{
    if (m_sceneRenderer)
    {
        m_sceneRenderer->Render();
        return true;
    }

    return false;
}

void OmniFrontMain::OnWindowSizeChanged()
{
    if (m_sceneRenderer) m_sceneRenderer->CreateWindowSizeDependentResources();
}

void OmniFrontMain::OnSuspending()
{
    if (m_sceneRenderer) m_sceneRenderer->SaveState();
}

void OmniFrontMain::OnResuming()
{
}

void OmniFrontMain::OnDeviceRemoved()
{
    if (m_sceneRenderer) m_sceneRenderer->SaveState();
    m_sceneRenderer = nullptr;
}
