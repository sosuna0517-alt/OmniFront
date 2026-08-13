#pragma once

#include "Common\StepTimer.h"
#include "Common\DeviceResources.h"
#include "Content\Sample3DSceneRenderer.h"

namespace OmniFront
{
    class OmniFrontMain
    {
    public:
        OmniFrontMain();
        void CreateRenderers(const std::shared_ptr<DX::DeviceResources>& deviceResources);
        void Update();
        bool Render();

        void OnWindowSizeChanged();
        void OnSuspending();
        void OnResuming();
        void OnDeviceRemoved();

    private:
        std::unique_ptr<Sample3DSceneRenderer> m_sceneRenderer;
        DX::StepTimer m_timer;
    };
}
