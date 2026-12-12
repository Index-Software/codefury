//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENE_CGINC
#define SCENE_CGINC

#include "Bindings.cginc"

uniform float4x4 g_LightSpaceMatrix;
uniform float4 g_ShadowMapParams;
uniform float4 g_ShadowBiasParams;
uniform float4 g_Time;
uniform float4 g_ShadowLightDir;
uniform float4 g_ShadowProjX;
uniform float4 g_ShadowProjY;
uniform float4 g_ShadowProjZ;
uniform float4 g_FogColor;
uniform float4 g_FogParams;
uniform float4 g_Wind;
uniform float4 g_CascadeScale0;
uniform float4 g_CascadeScale1;
uniform float4 g_CascadeScale2;
uniform float4 g_CascadeScale3;
uniform float4 g_CascadeOffset0;
uniform float4 g_CascadeOffset1;
uniform float4 g_CascadeOffset2;
uniform float4 g_CascadeOffset3;
uniform float4 g_CascadeParams;

#endif // SCENE_CGINC