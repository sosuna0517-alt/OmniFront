// The emulator frame texture
Texture2D    g_texture : register(t0);
// The sampler (configured in C++ for point or bilinear filtering)
SamplerState g_sampler : register(s0);

struct PixelShaderInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float4 main(PixelShaderInput input) : SV_TARGET
{
    // Sample the emulator texture at the given UV coordinate
    return g_texture.Sample(g_sampler, input.uv);
}
