// gauge.x selects disabled (0), circular (1), or horizontal bar (2).
float RadialGaugeCoverage(float2 uv, float4 gauge, float sweepDegrees, float direction)
{
    if (gauge.x < 0.5f) return 1.0f;
    float progress = saturate(gauge.y);
    if (gauge.x > 1.5f)
    {
        if (progress <= 0.0f) return 0.0f;
        float2 pixel = max(fwidth(uv), 0.0001f);
        float heightMask = saturate(0.5f + (0.5f * gauge.z - abs(uv.y - 0.5f)) / pixel.y);
        float fill = progress >= 1.0f ? 1.0f : saturate(0.5f + (progress - uv.x) / pixel.x);
        return heightMask * fill;
    }
    float sweep = radians(clamp(sweepDegrees, 0.0f, 360.0f)) * progress;
    if (sweep <= 0.0f) return 0.0f;
    float2 p = (uv - 0.5f) * 2.0f;
    float radius = length(p);
    float edge = max(fwidth(radius), 0.0001f);
    float inner = clamp(gauge.z, 0.0f, 0.99f);
    float ring = 1.0f - smoothstep(1.0f - edge, 1.0f + edge, radius);
    if (inner > 0.0f) ring *= smoothstep(inner - edge, inner + edge, radius);
    const float twoPi = 6.28318530718f;
    if (sweep >= twoPi - 0.00001f) return ring;
    float angle = atan2(p.x, -p.y);
    float relative = frac((angle - radians(gauge.w)) * direction / twoPi + 1.0f) * twoPi;
    float angleEdge = max(fwidth(relative), 0.0001f);
    return ring * (1.0f - smoothstep(sweep - angleEdge, sweep + angleEdge, relative));
}
