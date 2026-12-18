// Custom material node. See EMark in UBossDeckPatternComponent::DrawWarning.
// UV padding keeps the feather outside the exact combat boundary.
float outer = BoundsCm.x;
float inner = BoundsCm.y;
float angle = BoundsCm.z;
float t = saturate(Phase.x);
float hit = Phase.y;
int mode = (int)round(Phase.z);
bool lane = mode == 2;
float2 halfSize = lane ? float2(outer * 0.5, inner) : float2(outer, outer);
float2 p = (UV - 0.5) * (halfSize + 12.0) * 2.0;
float r = length(p);
float phi = atan2(p.y, p.x + 0.00001);
float aa = clamp(length(fwidth(p)) * 0.5, 0.65, 3.0);
float d = r - outer;
float wave = r - lerp(inner, outer, t);
float accent = 0.0;
float fill = 0.14 + 0.12 * t;
float life = 1.0;
float3 ink = Ink.rgb;
if (lane)
{
    float2 q = abs(p) - halfSize;
    d = max(q.x, q.y);
    float along = p.x + halfSize.x;
    wave = along - outer * t + abs(p.y);
    // A single moving chevron indicates direction, short fletchings stay fixed.
    float inset = abs(frac((along + abs(p.y)) / 92.0) - 0.5) * 92.0;
    accent = 0.42 * (1.0 - smoothstep(1.0, 2.0 + aa, inset)) * smoothstep(6.0, 18.0, abs(p.y));
    if (hit > 0.5) return float4(0, 0, 0, 0); // Server-clipped trail takes over.
}
else if (mode == 1 || mode == 3)
{
    d = max(d, abs(p.y) * cos(angle) - p.x * sin(angle));
    if (mode == 3)
    {
        // The guard forms a brace, distinct from the advancing counter.
        wave = r - outer + 12.0;
        fill *= 0.58;
        accent = smoothstep(outer - 34.0, outer - 18.0, r) * 0.46;
    }
}
else if (mode == 0 && inner > 0.0)
{
    d = max(d, inner - r);
    float notch = abs(frac(phi * 2.5464791 + 0.5) - 0.5);
    accent = (1.0 - smoothstep(0.01, 0.05, notch)) * smoothstep(-19.0, -5.0, d) * 0.86;
}
else if (mode == 0)
{
    // Delayed wake winds inward, then cuts outward.
    wave = r - outer * lerp(1.0 - t, t, hit);
    float cut = abs(abs(p.y) - abs(p.x) * 0.59);
    accent = (1.0 - smoothstep(0.0, 2.0 + aa, cut)) * (1.0 - smoothstep(40.0, 82.0, r));
}
else
{
    float arc = frac(phi / 6.2831853 + 1.0);
    float radius = outer - 3.0;
    float band = 2.0;
    float mask = 1.0;
    if (mode == 4)
    {
        radius *= 0.69 + 0.31 * t;
        mask = smoothstep(0.15, 0.5, frac(arc * 2.0 - t * 0.44));
        life = 1.0 - smoothstep(0.38, 1.0, t);
    }
    else if (mode == 5)
    {
        // Two converging blades mark the true landing.
        float blade = abs(abs(p.y) - 0.64 * abs(p.x));
        accent = (1.0 - smoothstep(1.0, 3.0 + aa, blade)) * (1.0 - smoothstep(20.0, 56.0, r));
        mask = smoothstep(0.16, 0.25, frac(arc * 4.0 + 0.2));
        radius *= 1.0 - 0.28 * t;
    }
    else
    {
        mask = 1.0 - smoothstep(1.0 - t - 0.008, 1.0 - t, arc);
        if (mode == 7) mask *= smoothstep(0.07, 0.10, frac(arc * 3.0));
    }
    float stroke = 1.0 - smoothstep(band - aa, band + aa, abs(r - radius));
    return float4(ink, saturate(stroke * mask + accent) * life);
}
float inside = 1.0 - smoothstep(-aa, aa, d);
float edge = 1.0 - smoothstep(1.55 - aa, 1.55 + aa, abs(d));
float pulse = exp2(-abs(wave) * lerp(0.19, 0.085, hit));
float rim = exp2(-abs(d) * 0.115);
float warning = inside * (fill + 0.45 * pulse + accent) + 0.56 * edge + 0.31 * rim;
float flash = inside * (0.22 + pulse) + 0.52 * edge;
float hot = saturate(hit * 0.8 + edge * 0.35 + pulse * 0.38);
float3 color = lerp(ink * (0.32 + 0.68 * max(pulse, rim)), float3(3.1, 1.63, 0.55), hot);
if (mode == 3) color = ink * (0.42 + 0.58 * max(pulse, rim));
return float4(color, saturate(lerp(warning, flash, hit)) * (1.0 - hit * smoothstep(0.06, 1.0, t)));
