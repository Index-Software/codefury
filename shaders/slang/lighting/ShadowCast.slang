//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "../Scene.slangh"
#include "../Bindings.slangh"

#include "../Model.slangh"
#include "../Wind.slangh"
#include "../Foliage.slangh"

#ifdef CF_TERRAIN
[vk::binding(7, 0)] cbuffer MorphStartParams
{
    float MorphStart;
};
[vk::binding(8, 0)] cbuffer MorphEndParams
{
    float MorphEnd;
};
#endif // CF_TERRAIN
#ifndef CF_TERRAIN
[vk::binding(21, 0)] cbuffer WindParams
{
    float Wind;
};
#ifdef CF_INSTANCED
[vk::binding(29, 0)] cbuffer DistanceFadeParams
{
    float DistanceFade;
};
#endif // CF_INSTANCED
#endif // !CF_TERRAIN

struct VertexInput_t
{
#ifdef CF_TERRAIN
    [vk::location(0)] float4 position : POSITION;
    [vk::location(1)] float4 normal : NORMAL;
#else // CF_TERRAIN
    [vk::location(0)] float3 position : POSITION;
    [vk::location(1)] float3 normal : NORMAL;
    [vk::location(2)] float2 texCoord : TEXCOORD0;
    [vk::location(3)] float4 color : COLOR0;
#ifdef CF_INSTANCED
    [vk::location(5)] float4 instanceRow0 : TEXCOORD2;
    [vk::location(6)] float4 instanceRow1 : TEXCOORD3;
    [vk::location(7)] float4 instanceRow2 : TEXCOORD4;
#endif // CF_INSTANCED
#endif // CF_TERRAIN
};

struct VertexOutput_t
{
    float4 position : SV_Position;
#ifdef CF_SHADOW_CUTOUT
    [vk::location(0)] float2 texCoord : TEXCOORD0;
    [vk::location(1)] float3 worldPos : TEXCOORD1;
#endif // CF_SHADOW_CUTOUT
};

[shader("vertex")]
VertexOutput_t vertMain(VertexInput_t input)
{
    VertexOutput_t output;

#ifdef CF_TERRAIN
    float morphK = 0.0;
    float3 unmorphedWorldPos = mul(
        float4(input.position.xyz, 1.0),
        g_Model).xyz;
    float distance = length(unmorphedWorldPos);
    if (MorphEnd > MorphStart)
    {
        morphK = saturate(
            (distance - MorphStart) / (MorphEnd - MorphStart));
    }
    float height = lerp(input.position.y, input.position.w, morphK);
    float3 localPosition = float3(
        input.position.x,
        height,
        input.position.z);
    float4 worldPos = mul(float4(localPosition, 1.0), g_Model);
    output.position = mul(worldPos, g_LightSpaceMatrix);
#ifdef CF_SHADOW_CUTOUT
    output.worldPos = worldPos.xyz;
#endif // CF_SHADOW_CUTOUT
#else // CF_TERRAIN
#ifdef CF_INSTANCED
    float4 localPos = float4(input.position, 1.0);
    float3 modelTranslation = g_Model[3].xyz;
    float3 instanceOrigin = float3(
        input.instanceRow0.w,
        input.instanceRow1.w,
        input.instanceRow2.w) + modelTranslation;
    if (DistanceFade > 0.0)
    {
        localPos.xyz *= GetPlantScale(instanceOrigin, DistanceFade);
    }
    float3 worldPos = float3(
        dot(input.instanceRow0, localPos),
        dot(input.instanceRow1, localPos),
        dot(input.instanceRow2, localPos)) + modelTranslation;
    if (Wind != 0.0)
    {
        float3 worldNormal = normalize(float3(
            dot(input.instanceRow0.xyz, input.normal),
            dot(input.instanceRow1.xyz, input.normal),
            dot(input.instanceRow2.xyz, input.normal)));
        worldPos += ApplyWind(
            worldPos,
            worldNormal,
            input.color.a,
            Wind,
            instanceOrigin);
    }
#else // CF_INSTANCED
    float3 worldPos = mul(float4(input.position, 1.0), g_Model).xyz;
    if (Wind != 0.0)
    {
        float3 worldNormal = normalize(mul(input.normal, (float3x3)g_Model));
        worldPos += ApplyWind(
            worldPos,
            worldNormal,
            input.color.a,
            Wind,
            g_Model);
    }
#endif // CF_INSTANCED
    output.position = mul(float4(worldPos, 1.0), g_LightSpaceMatrix);
#ifdef CF_SHADOW_CUTOUT
    output.texCoord = input.texCoord;
    output.worldPos = worldPos;
#endif // CF_SHADOW_CUTOUT
#endif // CF_TERRAIN

    return output;
}

#ifdef CF_SHADOW_CUTOUT
[vk::binding(6, 0)] cbuffer CutoffParams
{
    float Cutoff;
};
[vk::binding(23, 0)] cbuffer CutoffFadeParams
{
    float CutoffFade;
};
[vk::binding(27, 0)] cbuffer CutoffFadeOffsetParams
{
    float4 CutoffFadeOffset;
};
[vk::binding(0, 0)] uniform Sampler2D AlbedoMap;
#endif // CF_SHADOW_CUTOUT

[shader("fragment")]
float4 fragMain(VertexOutput_t input) : SV_Target
{
#ifdef CF_SHADOW_CUTOUT
    float cutoff = Cutoff;
    if (cutoff == 0.0)
    {
        cutoff = 0.5;
    }
    if (CutoffFade != 0.0)
    {
        float fade = saturate(
            (length(input.worldPos + CutoffFadeOffset.xyz) - 25.0) / 25.0) *
            saturate(CutoffFade);
        cutoff *= 1.0 - fade;
    }
    if (AlbedoMap.Sample(input.texCoord).a < cutoff)
    {
        discard;
    }
#endif // CF_SHADOW_CUTOUT

    return float4(1.0, 1.0, 1.0, 1.0);
}