//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Light.h"
#include "scene/SceneComponentRegistry.h"

SCENE_REGISTER_COMPONENT(CLight);

template<>
struct ScenePropertyTraits_t<LightType_t::Enum> :
	ScenePropertyRange_t<
		LightType_t::Point,
		LightType_t::Directional>
{
	static bool From(
		const SceneValue_t& value,
		LightType_t::Enum& outValue)
	{
		if (value.m_Type != SceneValueType_t::Int ||
			value.m_Int < Min ||
			value.m_Int > Max)
		{
			return false;
		}

		outValue = static_cast<LightType_t::Enum>(value.m_Int);

		return true;
	}
};

template<>
struct ScenePropertyTraits_t<ShadowCascadeSplits_t> :
	ScenePropertyRange_t<>
{
	static bool From(
		const SceneValue_t& value,
		ShadowCascadeSplits_t& outValue)
	{
		outValue = ShadowCascadeSplits_t();

		if (value.m_Type == SceneValueType_t::Null)
		{
			return true;
		}

		if (value.m_Type != SceneValueType_t::Array ||
			value.m_Elements.Count() > ShadowCascadeSplits_t::MaxCount)
		{
			return false;
		}

		float32 splits[ShadowCascadeSplits_t::MaxCount] = { 0.0f };
		for (int32 i = 0; i < value.m_Elements.Count(); i++)
		{
			if (!SceneElementToFloat(value.m_Elements[i], splits[i]))
			{
				return false;
			}
		}

		return outValue.Set(splits, value.m_Elements.Count());
	}
};

void CLight::RegisterSchema()
{
	const SceneComponentProperty_t properties[] =
	{
		SceneComponentProperty_t("color", &CLight::m_Color),
		SceneComponentProperty_t("direction", &CLight::m_Direction),
		SceneComponentProperty_t("intensity", &CLight::m_Intensity),
		SceneComponentProperty_t("radius", &CLight::m_Radius),
		SceneComponentProperty_t(
			"shadowCenterOffset",
			&CLight::m_ShadowCenterOffset),
		SceneComponentProperty_t("shadowDistance", &CLight::m_ShadowDistance),
		SceneComponentProperty_t("shadowOrthoSize", &CLight::m_ShadowOrthoSize),
		SceneComponentProperty_t("shadowNearPlane", &CLight::m_ShadowNearPlane),
		SceneComponentProperty_t("shadowFarPlane", &CLight::m_ShadowFarPlane),
		SceneComponentProperty_t(
			"shadowResolution",
			&CLight::m_ShadowResolution),
		SceneComponentProperty_t("shadowStrength", &CLight::m_ShadowStrength),
		SceneComponentProperty_t("shadowBias", &CLight::m_ShadowBias),
		SceneComponentProperty_t(
			"shadowCascadeCount",
			&CLight::m_ShadowCascadeCount),
		SceneComponentProperty_t(
			"shadowCascadeSplits",
			&CLight::m_ShadowCascadeSplits),
		SceneComponentProperty_t("type", &CLight::m_Type),
	};
	CSceneComponentRegistry::Register<CLight>("Light", properties);
}