//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef COLOR_TARGET_CGINC
#define COLOR_TARGET_CGINC

#include "Bindings.cginc"
#include "Math.cginc"

uniform sampler2D g_ColorTargetMap : CF_BINDING_COLOR_TARGET;

static const float s_MinAddedColor = 0.0001;

float3 AddToColorTarget(float3 color, float4 clipPos)
{
    if (all(color < s_MinAddedColor))
    {
        discard;
    }

    float2 uv = clipPos.xy / clipPos.w * float2(0.5, -0.5) + 0.5;
    float3 target = tex2D(g_ColorTargetMap, uv).rgb;

    return LinearToSRGB(SRGBToLinear(target) + color);
}

#endif // COLOR_TARGET_CGINC