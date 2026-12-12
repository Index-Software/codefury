//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SHADOW_CGINC
#define SHADOW_CGINC

#include "Bindings.cginc"
#include "Scene.cginc"
#include "pbr/CommonDithering.cginc"

uniform sampler2D g_ShadowMap : CF_BINDING_SHADOW_MAP;
uniform sampler2D g_PointShadowMap : CF_BINDING_POINT_SHADOW_MAP;

float2 GetPointShadowAtlasUV(float3 d, float3 squared, float axisLength)
{
    float3 positive = 1.0 - step(d, float3(0.0, 0.0, 0.0));
    float3 dirSign = positive * 2.0 - 1.0;

    float3 isMax = step(squared.yzx, squared) * step(squared.zxy, squared);
    float xMajor = isMax.x;
    float yMajor = (1.0 - xMajor) * isMax.y;
    float zMajor = 1.0 - xMajor - yMajor;

    float3 major = float3(xMajor, yMajor, zMajor);
    float2 faceNDC = float2(
        dot(
            major * float3(-dirSign.x, 1.0, dirSign.z),
            d.zxx),
        dot(
            major * float3(-1.0, dirSign.y, -1.0),
            d.yzy));
    float2 tile = float2(
        dot(
            major,
            float3(
                1.0 - positive.x,
                2.0 * positive.y,
                2.0 - positive.z)),
        dot(
            major,
            float3(0.0, 1.0 - positive.y, 1.0)));

    float2 ndc = faceNDC * (CF_POINT_SHADOW_TILE_SCALE / axisLength);

    return (tile + 0.5 + ndc * float2(0.5, -0.5)) / float2(3.0, 2.0);
}

float SamplePointShadow(
    float3 fragToLight,
    float farPlane,
    float bias,
    float2 screenPos)
{
    // cgcomp turns abs() into the swizzle yxxx
    float3 squared = fragToLight * fragToLight;
    float axisDepth = sqrt(max(max(squared.x, squared.y), squared.z));

    float n = CF_POINT_SHADOW_NEAR_PLANE;
    float f = farPlane;
    float depth = (f - f * n / (axisDepth - bias)) / (f - n);

    float2 atlasUV = GetPointShadowAtlasUV(fragToLight, squared, axisDepth);

    return tex2D(g_PointShadowMap, float3(atlasUV, depth)).x;
}

float EdgeFade(float2 c)
{
    float2 edge = saturate(min(c, 1.0 - c) * 20.0);

    return edge.x * edge.y;
}

float SampleShadowmap(
    float2 atlasUV,
    float2 localCoords,
    float depth,
    float bias,
    float useEdgeFade,
    float valid)
{
    float shadow = tex2D(
        g_ShadowMap,
        float3(atlasUV, depth - bias)).x;

    float edgeFade = lerp(1.0, EdgeFade(localCoords), useEdgeFade);

    float inside = valid *
        step(0.0, depth) * step(depth, 1.0) *
        step(0.0, localCoords.x) * step(localCoords.x, 1.0) *
        step(0.0, localCoords.y) * step(localCoords.y, 1.0);

    return lerp(1.0, lerp(1.0, shadow, edgeFade), inside);
}

void CascadeStep(
    float2 baseCoords,
    float4 cascadeScale,
    float4 cascadeOffset,
    float cascadeIndex,
    inout float chosenValid,
    inout float chosenEdge,
    inout float chosenIndex)
{
    float2 localCoords = float2(
        baseCoords.x * cascadeScale.x + cascadeOffset.x,
        baseCoords.y * cascadeScale.y +
            (1.0 - cascadeScale.y - cascadeOffset.y));
    float edge = min(
        min(localCoords.x, 1.0 - localCoords.x),
        min(localCoords.y, 1.0 - localCoords.y));
    float active = step(cascadeIndex + 0.5, g_CascadeParams.x);
    float inside = active * step(g_CascadeParams.w, edge);
    float take = inside * (1.0 - chosenValid);
    chosenEdge += edge * take;
    chosenIndex += cascadeIndex * take;
    chosenValid = saturate(chosenValid + take);
}

float GetShadowFade(float shadow, float dotNL, float threshold)
{
    float terminatorFade = smoothstep(0.0, threshold, dotNL);

    return lerp(1.0, shadow, terminatorFade);
}

float4 GetDirectionalShadowPos(float3 worldPos, float3 norm)
{
    float3 lightDir = normalize(g_ShadowLightDir.xyz);
    float dotNL = saturate(dot(norm, lightDir));
    float slope = sqrt(1.0 - dotNL * dotNL) / max(dotNL, 0.001);

    float bias = clamp(
        slope * g_ShadowBiasParams.x * 2.0 + g_ShadowBiasParams.x,
        g_ShadowBiasParams.x,
        g_ShadowBiasParams.x * 10.0);

    float normalBias = clamp(
        slope * g_ShadowBiasParams.y,
        g_ShadowBiasParams.y * 0.4,
        g_ShadowBiasParams.y * 4.0);
    normalBias *= 4.0;

    return float4(worldPos + norm * normalBias, bias);
}

