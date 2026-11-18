cbuffer Camera : register(b0, space1)
{
    float4x4 View;
    float4 CameraPosition;
    float4 Projection;
    float4 OriginScale;
};

struct Input
{
    float3 Position : TEXCOORD0;
    float3 Normal : TEXCOORD1;
    float2 UV : TEXCOORD2;
};

struct Output
{
    float3 Position : TEXCOORD0;
    float3 Normal : TEXCOORD1;
    float2 UV : TEXCOORD2;
    float WorldDepth : TEXCOORD3;
    float4 ClipPosition : SV_Position;
};

Output main(Input input)
{
    Output output;
    float3 world = OriginScale.xyz + (input.Position - OriginScale.xyz) * OriginScale.w;
    float3 delta = world - CameraPosition.xyz;
    float3 position = mul(View, float4(delta, 0)).xyz;
    output.Position = position;
    output.Normal = mul(View, float4(input.Normal, 0)).xyz;
    output.UV = input.UV;
    output.WorldDepth = world.z;
    // Left-handed camera, with depth in [0, 1] on all SDL_GPU backends.
    output.ClipPosition = float4(position.xy * Projection.xy,
                                position.z * Projection.z + Projection.w, position.z);
    return output;
}
