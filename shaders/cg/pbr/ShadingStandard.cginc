#ifndef SHADING_STANDARD_CGINC
#define SHADING_STANDARD_CGINC

#include "BRDF.cginc"
#include "MaterialInputs.cginc"
#include "CommonMaterial.cginc"
#include "CommonShading.cginc"
#include "CommonOcclusion.cginc"
#include "CommonLighting.cginc"
#include "LightIndirect.cginc"

#if defined(MATERIAL_HAS_SHEEN_COLOR)
float3 sheenLobe(PixelParams pixel, float NoV, float NoL, float NoH)
{
    // specular sheen BRDF
    float D = distributionCloth(pixel.sheenRoughness, NoH);
    float V = visibilityCloth(NoV, NoL);

    return (D * V) * pixel.sheenColor;
}
#endif

#if defined(MATERIAL_HAS_CLEAR_COAT)
float clearCoatLobe(ShadingParams shading, PixelParams pixel,
    float3 h, float NoH, float LoH, float3 NxH, out float Fcc)
{
    // If the material has a normal map, we want to use the geometric normal
    // instead to avoid applying the normal map details to the clear coat layer
    float clearCoatNoH = NoH;
    float3 clearCoatNxH = NxH;

    // clear coat specular lobe
    float D = distributionClearCoat(
        pixel.clearCoatRoughness, clearCoatNoH, clearCoatNxH, h);
    float V = visibilityClearCoat(LoH);
    float F = F_Schlick(0.04, 1.0, LoH) * pixel.clearCoat; // fix IOR to 1.5

    Fcc = F;

    return D * V * F;
}
#endif

#if defined(MATERIAL_HAS_ANISOTROPY)
float3 anisotropicLobe(
    ShadingParams shading,
    PixelParams pixel,
    Light light,
    float3 h,
    float NoV,
    float NoL,
    float NoH,
    float LoH)
{
    float3 l = light.l;
    float3 t = pixel.anisotropicT;
    float3 b = pixel.anisotropicB;
    float3 v = shading.view;

    float ToV = dot(t, v);
    float BoV = dot(b, v);
    float ToL = dot(t, l);
    float BoL = dot(b, l);
    float ToH = dot(t, h);
    float BoH = dot(b, h);

    // Anisotropic parameters: at and ab are the roughness along the tangent and bitangent
    // to simplify materials, we derive them from a single roughness parameter
    // Kulla 2017, "Revisiting Physically Based Shading at Imageworks"
    float at = max(pixel.roughness * (1.0 + pixel.anisotropy), MIN_ROUGHNESS);
    float ab = max(pixel.roughness * (1.0 - pixel.anisotropy), MIN_ROUGHNESS);

    // specular anisotropic BRDF
    float D = distributionAnisotropic(at, ab, ToH, BoH, NoH);
    float V = visibilityAnisotropic(
        pixel.roughness, at, ab, ToV, BoV, ToL, BoL, NoV, NoL);
    float3 F = fresnel(pixel.f0, LoH);

    return (D * V) * F;
}
#endif

float3 isotropicLobe(PixelParams pixel, Light light, float3 h,
    float NoV, float NoL, float NoH, float LoH, float3 NxH)
{
    float D = distribution(pixel.roughness, NoH, NxH, h);
    float V = visibility(pixel.roughness, NoV, NoL);
    float3 F = fresnel(pixel.f0, LoH);

    return (D * V) * F;
}

float3 specularLobe(
    ShadingParams shading,
    PixelParams pixel,
    Light light,
    float3 h,
    float NoV,
    float NoL,
    float NoH,
    float LoH,
    float3 NxH)
{
    return isotropicLobe(pixel, light, h, NoV, NoL, NoH, LoH, NxH);
}

float3 diffuseLobe(PixelParams pixel, float NoV, float NoL, float LoH)
{
    return pixel.diffuseColor * diffuse(pixel.roughness, NoV, NoL, LoH);
}

/**
 * Evaluates lit materials with the standard shading model. This model comprises
 * of 2 BRDFs: an optional clear coat BRDF, and a regular surface BRDF.
 *
 * Surface BRDF
 * The surface BRDF uses a diffuse lobe and a specular lobe to render both
 * dielectrics and conductors. The specular lobe is based on the Cook-Torrance
 * micro-facet model (see brdf.fs for more details). In addition, the specular
 * can be either isotropic or anisotropic.
 *
 * Clear coat BRDF
 * The clear coat BRDF simulates a transparent, absorbing dielectric layer on
 * top of the surface. Its IOR is set to 1.5 (polyutherane) to simplify
 * our computations. This BRDF only contains a specular lobe and while based
 * on the Cook-Torrance microfacet model, it uses cheaper terms than the surface
 * BRDF's specular lobe (see brdf.fs).
 */
float3 surfaceShading(
    ShadingParams shading,
    PixelParams pixel,
    Light light,
    float occlusion,
    float translucency,
    float specularScale)
{
    float3 h = normalize(shading.view + light.l);

    float NoV = shading.NoV;
    float NoL = saturate(light.NoL);
    // Translucency widens the diffuse terminator; specular keeps the raw NoL at output.
    float wrap = saturate(translucency);
    float wrappedNoL = saturate(
        (dot(shading.normal, light.l) + wrap) / (1.0 + wrap));
    float NoH = saturate(dot(shading.normal, h));
    float LoH = saturate(dot(light.l, h));
    float3 NxH = cross(shading.normal, h);

    float3 Fr = specularLobe(shading, pixel, light, h, NoV, NoL, NoH, LoH, NxH);
    Fr *= PI;
    Fr *= specularScale;
    float3 Fd = diffuseLobe(pixel, NoV, wrappedNoL, LoH);
    Fd *= PI;

    // The energy compensation term is used to counteract the darkening effect
    // at high roughness. Each lobe gets its own terminator: wrappedNoL for
    // diffuse, raw NoL for specular, sheen, and clear coat.
    float3 color = Fd * wrappedNoL +
        Fr * pixel.energyCompensation * NoL;

#if defined(MATERIAL_HAS_SHEEN_COLOR)
    color *= pixel.sheenScaling;
    color += sheenLobe(pixel, NoV, NoL, NoH) * NoL;
#endif

#if defined(MATERIAL_HAS_CLEAR_COAT)
    float Fcc;
    float clearCoat = clearCoatLobe(shading, pixel, h, NoH, LoH, NxH, Fcc);
    float attenuation = 1.0 - Fcc;

    color *= attenuation;
    color += clearCoat * NoL;
#endif

    float3 litColor = (color * light.colorIntensity.rgb) *
        (light.colorIntensity.w * light.attenuation * occlusion);

    // Light transmitted through the surface, the far side glows, more so
    // looking toward the light.
    // Added once, after the terminator multiply, scaled by the caller's
    // shadow factor in occlusion.
    float scatter = saturate(dot(shading.view, -light.l));
    float transmitted = 0.5 *
        (saturate(0.3 - 0.7 * dot(shading.normal, light.l)) +
        scatter * scatter);
    litColor += pixel.diffuseColor * (wrap * transmitted * PI) *
        light.colorIntensity.rgb *
        (light.colorIntensity.w * light.attenuation * occlusion);

    return litColor;
}

#endif // SHADING_STANDARD_CGINC