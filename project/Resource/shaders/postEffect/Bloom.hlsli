// Pass:1
float4 BloomHighBrightness(float4 color, float bloomThreshold)
{
    float brightness = dot(color.rgb, float3(0.2126f, 0.7152f, 0.0722f));
        
    if (brightness > bloomThreshold)
    {
        return color;
    }
    else
    {
        // below the threshold
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
}

// Pass:2&3
float4 BloomGaussianBlur(
float bloomBlurRadius, 
int gPassId,
float2 uv,
Texture2D<float4> gCurrentTexture,
Texture2D<float4> gBloom3Texture,
SamplerState gSampler)
{
    uint width, height;
    gCurrentTexture.GetDimensions(width, height);
    
    // Texel Size
    float2 texelSize;
    if (width > 0 && height > 0)
        texelSize = 1.0f / float2(width, height);
    else
        texelSize = float2(0.001f, 0.001f);

    // Direction(gPassId = 2:x, gPassId = 3:y)
    float2 direction;
    if (gPassId == 2)
        direction = float2(1.0f, 0.0f);
    else
        direction = float2(0.0f, 1.0f);

    // The original 5-tap kernel is accurate at its intended spacing. Stretching
    // those same taps across a larger radius leaves unsampled gaps.
    float offset[3] = { 0.0, 1.384615, 3.230769 };
    float weight[3] = { 0.227027, 0.316216, 0.070270 };

    float radius = clamp(bloomBlurRadius, 0.0f, 10.0f);
    if (radius <= 1.0f)
    {
        float3 result = gCurrentTexture.Sample(gSampler, uv).rgb * weight[0];
        for (int i = 1; i < 3; i++)
        {
            float2 uvOffset = direction * texelSize * offset[i] * radius;
            result += gCurrentTexture.Sample(gSampler, saturate(uv + uvOffset)).rgb * weight[i];
            result += gCurrentTexture.Sample(gSampler, saturate(uv - uvOffset)).rgb * weight[i];
        }
        return float4(result, 1.0f);
    }

    // Sample every texel in the wider Gaussian. Linear filtering combines each
    // adjacent pair into one fetch on either side of the centre.
    float sigma = 1.7f * radius;
    float inverseTwoSigmaSquared = 0.5f / (sigma * sigma);
    int maxOffset = min((int)ceil(3.230769f * radius), 33);
    float3 result = gCurrentTexture.Sample(gSampler, uv).rgb;
    float totalWeight = 1.0f;
    [loop]
    for (int i = 1; i <= maxOffset; i += 2)
    {
        float first = (float)i;
        float second = first + 1.0f;
        float firstWeight = exp(-first * first * inverseTwoSigmaSquared);
        float secondWeight = i + 1 <= maxOffset
            ? exp(-second * second * inverseTwoSigmaSquared) : 0.0f;
        float pairWeight = firstWeight + secondWeight;
        float pairOffset = first + secondWeight / pairWeight;
        float2 uvOffset = direction * texelSize * pairOffset;
        result += gCurrentTexture.Sample(gSampler, saturate(uv + uvOffset)).rgb * pairWeight;
        result += gCurrentTexture.Sample(gSampler, saturate(uv - uvOffset)).rgb * pairWeight;
        totalWeight += 2.0f * pairWeight;
    }
    return float4(result / totalWeight, 1.0f);
}

float3 BloomComposite(
float4 color,
float bloomIntensity,
float2 uv,
Texture2D<float4> gBloom1Texture,
Texture2D<float4> gBloom2Texture,
Texture2D<float4> gBloom3Texture,
SamplerState gSampler)
{
    float3 b1 = gBloom1Texture.Sample(gSampler, uv).rgb * 1.0f;
    float3 b2 = gBloom2Texture.Sample(gSampler, uv).rgb * 0.4f;
    float3 b3 = gBloom3Texture.Sample(gSampler, uv).rgb * 0.2f;

    float3 totalBloom = b1 + b2 + b3;

    return color.rgb += totalBloom * bloomIntensity;
}
