#pragma once

#include <d3d12.h>
#include <dxgi1_6.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.Graphics.Display.h>

// Fixes the ComPtr mapping errors by converting WRL to modern C++/WinRT com_ptr
#include <winrt/base.h> 
