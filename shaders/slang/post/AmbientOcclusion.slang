//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "../AmbientOcclusion.slangh"

struct VertexInput_t
{
    [vk::location(0)] float2 position : POSITION;
};

struct VertexOutput_t
{
    float4 position : SV_Position;
    [vk::location(0)] float2 texCoord : TEXCOORD0;
};

[shader("vertex")]
VertexOutput_t vertMain(VertexInput_t input)
{
    VertexOutput_t output;
    output.position = float4(input.position, 0.0, 1.0);
    output.texCoord = input.position * 0.5 + 0.5;

    return output;
}

[vk::binding(6, 0)] cbuffer AmbientOcclusion
{
    float4 g_AmbientOcclusionProjection;
    float4 g_AmbientOcclusionTexelSize;
    float4 g_AmbientOcclusionParams;
};

[vk::binding(0, 0)] uniform Sampler2D DepthMap;

static const float s_Pi = 3.14159;
static const int s_SliceCount = 3;
static const int s_StepCount = 5;

float GetViewDepth(float2 texCoord)
{
    float depth = DepthMap.SampleLevel(texCoord, 0.0).r;
    float nearPlane = g_AmbientOcclusionProjection.z;
    float farPlane = g_AmbientOcclusionProjection.w;

    return nearPlane * farPlane /
        (farPlane - depth * (farPlane - nearPlane));
}

float3 GetViewPosition(float2 texCoord)
{
    float viewDepth = GetViewDepth(texCoord);

    return float3(
        (texCoord * 2.0 - 1.0) * g_AmbientOcclusionProjection.xy * viewDepth,
        viewDepth);
}

float3 GetNearestDerivative(float3 position, float2 texCoord, float2 offset)
{
    float3 next = GetViewPosition(texCoord + offset) - position;
    float3 previous = position - GetViewPosition(texCoord - offset);

    return abs(next.z) < abs(previous.z) ? next : previous;
}

// Ground truth ambient occlusion (Jimenez et al. 2016)
[shader("fragment")]
float4 fragMain(VertexOutput_t input) : SV_Target
{
    float2 texelSize = g_AmbientOcclusionTexelSize.xy;
    float3 position = GetViewPosition(input.texCoord);
    float2 packedDepth = PackOcclusionDepth(position.z);
    float radius = g_AmbientOcclusionParams.y;
    float radiusPixels = radius * g_AmbientOcclusionTexelSize.w /
        (2.0 * g_AmbientOcclusionProjection.y * position.z);
    float fade = saturate((radiusPixels - 1.5) / 3.0) *
        saturate(2.0 - 2.0 * position.z / g_AmbientOcclusionProjection.w);
    if (fade == 0.0)
    {
        return float4(1.0, packedDepth, 1.0);
    }

    radiusPixels = min(radiusPixels, g_AmbientOcclusionTexelSize.w * 0.2);
    float3 derivativeX = GetNearestDerivative(
        position,
        input.texCoord,
        float2(texelSize.x, 0.0));
    float3 derivativeY = GetNearestDerivative(
        position,
        input.texCoord,
        float2(0.0, texelSize.y));
    float3 normal = normalize(cross(derivativeY, derivativeX));
    float3 view = normalize(-position);
    normal = dot(normal, view) < 0.0 ? -normal : normal;

    float2 cell = fmod(input.position.xy, 4.0);
    float2 noise = float2(
        frac((cell.x + cell.y * 4.0) * 0.4375 + 0.03125),
        frac((cell.x * 3.0 + cell.y * 5.0) * 0.3125 + 0.0625));

    float visibility = 0.0;
    for (int slice = 0; slice < s_SliceCount; slice++)
    {
        float angle = (float(slice) + noise.x) * s_Pi / float(s_SliceCount);
        float3 direction = float3(cos(angle), sin(angle), 0.0);
        float3 orthoDirection = direction - view * dot(direction, view);
        float3 axis = normalize(cross(direction, view));
        float3 projectedNormal = normal - axis * dot(normal, axis);
        float projectedLength = max(length(projectedNormal), 0.0001);
        float cosNormal = saturate(
            dot(projectedNormal, view) / projectedLength);
        float normalAngle = acos(cosNormal) *
            (dot(orthoDirection, projectedNormal) < 0.0 ? -1.0 : 1.0);

        for (int side = 0; side < 2; side++)
        {
            float sideSign = side == 0 ? 1.0 : -1.0;
            float lowHorizon = cos(normalAngle + sideSign * s_Pi * 0.5);
            float horizon = lowHorizon;
            for (int index = 0; index < s_StepCount; index++)
            {
                float travel = (float(index) + noise.y) / float(s_StepCount);
                float2 offset = direction.xy * sideSign *
                    (travel * travel * radiusPixels + 1.0) * texelSize;
                float3 delta =
                    GetViewPosition(input.texCoord + offset) - position;
                float distance = max(length(delta), 0.0001);
                float falloff = saturate(
                    1.5 - 1.5 * distance / radius);
                float sampleHorizon = lerp(
                    lowHorizon,
                    dot(delta / distance, view),
                    falloff);
                horizon = sampleHorizon > horizon
                    ? sampleHorizon
                    : lerp(horizon, sampleHorizon, 0.06);
            }

            float horizonAngle = sideSign * acos(clamp(horizon, -1.0, 1.0));
            float arc = cosNormal + 2.0 * horizonAngle * sin(normalAngle) -
                cos(2.0 * horizonAngle - normalAngle);
            visibility += projectedLength * arc * 0.25;
        }
    }

    visibility = saturate(visibility / float(s_SliceCount));
    visibility = pow(max(visibility, 0.03), g_AmbientOcclusionParams.x);

    return float4(lerp(1.0, visibility, fade), packedDepth, 1.0);
}