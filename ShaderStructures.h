#pragma once
#include <DirectXMath.h>

namespace OmniFront
{
    // We no longer need the 3D ModelViewProjection buffer. 
    // We only need X/Y/Z position and U/V texture coordinates.
    struct VertexPositionUV
    {
        DirectX::XMFLOAT3 pos;
        DirectX::XMFLOAT2 uv;
    };
}
