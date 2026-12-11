//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef LIT_PASS_ADD
#define LIT_PASS_BASE
#endif // !LIT_PASS_ADD

#include "../Lit.slangh"
#include "../Bindings.slangh"
#include "../Model.slangh"
#include "../Camera.slangh"
#include "../Scene.slangh"
#include "../Fog.slangh"
#include "../Dither.slangh"

struct VertexInput_t
{
    [vk::location(0)] float3 position : POSITION;
    [vk::location(1)] float3 normal : NORMAL;
    [vk::location(2)] float2 texCoord : TEXCOORD0;
    [vk::location(3)] float4 color : COLOR0;
};

struct VertexOutput_t
{
    float4 position : SV_Position;
    [vk::location(0)] float3 worldPos : TEXCOORD0;
    [vk::location(1)] float3 normal : TEXCOORD1;
    [vk::location(2)] float3 color : TEXCOORD2;
    [vk::location(3)] float4 lightSpacePos : TEXCOORD3;
#ifdef CF_LIT_TEXTURED
    [vk::location(4)] float2 texCoord : TEXCOORD4;
#endif // CF_LIT_TEXTURED
};

[shader("vertex")]
VertexOutput_t vertMain(VertexInput_t input)
{
    VertexOutput_t output;
    float4 worldPos = mul(float4(input.position, 1.0), g_Model);
    output.worldPos = worldPos.xyz;
    output.lightSpacePos = mul(float4(worldPos.xyz, 1.0), g_LightSpaceMatrix);
    output.normal = normalize(mul(input.normal, (float3x3)g_Model));
    output.color = input.color.rgb;
#ifdef CF_LIT_TEXTURED
    output.texCoord = input.texCoord;
#endif // CF_LIT_TEXTURED
    output.position = mul(float4(input.position, 1.0), g_MVP);

    return output;
}

[vk::binding(4, 0)] cbuffer SmoothnessParams
{
    float Smoothness;
};
[vk::binding(5, 0)] cbuffer MetallicParams
{
    float Metallic;
};
#ifdef CF_LIT_CUTOUT
[vk::binding(6, 0)] cbuffer CutoffParams
{
    float Cutoff;
};
#endif // CF_LIT_CUTOUT
#ifdef CF_LIT_TEXTURED
[vk::binding(0, 0)] uniform Sampler2D AlbedoMap;
#endif // CF_LIT_TEXTURED

[shader("fragment")]
float4 fragMain(
    VertexOutput_t input,
    bool isFrontFace : SV_IsFrontFace) : SV_Target
{
    float3 normal = normalize(input.normal);
    if (!isFrontFace)
    {
        normal = -normal;
    }
    float3 viewDir = normalize(g_CameraPos.xyz - input.worldPos);

    float smoothness = clamp(Smoothness, 0.0, 1.0);
    if (Smoothness == 0.0 && Metallic == 0.0)
    {
        smoothness = 0.5;
    }

#ifdef CF_LIT_TEXTURED
    float4 albedoSample = AlbedoMap.Sample(input.texCoord);
#ifdef CF_LIT_CUTOUT
    float cutoff = Cutoff;
    if (cutoff == 0.0)
    {
        cutoff = 0.5;
    }
    if (albedoSample.a < cutoff)
    {
        discard;
    }
#endif // CF_LIT_CUTOUT
    float3 albedo_srgb = input.color * albedoSample.rgb;
#else // CF_LIT_TEXTURED
    float3 albedo_srgb = input.color;
#endif // !CF_LIT_TEXTURED
    float3 finalColor = GetStandardLighting(
        input.worldPos,
        input.lightSpacePos,
        normal,
        viewDir,
        smoothness,
        Metallic,
        albedo_srgb,
        input.position.xy);

#ifdef LIT_PASS_BASE
    finalColor = ApplyFog(finalColor, input.worldPos);
    finalColor = Dither(LinearToSRGB(finalColor), input.position.xy);
#else // LIT_PASS_BASE
    finalColor *= 1.0 - ComputeFogFactor(input.worldPos);
#endif // LIT_PASS_BASE

    return float4(finalColor, 1.0);
}