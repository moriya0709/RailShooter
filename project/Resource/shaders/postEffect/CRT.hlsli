// 1. Barrel distortion (UV warping)
float2 CRTDistortUV(float2 uv, float curvature)
{
    // Convert UV from [0, 1] to [-1, 1]
    float2 centered = uv * 2.0f - 1.0f;
    float2 offset = centered.yx * curvature;
    centered = centered + centered * offset * offset;
    // Convert back to [0, 1]
    return centered * 0.5f + 0.5f;
}

// 2. Scanlines, Vignette, and Border Mask
float3 ApplyCRTPost(
    float3 color,
    float2 uv,
    float scanlineIntensity,
    float scanlineCount,
    float vignetteStrength,
    float time
)
{
    // Mask out pixels outside [0, 1] after distortion
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }

    // Scanlines (horizontal dark lines)
    float scanline = sin(uv.y * scanlineCount * 3.14159265f * 2.0f);
    scanline = (scanline * 0.5f + 0.5f); // [0, 1]
    color *= lerp(1.0f, scanline, scanlineIntensity);

    // Subtle CRT flicker
    float flicker = 1.0f + sin(time * 60.0f) * 0.015f;
    color *= flicker;

    // Rounded corner vignette
    float2 vigUV = uv * (1.0f - uv.yx);
    float vig = vigUV.x * vigUV.y * 15.0f;
    vig = pow(saturate(vig), vignetteStrength);
    color *= vig;

    return color;
}