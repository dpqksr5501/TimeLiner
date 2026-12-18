// Two ripples on the deck and narrow rising motes on crossed planes.
// The client accounts for packet age before setting Born.
float t = saturate((Clock - Born) / max(Lifetime, 0.001));
float fade = (1.0 - smoothstep(0.40, 1.0, t));
float2 p = 2.0 * UV - 1.0;
float3 foam = float3(0.28, 1.95, 2.55);
float3 gold = float3(3.8, 1.95, 0.54);
if (Vertical < 0.5)
{
    float r = length(p);
    float a = atan2(p.y, p.x + 0.00001);
    float radius = 0.28 + 0.665 * (1.0 - pow(1.0 - t, 3.0));
    float width = max(0.009, fwidth(r));
    float wave = 1.0 - smoothstep(width, 2.4 * width, abs(r - radius));
    float echo = 1.0 - smoothstep(0.008, 0.017 + width, abs(r - 0.74 * radius));
    float glint = smoothstep(0.25, 0.52, cos(12.0 * a + t * 4.0));
    float halo = exp(-10.0 * abs(r - radius * 0.86)) * 0.35;
    return (foam * (wave + halo) + gold * echo * glint) * fade * (1.0 - smoothstep(0.95, 1.0, r));
}
float column = UV.x * 19.0;
float id = floor(column) + Vertical * 29.0;
float rnd = frac(sin(id * 71.49) * 4375.71);
float stage = saturate(t * 1.27 - rnd * 0.32);
float height = stage * (0.52 + frac(rnd * 13.7) * 0.44);
float dx = abs(frac(column) - 0.5 - 0.27 * sin(id + 4.0 * stage));
float dy = abs(1.0 - UV.y - height);
float mote = saturate(1.0 - dx * 9.0 - dy * (19.0 + rnd * 24.0));
float veil = exp(-10.0 * abs(1.0 - UV.y - 0.22 * t)) * 0.085;
return (lerp(foam, gold, step(0.49, rnd)) * mote * 1.9 + foam * veil)
    * fade * (1.0 - smoothstep(0.54, 0.97, abs(p.x)));
