//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef FOG_CGINC
#define FOG_CGINC

#include "Camera.cginc"
#include "Scene.cginc"

float ComputeFogFactor(float3 worldPos)
{
    float3 toWorldPos = worldPos - g_CameraPos.xyz;
    float dist = length(toWorldPos);
    float fogDist = max(dist - g_FogParams.w, 0.0);
    float3 dir = toWorldPos / max(dist, 0.0001);
    float k = g_FogParams.y;
    float x = k * dir.y * fogDist;
    float integralComponent;
    if (abs(x) < 0.01)
    {
        integralComponent = 1.0;
    }
    else
    {
        integralComponent = (1.0 - exp(-x)) / x;
    }
    float integral = g_FogParams.x * fogDist * integralComponent;

    return min(1.0 - exp(-integral), g_FogColor.w);
}

float3 ApplyFog(float3 color, float3 worldPos)
{
    return lerp(color, g_FogColor.rgb, ComputeFogFactor(worldPos));
}

#endif // FOG_CGINC