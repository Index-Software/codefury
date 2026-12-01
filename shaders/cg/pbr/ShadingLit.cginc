#ifndef SHADING_LIT_CGINC
#define SHADING_LIT_CGINC

#include "BRDF.cginc"
#include "MaterialInputs.cginc"
#include "CommonMaterial.cginc"
#include "CommonShading.cginc"
#include "CommonOcclusion.cginc"
#include "CommonLighting.cginc"
#include "LightIndirect.cginc"
#include "ShadingStandard.cginc"

#if defined(GEOMETRIC_SPECULAR_AA)
float normalFiltering(float perceptualRoughness, const float3 worldNormal)
{
    // Kaplanyan 2016, "Stable specular highlights"
    // Tokuyoshi 2017, "Error Reduction and Simplification for Shading Anti-Aliasing"
    // Tokuyoshi and Kaplanyan 2019, "Improved Geometric Specular Antialiasing"

    // This implementation is meant for deferred rendering in the original paper but
    // we use it in forward rendering as well (as discussed in Tokuyoshi and Kaplanyan
    // 2019). The main reason is that the forward version requires an expensive transform
    // of the half vector by the tangent frame for every light. This is therefore an
    // approximation but it works well enough for our needs and provides an improvement
    // over our original implementation based on Vlachos 2015, "Advanced VR Rendering".

    float3 du = ddx(worldNormal);
    float3 dv = ddy(worldNormal);

    float variance = g_SpecularAAParams.x * (dot(du, du) + dot(dv, dv));

    float roughness = perceptualRoughnessToRoughness(perceptualRoughness);
    float kernelRoughness = min(2.0 * variance, g_SpecularAAParams.y);
    float squareRoughness = saturate(roughness * roughness + kernelRoughness);

    return roughnessToPerceptualRoughness(sqrt(squareRoughness));
}
#endif

void getCommonPixelParams(
    const MaterialInputs material,
    inout PixelParams pixel)
{
    float4 baseColor = material.baseColor;

    pixel.diffuseColor = computeDiffuseColor(baseColor, material.metallic);
    float reflectance = computeDielectricF0(material.reflectance);
    pixel.f0 = computeF0(baseColor, material.metallic, reflectance);
}

void getSheenPixelParams(
    const ShadingParams shading,
    const MaterialInputs material,
    inout PixelParams pixel)
{
#if defined(MATERIAL_HAS_SHEEN_COLOR)
    pixel.sheenColor = material.sheenColor;

    float sheenPerceptualRoughness = material.sheenRoughness;
    sheenPerceptualRoughness = clamp(
        sheenPerceptualRoughness, MIN_PERCEPTUAL_ROUGHNESS, 1.0);

#if defined(GEOMETRIC_SPECULAR_AA)
    sheenPerceptualRoughness =
        normalFiltering(sheenPerceptualRoughness, shading.geometricNormal);
#endif

    pixel.sheenPerceptualRoughness = sheenPerceptualRoughness;
    pixel.sheenRoughness =
        perceptualRoughnessToRoughness(sheenPerceptualRoughness);
#endif
}

void getClearCoatPixelParams(
    const ShadingParams shading,
    const MaterialInputs material,
    inout PixelParams pixel)
{
#if defined(MATERIAL_HAS_CLEAR_COAT)
    pixel.clearCoat = material.clearCoat;

    // Clamp the clear coat roughness to avoid divisions by 0
    float clearCoatPerceptualRoughness = material.clearCoatRoughness;
    clearCoatPerceptualRoughness =
            clamp(clearCoatPerceptualRoughness, MIN_PERCEPTUAL_ROUGHNESS, 1.0);

#if defined(GEOMETRIC_SPECULAR_AA)
    clearCoatPerceptualRoughness =
        normalFiltering(clearCoatPerceptualRoughness, shading.geometricNormal);
#endif

    pixel.clearCoatPerceptualRoughness = clearCoatPerceptualRoughness;
    pixel.clearCoatRoughness =
        perceptualRoughnessToRoughness(clearCoatPerceptualRoughness);
#endif
}

void getRoughnessPixelParams(
    const ShadingParams shading,
    const MaterialInputs material,
    inout PixelParams pixel)
{
    float perceptualRoughness = material.roughness;

    // This is used by the refraction code and must be saved before we apply specular AA
    pixel.perceptualRoughnessUnclamped = perceptualRoughness;

#if defined(GEOMETRIC_SPECULAR_AA)
    perceptualRoughness = normalFiltering(perceptualRoughness, shading.geometricNormal);
#endif

#if defined(MATERIAL_HAS_CLEAR_COAT) && defined(MATERIAL_HAS_CLEAR_COAT_ROUGHNESS)
    // This is a hack but it will do: the base layer must be at least as rough
    // as the clear coat layer to take into account possible diffusion by the
    // top layer
    float basePerceptualRoughness = max(perceptualRoughness, pixel.clearCoatPerceptualRoughness);
    perceptualRoughness = lerp(perceptualRoughness, basePerceptualRoughness, pixel.clearCoat);
#endif

    // Clamp the roughness to a minimum value to avoid divisions by 0 during lighting
    pixel.perceptualRoughness = clamp(perceptualRoughness, MIN_PERCEPTUAL_ROUGHNESS, 1.0);
    // Remaps the roughness to a perceptually linear roughness (roughness^2)
    pixel.roughness = perceptualRoughnessToRoughness(pixel.perceptualRoughness);
}

void getAnisotropyPixelParams(
    const ShadingParams shading,
    const MaterialInputs material,
    inout PixelParams pixel)
{
#if defined(MATERIAL_HAS_ANISOTROPY)
    float3 direction = material.anisotropyDirection;
    pixel.anisotropy = material.anisotropy;
    pixel.anisotropicT = normalize(mul(shading.tangentToWorld, direction));
    pixel.anisotropicB =
        normalize(cross(shading.geometricNormal, pixel.anisotropicT));
#endif
}

void getEnergyCompensationPixelParams(
    const ShadingParams shading,
    inout PixelParams pixel)
{
    // Pre-filtered DFG term used for image-based lighting
    pixel.dfg = prefilteredDFG(pixel.perceptualRoughness, shading.NoV);

    // Energy compensation for multiple scattering in a microfacet model
    // See "Multiple-Scattering Microfacet BSDFs with the Smith Model"
    pixel.energyCompensation = 1.0 + pixel.f0 * (1.0 / pixel.dfg.yyy - 1.0);

#if defined(MATERIAL_HAS_SHEEN_COLOR)
    pixel.sheenDFG = prefilteredDFG(pixel.sheenPerceptualRoughness, shading.NoV).z;
    pixel.sheenScaling = 1.0 - max3(pixel.sheenColor) * pixel.sheenDFG;
#endif
}

/**
 * Computes all the parameters required to shade the current pixel/fragment.
 * These parameters are derived from the MaterialInputs structure computed
 * by the user's material code.
 *
 * This function is also responsible for discarding the fragment when alpha
 * testing fails.
 */
void getPixelParams(
    const ShadingParams shading,
    const MaterialInputs material,
    out PixelParams pixel)
{
    pixel = (PixelParams)0;
    getCommonPixelParams(material, pixel);
    getSheenPixelParams(shading, material, pixel);
    getClearCoatPixelParams(shading, material, pixel);
    getRoughnessPixelParams(shading, material, pixel);
    getAnisotropyPixelParams(shading, material, pixel);
    getEnergyCompensationPixelParams(shading, pixel);
}

#endif // SHADING_LIT_CGINC