cbuffer TransformBuffer : register(b0)
{
    row_major float4x4 World;
    row_major float4x4 ViewProjection;
    row_major float4x4 WorldInverseTranspose;
};

cbuffer MaterialParams : register(b1) {
    float4 BaseColorFactor;

    float2 UVScale;
    uint   UseBaseColorTexture;
    float  Metallic;

    float  Roughness;
    float  AO;
    uint  UseMetallicRoughnessTexture;
    float MaterialPadding;
};

Texture2D<float4> BaseColorTexture : register(t0);
Texture2D<float4> MetallicRoughnessTexture : register(t1);
SamplerState BaseColorSampler : register(s0);

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
};

struct VSOutput
{
    float4 Position    : SV_Position;
    float3 WorldNormal : NORMAL;
    float2 TexCoord    : TEXCOORD0;
};

struct PSOutput
{
    float4 Albedo   : SV_Target0;
    float4 Normal   : SV_Target1;
    float4 Material : SV_Target2;
};

VSOutput VSMain(VSInput Input)
{
    VSOutput Output;

    const float4 WorldPosition = mul(float4(Input.Position, 1.f), World);

    Output.Position     = mul(WorldPosition, ViewProjection);
    Output.WorldNormal  = mul(Input.Normal, (float3x3)WorldInverseTranspose);
    Output.TexCoord     = Input.TexCoord;
    
    return Output;
}
PSOutput PSMain(VSOutput Input)
{
    PSOutput Output;

    const float2 UV = Input.TexCoord * UVScale;

    float4 Albedo = BaseColorFactor;
    if (UseBaseColorTexture != 0)
        Albedo *= BaseColorTexture.Sample(BaseColorSampler, UV);

    float M = Metallic;
    float R = Roughness;

    if (UseMetallicRoughnessTexture != 0)
    {
        const float4 MR = MetallicRoughnessTexture.Sample(BaseColorSampler, UV);
        M *= MR.b;
        R *= MR.g;
    }

    Output.Albedo   = Albedo;
    Output.Normal   = float4(normalize(Input.WorldNormal), 0.f);
    Output.Material = float4(saturate(M), saturate(R), AO, 0.f);
    return Output;
}