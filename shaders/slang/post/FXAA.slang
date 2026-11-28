//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#define FXAA_PC 1
#define FXAA_HLSL_3 1
#define FXAA_QUALITY__PRESET 29
#define FXAA_GREEN_AS_LUMA 0

#define sampler2D Sampler2D

float4 tex2Dlod(Sampler2D tex, float4 coord)
{
    float4 color = tex.SampleLevel(coord.xy, coord.w);
    color.a = dot(color.rgb, float3(0.299, 0.587, 0.114));

    return color;
}

#include "../../FXAA3_11.h"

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

[vk::binding(6, 0)] cbuffer FXAA
{
    float4 g_FXAATexelSize;
};

[vk::binding(0, 0)] uniform Sampler2D ColorMap;

[shader("fragment")]
float4 fragMain(VertexOutput_t input) : SV_Target
{
    float4 unused = float4(0.0, 0.0, 0.0, 0.0);
    float4 color = FxaaPixelShader(
        input.texCoord,
        unused,
        ColorMap,
        ColorMap,
        ColorMap,
        g_FXAATexelSize.xy,
        unused,
        unused,
        unused,
        0.75,
        0.166,
        0.0833,
        0.0,
        0.0,
        0.0,
        unused);

    return float4(color.rgb, 1.0);
}