//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef DITHER_CGINC
#define DITHER_CGINC

#include "pbr/CommonDithering.cginc"

float3 Dither(float3 color, float2 screenPos)
{
    return color + (interleavedGradientNoise(screenPos) - 0.5) / 255.0;
}

#endif // DITHER_CGINC