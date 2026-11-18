Texture2D Image : register(t0, space2);
SamplerState ImageSampler : register(s0, space2);

cbuffer Material : register(b0, space3)
{
    float4 Tint;
    float4 FogColor;
    float4 RimColor;
    float4 Surface; // fog start, fog end, glow boost, surface: flat/metal/glow
    float4 Effect;  // time * frequency, brightness fade, near, far
};

struct Input
{
    float3 Position : TEXCOORD0;
    float3 Normal : TEXCOORD1;
    float2 UV : TEXCOORD2;
    float WorldDepth : TEXCOORD3;
};

float4 main(Input input) : SV_Target0
{
    // D3D12 may clamp depth even with depth clipping enabled. Explicitly
    // discard outside the camera range to keep all backends consistent.
    clip(input.Position.z - Effect.z);
    clip(Effect.w - input.Position.z);
    float distance = max(length(input.Position), 0.000001);
    float fog = Surface.w == 0 ? 0 : saturate((distance - Surface.x) / (Surface.y - Surface.x));
    float pulse = Surface.w == 2
        ? (.15 * sin(input.WorldDepth * .25 + Effect.x) + .45) * Surface.z : 1;
    float rim = Surface.w == 1
        ? pow(1 - max(0, dot(normalize(input.Normal), -input.Position / distance)), 4) : 0;
    float3 base = Image.Sample(ImageSampler, input.UV).rgb
                * saturate(Tint.rgb * ((1 - fog) * pulse * Effect.y));
    float3 light = saturate((RimColor.rgb * (rim * (1 - fog)) + FogColor.rgb * fog) * Effect.y);
    return float4(base + light, 1);
}
