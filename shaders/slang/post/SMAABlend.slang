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
    [vk::location(1)] float4 offset : TEXCOORD1;
};

[shader("vertex")]
VertexOutput_t vertMain(VertexInput_t input)
{
    VertexOutput_t output;
    output.position = float4(input.position, 0.0, 1.0);
    output.texCoord = input.position * 0.5 + 0.5;
    SMAANeighborhoodBlendingVS(output.texCoord, output.offset);

    return output;
}

[vk::binding(0, 0)] uniform Sampler2D ColorMap;
[vk::binding(1, 0)] uniform Sampler2D BlendMap;

[shader("fragment")]
float4 fragMain(VertexOutput_t input) : SV_Target
{
    float4 color = SMAANeighborhoodBlendingPS(
        input.texCoord,
        input.offset,
        ColorMap,
        BlendMap);

    return float4(color.rgb, 1.0);
}