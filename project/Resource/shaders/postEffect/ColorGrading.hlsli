float3 ApplyColorGrading(
    float3 color,
    float exposure,
    float contrast,
    float saturation,
    float temperature,
    float tint,
    float3 colorFilter
)
{
    // Exposure (露出)
    color *= pow(2.0f, exposure);

    // 2. White Balance (色温度・色合い)
    // temperature: +で暖色(赤・黄寄り), -で寒色(青寄り)
    // tint: +でマゼンタ寄り, -でグリーン寄り
    float3 wb = float3(
        1.0f + temperature * 0.1f + tint * 0.05f,
        1.0f - tint * 0.1f,
        1.0f - temperature * 0.1f + tint * 0.05f
    );
    color *= wb;

    // 3. Color Filter (全体の色味乗算)
    color *= colorFilter;

    // 4. Contrast (コントラスト: 0.5を中心に強弱をつける)
    color = (color - 0.5f) * contrast + 0.5f;

    // 5. Saturation (彩度)
    float luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    color = lerp(float3(luma, luma, luma), color, saturation);

    return saturate(color);
}