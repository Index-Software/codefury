//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "SMAA.slangh"

struct VertexOutput_t
{
    float4 position : SV_Position;
    [vk::location(0)] float2 texCoord : TEXCOORD0;
    [vk::location(1)] float2 pixelCoord : TEXCOORD1;
    [vk::location(2)] float4 offset0 : TEXCOORD2;
    [vk::location(3)] float4 offset1 : TEXCOORD3;
    [vk::location(4)] float4 offset2 : TEXCOORD4;
};

[shader("vertex")]
VertexOutput_t vertMain(VertexInput_t input)
{
    VertexOutput_t output;
    output.position = float4(input.position, 0.0, 1.0);
    output.texCoord = input.position * 0.5 + 0.5;

    float4 offset[3];
    SMAABlendingWeightCalculationVS(output.texCoord, output.pixelCoord, offset);
    output.offset0 = offset[0];
    output.offset1 = offset[1];
    output.offset2 = offset[2];

    return output;
}

[vk::binding(0, 0)] uniform Sampler2D EdgesMap;
[vk::binding(1, 0)] uniform Sampler2D AreaMap;
[vk::binding(2, 0)] uniform Sampler2D SearchMap;

[shader("fragment")]
float4 fragMain(VertexOutput_t input) : SV_Target
{
    float4 offset[3] = { input.offset0, input.offset1, input.offset2 };

    return SMAABlendingWeightCalculationPS(
        input.texCoord,
        input.pixelCoord,
        offset,
        EdgesMap,
        AreaMap,
        SearchMap,
        float4(0.0, 0.0, 0.0, 0.0));
}