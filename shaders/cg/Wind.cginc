//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef WIND_CGINC
#define WIND_CGINC

#include "Bindings.cginc"
#include "Camera.cginc"
#include "Scene.cginc"

float3 ApplyWind(
    float3 worldPos,
    float3 worldNormal,
    float weight,
    float wind,
    float4x4 model)
{
    float2 windDir = g_Wind.xy;
    float t = g_Time.x * g_Wind.w;
    float amplitude = wind * g_Wind.z * weight;
    float2 originXZ = float2(model[0].w, model[2].w) + g_CameraWorldXZ;
    float objPhase = dot(originXZ, windDir) * (6.2831853 / 32.0);
    float bend = 0.6 + 0.4 * sin(t * 1.1 + objPhase);
    float2 vertexXZ = worldPos.xz + g_CameraWorldXZ;
    float flutter = 0.12 * sin(
        t * 4.3 +
        dot(
            vertexXZ,
            float2(6.2831853 / 4.0, 6.2831853 / 4.0)) +
        objPhase);

    return amplitude * (
        bend * float3(windDir.x, 0.0, windDir.y) +
        flutter * worldNormal);
}

#ifdef CF_INSTANCED
float3 ApplyWind(
    float3 worldPos,
    float3 worldNormal,
    float weight,
    float wind,
    float3 origin)
{
    float2 windDir = g_Wind.xy;
    float t = g_Time.x * g_Wind.w;
    float amplitude = wind * g_Wind.z * weight;
    float2 originXZ = origin.xz + g_CameraWorldXZ;
    float objPhase = dot(originXZ, windDir) * (6.2831853 / 32.0);
    float bend = 0.6 + 0.4 * sin(t * 1.1 + objPhase);
    float2 vertexXZ = worldPos.xz + g_CameraWorldXZ;
    float flutter = 0.12 * sin(
        t * 4.3 +
        dot(
            vertexXZ,
            float2(6.2831853 / 4.0, 6.2831853 / 4.0)) +
        objPhase);

    return amplitude * (
        bend * float3(windDir.x, 0.0, windDir.y) +
        flutter * worldNormal);
}
#endif // CF_INSTANCED

float3 WindToModelOffset(float3 worldOffset, float4x4 model)
{
    float3 axisX = float3(model[0].x, model[1].x, model[2].x);
    float3 axisY = float3(model[0].y, model[1].y, model[2].y);
    float3 axisZ = float3(model[0].z, model[1].z, model[2].z);

    return float3(
        dot(worldOffset, axisX) / max(dot(axisX, axisX), 0.0001),
        dot(worldOffset, axisY) / max(dot(axisY, axisY), 0.0001),
        dot(worldOffset, axisZ) / max(dot(axisZ, axisZ), 0.0001));
}

#endif // WIND_CGINC