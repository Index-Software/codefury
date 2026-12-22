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

[vk::binding(0, 0)] uniform Sampler2D OcclusionMap;

[shader("fragment")]
float4 fragMain(VertexOutput_t input) : SV_Target
{
    float4 center = OcclusionMap.SampleLevel(input.texCoord, 0.0);
    float depth = UnpackOcclusionDepth(center.gb);
    float total = center.r * 0.01;
    float totalWeight = 0.01;
    for (int y = -2; y < 2; y++)
    {
        for (int x = -2; x < 2; x++)
        {
            float4 value = OcclusionMap.SampleLevel(
                input.texCoord +
                    float2(x, y) * g_AmbientOcclusionTexelSize.xy,
                0.0);
            float weight = GetOcclusionDepthWeight(
                depth,
                UnpackOcclusionDepth(value.gb));
            total += value.r * weight;
            totalWeight += weight;
        }
    }

    float occlusion = total / totalWeight;

    return float4(
        occlusion,
        center.gb,
        lerp(1.0, occlusion, g_AmbientOcclusionParams.z));
}