float2 GetDirectionalShadow(
    float3 worldPos,
    float4 shadowPos,
    float2 screenPos)
{
    float4 pos = float4(shadowPos.xyz, 1.0);
    float3 projCoords = float3(
        dot(g_ShadowProjX, pos),
        dot(g_ShadowProjY, pos),
        dot(g_ShadowProjZ, pos));
    float2 baseCoords = projCoords.xy;

    float chosenValid = 0.0;
    float chosenEdge = 0.0;
    float chosenIndex = 0.0;
    float tileScale = g_CascadeParams.y;

    CascadeStep(
        baseCoords,
        g_CascadeScale0,
        g_CascadeOffset0,
        0.0,
        chosenValid,
        chosenEdge,
        chosenIndex);
    CascadeStep(
        baseCoords,
        g_CascadeScale1,
        g_CascadeOffset1,
        1.0,
        chosenValid,
        chosenEdge,
        chosenIndex);
    CascadeStep(
        baseCoords,
        g_CascadeScale2,
        g_CascadeOffset2,
        2.0,
        chosenValid,
        chosenEdge,
        chosenIndex);
    CascadeStep(
        baseCoords,
        g_CascadeScale3,
        g_CascadeOffset3,
        3.0,
        chosenValid,
        chosenEdge,
        chosenIndex);

    float blend = g_CascadeParams.z;
    float blendFactor = saturate((blend - chosenEdge) / max(blend, 0.001));
    float noise = interleavedGradientNoise(screenPos);
    float notLast = step(chosenIndex + 1.5, g_CascadeParams.x);
    float switchToNext = chosenValid * notLast * step(noise, blendFactor);
    float cascadeIndex = chosenIndex + switchToNext;

    float sel0 = step(abs(cascadeIndex), 0.5);
    float sel1 = step(abs(cascadeIndex - 1.0), 0.5);
    float sel2 = step(abs(cascadeIndex - 2.0), 0.5);
    float sel3 = step(abs(cascadeIndex - 3.0), 0.5);
    float cascadeScale = sel0 * g_CascadeScale0.x +
        sel1 * g_CascadeScale1.x + sel2 * g_CascadeScale2.x +
        sel3 * g_CascadeScale3.x;
    float texelRatio = sel0 * g_CascadeScale0.w +
        sel1 * g_CascadeScale1.w + sel2 * g_CascadeScale2.w +
        sel3 * g_CascadeScale3.w;
    float2 cascadeOffset = sel0 * g_CascadeOffset0.xy +
        sel1 * g_CascadeOffset1.xy + sel2 * g_CascadeOffset2.xy +
        sel3 * g_CascadeOffset3.xy;
    float2 tileOffset = float2(
        tileScale * (sel1 + sel3),
        tileScale * (sel2 + sel3));
    float2 localCoords = float2(
        baseCoords.x * cascadeScale + cascadeOffset.x,
        baseCoords.y * cascadeScale +
            (1.0 - cascadeScale - cascadeOffset.y));

    float3 offsetWorld =
        (shadowPos.xyz - worldPos) * (texelRatio - 1.0);
    float4 offsetPos = float4(offsetWorld, 0.0);
    float3 extraCoords = float3(
        dot(g_ShadowProjX, offsetPos),
        dot(g_ShadowProjY, offsetPos),
        dot(g_ShadowProjZ, offsetPos));
    localCoords += extraCoords.xy * cascadeScale;
    float depth = projCoords.z + extraCoords.z;

    float2 atlasUV = localCoords * tileScale + tileOffset;

    float isLast = step(
        abs(cascadeIndex - (g_CascadeParams.x - 1.0)),
        0.5);
    float shadow = SampleShadowmap(
        atlasUV,
        localCoords,
        depth,
        shadowPos.w * texelRatio,
        isLast,
        chosenValid);

    return float2(shadow, lerp(4.0, cascadeIndex, chosenValid));
}

float GetPointShadow(
    float3 worldPos,
    float3 norm,
    float3 lightPos,
    float dotNL,
    float2 screenPos)
{
    float slope = sqrt(1.0 - dotNL * dotNL) / max(dotNL, 0.001);

    float baseBias = 0.005;
    float2 biases = clamp(
        slope * float2(baseBias * 2.0, baseBias) + float2(baseBias, 0.0),
        float2(baseBias, baseBias * 0.4),
        float2(baseBias * 10.0, baseBias * 4.0));

    float3 offsetWorldPos = worldPos + norm * biases.y;

    return SamplePointShadow(
        offsetWorldPos - lightPos,
        CF_POINT_SHADOW_FAR_PLANE,
        biases.x,
        screenPos);
}

#endif // SHADOW_CGINC