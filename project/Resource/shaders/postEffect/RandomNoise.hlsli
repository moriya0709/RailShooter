float4 RandomNoise(float2 uv, float time, float intensity)
{
    // 0.0 ～ 1.0 のランダム値を生成
    float noiseValue = frac(sin(dot(uv + frac(time), float2(12.9898f, 78.233f))) * 43758.5453123f);
    
    // -1.0 ～ 1.0 に変換して強さを掛ける（明るさの偏りを防ぐ）
    noiseValue = (noiseValue * 2.0f - 1.0f) * intensity;
    
    // 加算時に元のアルファ値を変えないよう A は 0.0f にする
    return float4(noiseValue, noiseValue, noiseValue, 0.0f);
}