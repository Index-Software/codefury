//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Volume.h"
#include "scene/SceneComponentRegistry.h"

SCENE_REGISTER_COMPONENT(CVolume);

void CVolume::RegisterSchema()
{
	const SceneComponentProperty_t properties[] =
	{
		SceneComponentProperty_t("isGlobal", &CVolume::m_IsGlobal),
		SceneComponentProperty_t(
			"ambientOcclusionIntensity",
			&CVolume::m_AmbientOcclusionIntensity),
		SceneComponentProperty_t(
			"ambientOcclusionRadius",
			&CVolume::m_AmbientOcclusionRadius),
		SceneComponentProperty_t(
			"ambientOcclusionDirectStrength",
			&CVolume::m_AmbientOcclusionDirectStrength),
	};
	CSceneComponentRegistry::Register<CVolume>("Volume", properties);
}