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
#include "../Wind.slangh"
#include "../Tonemapping.slangh"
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

[vk::binding(CF_BINDING_TERRAIN_NODE, 0)] cbuffer TerrainNodeParams
{
    float4 g_TerrainBaseUV;
    float4 g_TerrainLayerScale;
    float4 g_TerrainLayerOffsetX;
    float4 g_TerrainLayerOffsetZ;
};
#endif // CF_TERRAIN
#ifdef CF_TERRAIN_NEAR
[vk::binding(18, 0)] cbuffer DetailFadeStartParams
{
    float DetailFadeStart;
};
[vk::binding(19, 0)] cbuffer DetailFadeEndParams
{
    float DetailFadeEnd;
};
[vk::binding(26, 0)] cbuffer DetailBlendParams
{
    float DetailBlend;
};
#endif // CF_TERRAIN_NEAR
#ifndef CF_TERRAIN
[vk::binding(21, 0)] cbuffer WindParams
{
    float Wind;
};
[vk::binding(31, 0)] cbuffer VertexOcclusionParams
{
    float VertexOcclusion;
};
#ifdef CF_INSTANCED
[vk::binding(29, 0)] cbuffer DistanceFadeParams
{
    float DistanceFade;
};
[vk::binding(30, 0)] cbuffer ColorVariationParams
{
    float ColorVariation;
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
#ifdef CF_LIT_NORMAL_MAP
    [vk::location(4)] float4 tangent : TEXCOORD1;
#endif // CF_LIT_NORMAL_MAP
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
    [vk::location(0)] float3 worldPos : TEXCOORD0;
    [vk::location(1)] float3 normal : TEXCOORD1;
    [vk::location(2)] float4 color : TEXCOORD2;
    [vk::location(3)] float4 lightSpacePos : TEXCOORD3;
#ifdef CF_LIT_TEXTURED
    [vk::location(4)] float2 texCoord : TEXCOORD4;
#endif // CF_LIT_TEXTURED
#ifdef CF_LIT_NORMAL_MAP
    [vk::location(5)] float4 tangent : TEXCOORD5;
#endif // CF_LIT_NORMAL_MAP
#ifdef CF_TERRAIN
    [vk::location(4)] float4 baseWeightsUV : TEXCOORD4;
#endif // CF_TERRAIN
#ifdef CF_TERRAIN_NEAR
    [vk::location(5)] float4 layerUV01 : TEXCOORD5;
    [vk::location(6)] float4 layerUV23 : TEXCOORD6;
#endif // CF_TERRAIN_NEAR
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
    output.worldPos = worldPos.xyz;
    output.lightSpacePos = mul(float4(worldPos.xyz, 1.0), g_LightSpaceMatrix);
    output.normal = normalize(input.normal.xyz * 2.0 - 1.0);
    output.color = float4(1.0, 1.0, 1.0, 1.0);
    float2 localXZ = input.position.xz;
    output.baseWeightsUV.xy =
        g_TerrainBaseUV.xy + localXZ * g_TerrainBaseUV.z;
    output.baseWeightsUV.zw = localXZ;
#ifdef CF_TERRAIN_NEAR
    output.layerUV01.xy = localXZ * g_TerrainLayerScale.x +
        float2(g_TerrainLayerOffsetX.x, g_TerrainLayerOffsetZ.x);
    output.layerUV01.zw = localXZ * g_TerrainLayerScale.y +
        float2(g_TerrainLayerOffsetX.y, g_TerrainLayerOffsetZ.y);
    output.layerUV23.xy = localXZ * g_TerrainLayerScale.z +
        float2(g_TerrainLayerOffsetX.z, g_TerrainLayerOffsetZ.z);
    output.layerUV23.zw = localXZ * g_TerrainLayerScale.w +
        float2(g_TerrainLayerOffsetX.w, g_TerrainLayerOffsetZ.w);
#endif // CF_TERRAIN_NEAR
    output.position = mul(float4(localPosition, 1.0), g_MVP);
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
    float3 worldPosXYZ = float3(
        dot(input.instanceRow0, localPos),
        dot(input.instanceRow1, localPos),
        dot(input.instanceRow2, localPos));
    float3 worldNormal = normalize(float3(
        dot(input.instanceRow0.xyz, input.normal),
        dot(input.instanceRow1.xyz, input.normal),
        dot(input.instanceRow2.xyz, input.normal)));
    float4 clipPos = mul(float4(worldPosXYZ, 1.0), g_MVP);
    if (Wind != 0.0)
    {
        worldPosXYZ += ApplyWind(
            worldPosXYZ + modelTranslation,
            worldNormal,
            input.color.a,
            Wind,
            instanceOrigin);
        clipPos = mul(float4(worldPosXYZ, 1.0), g_MVP);
    }
    float4 worldPos = float4(worldPosXYZ + modelTranslation, 1.0);
#else // CF_INSTANCED
    float4 worldPos = mul(float4(input.position, 1.0), g_Model);
    float3 worldNormal = normalize(mul(input.normal, (float3x3)g_Model));
    float4 clipPos = mul(float4(input.position, 1.0), g_MVP);
    if (Wind != 0.0)
    {
        float3 windOffset = ApplyWind(
            worldPos.xyz,
            worldNormal,
            input.color.a,
            Wind,
            g_Model);
        worldPos.xyz += windOffset;
        clipPos = mul(
            float4(
                input.position + WindToModelOffset(windOffset, g_Model),
                1.0),
            g_MVP);
    }
#endif // CF_INSTANCED
    output.worldPos = worldPos.xyz;
    output.lightSpacePos = mul(float4(worldPos.xyz, 1.0), g_LightSpaceMatrix);
    output.normal = worldNormal;
    output.color = float4(input.color.rgb, 1.0);
    if (VertexOcclusion > 0.0)
    {
        float shade = max(
            max(input.color.r, input.color.g),
            max(input.color.b, 0.01));
        output.color.rgb /= lerp(1.0, shade, VertexOcclusion);
        output.color.a = lerp(1.0, min(shade, 1.0), VertexOcclusion);
    }
#ifdef CF_INSTANCED
    if (ColorVariation > 0.0)
    {
        output.color.rgb *= GetPlantTint(instanceOrigin, ColorVariation);
    }
#endif // CF_INSTANCED
#ifdef CF_LIT_TEXTURED
    output.texCoord = input.texCoord;
#endif // CF_LIT_TEXTURED
#ifdef CF_LIT_NORMAL_MAP
#ifdef CF_INSTANCED
    output.tangent = float4(
        float3(
            dot(input.instanceRow0.xyz, input.tangent.xyz),
            dot(input.instanceRow1.xyz, input.tangent.xyz),
            dot(input.instanceRow2.xyz, input.tangent.xyz)),
        input.tangent.w);
#else // CF_INSTANCED
    output.tangent = float4(
        mul(input.tangent.xyz, (float3x3)g_Model),
        input.tangent.w);
#endif // CF_INSTANCED
#endif // CF_LIT_NORMAL_MAP
    output.position = clipPos;
#endif // CF_TERRAIN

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
[vk::binding(22, 0)] cbuffer TranslucencyParams
{
    float Translucency;
};
[vk::binding(24, 0)] cbuffer SpecularParams
{
    float Specular;
};
#ifdef CF_LIT_NORMAL_MAP
[vk::binding(20, 0)] cbuffer OcclusionParams
{
    float Occlusion;
};
#endif // CF_LIT_NORMAL_MAP
#ifdef CF_TERRAIN
[vk::binding(16, 0)] cbuffer TerrainColorParams
{
    float4 Color;
};
#endif // CF_TERRAIN
#ifdef CF_LIT_CUTOUT
[vk::binding(6, 0)] cbuffer CutoffParams
{
    float Cutoff;
};
[vk::binding(23, 0)] cbuffer CutoffFadeParams
{
    float CutoffFade;
};
[vk::binding(25, 0)] cbuffer AlphaCoverageParams
{
    float AlphaCoverage;
};
[vk::binding(28, 0)] cbuffer GrazingFadeParams
{
    float GrazingFade;
};
#endif // CF_LIT_CUTOUT
#ifdef CF_LIT_TEXTURED
[vk::binding(0, 0)] uniform Sampler2D AlbedoMap;
#endif // CF_LIT_TEXTURED
#ifdef CF_LIT_NORMAL_MAP
[vk::binding(1, 0)] uniform Sampler2D NormalMap;
[vk::binding(2, 0)] uniform Sampler2D MetalRoughMap;
#endif // CF_LIT_NORMAL_MAP
#ifdef CF_TERRAIN
[vk::binding(5, 0)] uniform Sampler2D TerrainBaseColorMap;
#endif // CF_TERRAIN
#ifdef CF_TERRAIN_NEAR
[vk::binding(0, 0)] uniform Sampler2D TerrainLayer0;
[vk::binding(1, 0)] uniform Sampler2D TerrainLayer1;
[vk::binding(2, 0)] uniform Sampler2D TerrainLayer2;
[vk::binding(3, 0)] uniform Sampler2D TerrainLayer3;
[vk::binding(4, 0)] uniform Sampler2D TerrainWeightsMap;
[vk::binding(9, 0)] uniform Sampler2D TerrainLayerNormal0;
[vk::binding(10, 0)] uniform Sampler2D TerrainLayerNormal1;
[vk::binding(11, 0)] uniform Sampler2D TerrainLayerNormal2;
[vk::binding(12, 0)] uniform Sampler2D TerrainLayerNormal3;
#endif // CF_TERRAIN_NEAR

[shader("fragment")]
float4 fragMain(
    VertexOutput_t input,
    bool isFrontFace : SV_IsFrontFace) : SV_Target
{
    bool flipNormal = !isFrontFace;
#ifdef CF_LIT_CUTOUT
    if (Translucency > 0.0)
    {
        flipNormal = false;
    }
#endif // CF_LIT_CUTOUT
    float3 normal = normalize(input.normal);
    if (flipNormal)
    {
        normal = -normal;
    }
    float3 viewDir = normalize(g_CameraPos.xyz - input.worldPos);

    float smoothness = clamp(Smoothness, 0.0, 1.0);
#ifndef CF_TERRAIN
    if (Smoothness == 0.0 && Metallic == 0.0)
    {
        smoothness = 0.5;
    }
#endif // !CF_TERRAIN
    float3 shadingNormal = normal;
    float3 geometricNormal = normal;
    float shadingSmoothness = smoothness;
    float shadingMetallic = Metallic;
    float occlusion = input.color.a;
    float coverageAlpha = 1.0;
#ifdef CF_TERRAIN
#ifdef CF_TERRAIN_NEAR
    float3 baseColor = TerrainBaseColorMap.Sample(
        input.baseWeightsUV.xy).rgb;
    float4 weightsSample = TerrainWeightsMap.SampleLevel(
        input.baseWeightsUV.zw,
        0.0);
    float weightsTotal = weightsSample.r + weightsSample.g +
        weightsSample.b + weightsSample.a;
    float3 detailColor =
        weightsSample.r * TerrainLayer0.Sample(input.layerUV01.xy).rgb +
        weightsSample.g * TerrainLayer1.Sample(input.layerUV01.zw).rgb +
        weightsSample.b * TerrainLayer2.Sample(input.layerUV23.xy).rgb +
        weightsSample.a * TerrainLayer3.Sample(input.layerUV23.zw).rgb +
        saturate(1.0 - weightsTotal) * baseColor;
    float detailFade = 0.0;
    if (DetailFadeEnd > DetailFadeStart)
    {
        detailFade = saturate(
            (length(g_CameraPos.xyz - input.worldPos) - DetailFadeStart) /
            (DetailFadeEnd - DetailFadeStart));
    }

    float3 nearAlbedo = lerp(detailColor, baseColor, detailFade);
    if (DetailBlend > 0.5)
    {
        float3 detailMultiply = detailColor +
            saturate(1.0 - weightsTotal) *
            (float3(1.0, 1.0, 1.0) - baseColor);
        nearAlbedo = lerp(
            baseColor * detailMultiply,
            baseColor,
            detailFade);
    }

    float3 albedo_srgb = Color.rgb * nearAlbedo;
    float2 layerNormal0 = TerrainLayerNormal0.Sample(
        input.layerUV01.xy).ag * 2.0 - 1.0;
    float2 layerNormal1 = TerrainLayerNormal1.Sample(
        input.layerUV01.zw).ag * 2.0 - 1.0;
    float2 layerNormal2 = TerrainLayerNormal2.Sample(
        input.layerUV23.xy).ag * 2.0 - 1.0;
    float2 layerNormal3 = TerrainLayerNormal3.Sample(
        input.layerUV23.zw).ag * 2.0 - 1.0;
    float3 detailNormal =
        weightsSample.r * float3(
            layerNormal0,
            sqrt(saturate(1.0 - dot(layerNormal0, layerNormal0)))) +
        weightsSample.g * float3(
            layerNormal1,
            sqrt(saturate(1.0 - dot(layerNormal1, layerNormal1)))) +
        weightsSample.b * float3(
            layerNormal2,
            sqrt(saturate(1.0 - dot(layerNormal2, layerNormal2)))) +
        weightsSample.a * float3(
            layerNormal3,
            sqrt(saturate(1.0 - dot(layerNormal3, layerNormal3)))) +
        saturate(1.0 - weightsTotal) * float3(0.0, 0.0, 1.0);
    detailNormal = normalize(lerp(
        float3(0.0, 0.0, 1.0),
        detailNormal,
        1.0 - detailFade));
    float3 sigmaX = ddx(input.worldPos);
    float3 sigmaY = ddy(input.worldPos);
    float2 uvDX = ddx(input.layerUV01.xy);
    float2 uvDY = ddy(input.layerUV01.xy);
    float uvDet = uvDX.x * uvDY.y - uvDX.y * uvDY.x;
    if (abs(uvDet) > 0.000001)
    {
        float3 tangentP = (sigmaX * uvDY.y - sigmaY * uvDX.y) / uvDet;
        float3 bitangentP = (sigmaY * uvDX.x - sigmaX * uvDY.x) / uvDet;
        float3 tangent = normalize(
            tangentP - normal * dot(normal, tangentP));
        float3 bitangent = normalize(
            bitangentP - normal * dot(normal, bitangentP) -
            tangent * dot(tangent, bitangentP));
        shadingNormal = normalize(
            tangent * detailNormal.x +
            bitangent * detailNormal.y +
            normal * detailNormal.z);
    }
#else // CF_TERRAIN_NEAR
    float3 albedo_srgb = Color.rgb * TerrainBaseColorMap.Sample(
        input.baseWeightsUV.xy).rgb;
#endif // CF_TERRAIN_NEAR
#else // CF_TERRAIN
#ifdef CF_LIT_TEXTURED
#ifdef CF_LIT_CUTOUT
    float4 albedoSample = AlbedoMap.SampleBias(
        input.texCoord,
        AlphaCoverage > 0.0 ? -0.75 : 0.0);
#else // CF_LIT_CUTOUT
    float4 albedoSample = AlbedoMap.Sample(input.texCoord);
#endif // !CF_LIT_CUTOUT
#ifdef CF_LIT_CUTOUT
    float cutoff = Cutoff;
    if (cutoff == 0.0)
    {
        cutoff = 0.5;
    }
    if (CutoffFade != 0.0)
    {
        float fade = saturate(
            (length(input.worldPos) - 25.0) / 25.0) *
            saturate(CutoffFade);
        cutoff *= 1.0 - fade;
    }
    if (GrazingFade > 0.0)
    {
        float3 planeNormal = cross(ddx(input.worldPos), ddy(input.worldPos));
        float facing = abs(dot(
            planeNormal / max(length(planeNormal), 0.0000001),
            viewDir));
        cutoff = lerp(1.01, cutoff, saturate(facing / GrazingFade));
    }
    if (AlphaCoverage > 0.0)
    {
        float footprint = abs(ddx(albedoSample.a)) +
            abs(ddy(albedoSample.a));
        coverageAlpha = saturate(
            (albedoSample.a - cutoff) *
                (0.5 / max(footprint, 0.0001)) +
            0.5);
        float2 mapSize;
        AlbedoMap.GetDimensions(mapSize.x, mapSize.y);
        float2 texelStep = fwidth(input.texCoord) * mapSize;
        float minified = saturate(
            log2(max(max(texelStep.x, texelStep.y), 1.0)) * 0.5);
        coverageAlpha = lerp(
            coverageAlpha,
            saturate(albedoSample.a * 1.4 - 0.08),
            minified);
        if (coverageAlpha < 0.02)
        {
            discard;
        }
    }
    else if (albedoSample.a < cutoff)
    {
        discard;
    }
#endif // CF_LIT_CUTOUT
    float3 albedo_srgb = input.color.rgb * albedoSample.rgb;
#ifdef CF_LIT_NORMAL_MAP
    float3 geoNormal = normalize(input.normal);
    float3 tangentQ =
        input.tangent.xyz - geoNormal * dot(geoNormal, input.tangent.xyz);
    if (dot(tangentQ, tangentQ) < 1e-8)
    {
        float3 axis = abs(geoNormal.y) < 0.999
            ? float3(0.0, 1.0, 0.0)
            : float3(1.0, 0.0, 0.0);
        tangentQ = normalize(cross(axis, geoNormal));
    }
    else
    {
        tangentQ = normalize(tangentQ);
    }
    float handedness = input.tangent.w < 0.0 ? -1.0 : 1.0;
    float3 bitangentQ = cross(geoNormal, tangentQ) * handedness;
    if (flipNormal)
    {
        geoNormal = -geoNormal;
        tangentQ = -tangentQ;
        bitangentQ = -bitangentQ;
    }
    float4 normalSample = NormalMap.Sample(input.texCoord);
    float2 sampledXY = normalSample.ag * 2.0 - 1.0;
    float3 sampledNormal = float3(
        sampledXY,
        sqrt(saturate(1.0 - dot(sampledXY, sampledXY))));
    shadingNormal = normalize(
        tangentQ * sampledNormal.x +
        bitangentQ * sampledNormal.y +
        geoNormal * sampledNormal.z);
    geometricNormal = geoNormal;
    float4 metalRoughSample = MetalRoughMap.Sample(input.texCoord);
    shadingSmoothness = 1.0 - metalRoughSample.g;
    shadingMetallic = metalRoughSample.b;
    occlusion *= lerp(1.0, metalRoughSample.r, saturate(Occlusion));
#endif // CF_LIT_NORMAL_MAP
#else // CF_LIT_TEXTURED
    float3 albedo_srgb = input.color.rgb;
#endif // !CF_LIT_TEXTURED
#endif // CF_TERRAIN
    float specularScale = (Specular == 0.0) ? 1.0 : Specular;
    float3 finalColor = GetStandardLighting(
        input.worldPos,
        input.lightSpacePos,
        shadingNormal,
        geometricNormal,
        viewDir,
        shadingSmoothness,
        shadingMetallic,
        albedo_srgb,
        occlusion,
        Translucency,
        specularScale,
        input.position.xy);

#ifdef LIT_PASS_BASE
    finalColor = ApplyTonemapping(finalColor);
    finalColor = ApplyFog(finalColor, input.worldPos);
    finalColor = Dither(LinearToSRGB(finalColor), input.position.xy);
#else // LIT_PASS_BASE
    finalColor *= g_TonemappingParams.y *
        (1.0 - ComputeFogFactor(input.worldPos));
#endif // LIT_PASS_BASE

    return float4(finalColor, coverageAlpha);
}