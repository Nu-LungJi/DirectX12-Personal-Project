Texture2D<float4> AlbedoTexture   : register(t0);
Texture2D<float4> NormalTexture   : register(t1);
Texture2D<float4> MaterialTexture : register(t2);
Texture2D<float>  DepthTexture    : register(t3);

cbuffer LightingBuffer : register(b0)
{
    row_major float4x4 InverseViewProjection;
    float4 CameraPosition;
    float4 LightDirectionIntensity;
    float4 LightColorAmbient;

    float4 Point0PositionRange;
    float4 Point0ColorIntensity;
    float4 Point1PositionRange;
    float4 Point1ColorIntensity;
};

struct VSOutput
{
    float4 Position : SV_Position;
};

VSOutput VSMain(uint VertexID : SV_VertexID)
{
    VSOutput Output;

    float2 UV = float2(
        (VertexID << 1) & 2,
        VertexID & 2);

    Output.Position = float4(
        UV.x * 2.f - 1.f,
        1.f - UV.y * 2.f,
        0.f, 1.f);

    return Output;
}

float3 SafeNormalize(float3 Value)
{
    return Value * rsqrt(max(dot(Value, Value), 0.00000001f));
}

float3 ReconstructWorldPosition(float2 UV, float Depth)
{
    float4 ClipPosition = float4(
        UV.x * 2.f - 1.f,
        1.f - UV.y * 2.f,
        Depth,
        1.f);

    float4 WorldPosition =
        mul(ClipPosition, InverseViewProjection);

    return WorldPosition.xyz / WorldPosition.w;
}

float3 EvaluateDirectLight(
    float3 N, float3 V, float3 L, float3 Radiance,
    float3 Albedo, float Metallic, float Roughness)
{
    float NdotL = saturate(dot(N, L));
    if (NdotL <= 0.f || dot(N, V) <= 0.f)
        return 0.f;

    float3 H = SafeNormalize(L + V);
    float NdotH = saturate(dot(N, H));
    float Shininess = max(2.f / (Roughness * Roughness) - 2.f, 1.f);

    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), Albedo, Metallic);
    float3 Diffuse = Albedo * (1.f - Metallic) / 3.14159265f;
    float3 Specular =
        F0 * ((Shininess + 8.f) / (8.f * 3.14159265f))
           * pow(NdotH, Shininess);

    return (Diffuse + Specular) * Radiance * NdotL;
}

float3 EvaluatePointLight(
    float4 PositionRange, float4 ColorIntensity,
    float3 Position, float3 N, float3 V,
    float3 Albedo, float Metallic, float Roughness)
{
    float Range = PositionRange.w;
    if (Range <= 0.f || ColorIntensity.w <= 0.f)
        return 0.f;

    float3 ToLight = PositionRange.xyz - Position;
    float DistanceSq = dot(ToLight, ToLight);
    if (DistanceSq >= Range * Range)
        return 0.f;

    float3 L = SafeNormalize(ToLight);

    // 범위 끝에서 0이 되는 감쇠. 중심 근처의 밝기도 유한하게 유지한다.
    float Fade = saturate(1.f - DistanceSq / (Range * Range));
    float Attenuation = Fade * Fade / (1.f + DistanceSq);
    float3 Radiance = ColorIntensity.rgb * ColorIntensity.w * Attenuation;

    return EvaluateDirectLight(
        N, V, L, Radiance, Albedo, Metallic, Roughness);
}

float4 PSMain(VSOutput Input) : SV_Target0
{
    int2 Pixel = int2(Input.Position.xy);
    float Depth = DepthTexture.Load(int3(Pixel, 0));

    if (Depth >= 1.f)
        return float4(0.f, 0.f, 0.f, 1.f);

    uint Width, Height;
    DepthTexture.GetDimensions(Width, Height);

    float2 UV = Input.Position.xy / float2(Width, Height);

    float3 Position = ReconstructWorldPosition(UV, Depth);
    float3 Albedo = AlbedoTexture.Load(int3(Pixel, 0)).rgb;
    float3 Normal = SafeNormalize(
        NormalTexture.Load(int3(Pixel, 0)).xyz);

    float3 Material = saturate(
        MaterialTexture.Load(int3(Pixel, 0)).rgb);

    float Metallic = Material.r;
    float Roughness = max(Material.g, 0.04f);
    float AO = Material.b;

    float3 V = SafeNormalize(CameraPosition.xyz - Position);

    float3 Lighting =
        Albedo * (1.f - Metallic) * LightColorAmbient.w * AO;

    if (LightDirectionIntensity.w > 0.f)
    {
        float3 L = SafeNormalize(-LightDirectionIntensity.xyz);
        float3 Radiance = LightColorAmbient.rgb * LightDirectionIntensity.w;

        Lighting += EvaluateDirectLight(
            Normal, V, L, Radiance, Albedo, Metallic, Roughness);
    }

    Lighting += EvaluatePointLight(
        Point0PositionRange, Point0ColorIntensity,
        Position, Normal, V, Albedo, Metallic, Roughness);

    Lighting += EvaluatePointLight(
        Point1PositionRange, Point1ColorIntensity,
        Position, Normal, V, Albedo, Metallic, Roughness);

    return float4(Lighting, 1.f);
}