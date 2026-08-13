struct VertexShaderInput
{
    float3 pos : POSITION;
    float2 uv : TEXCOORD0;
};

struct PixelShaderInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

// Maps our quad directly to the screen without 3D camera math
PixelShaderInput main(VertexShaderInput input)
{
    PixelShaderInput output;
    output.pos = float4(input.pos, 1.0f);
    output.uv = input.uv;
    return output;
}
