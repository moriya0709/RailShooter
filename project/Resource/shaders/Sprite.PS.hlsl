#include "Sprite.hlsli"

#include "RadialGauge.hlsli"

struct Material
{
    float4 color;
    int enableLighting;
    float3 pad1;
    float4x4 uvTransform;
    float3 emissive;
    float pad2;
    float4 gauge;
    float gaugeSweep;
    float gaugeDirection;
    float2 gaugePadding;
};

ConstantBuffer<Material> gMaterial : register(b0);
Texture2D<float32_t4> gTexture : register(t0);
SamplerState gSampler : register(s0);

PixelShaderOutput main(VertexShaderOutput input)
{
    PixelShaderOutput output;
    float4 transformedUV = mul(float32_t4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    float32_t4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);
    if (gMaterial.gauge.x > 0.5f)
    {
        textureColor = float4(1.0f, 1.0f, 1.0f, RadialGaugeCoverage(input.texcoord, gMaterial.gauge, gMaterial.gaugeSweep, gMaterial.gaugeDirection));
    }
    
    output.color = gMaterial.color * textureColor;
    output.color.rgb += gMaterial.emissive * output.color.a;
    if (output.color.a == 0.0f)
    {
        discard;
    }
    
    return output;
}
