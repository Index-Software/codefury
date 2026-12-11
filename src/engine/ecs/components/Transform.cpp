//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Transform.h"
#include "scene/SceneComponentRegistry.h"

SCENE_REGISTER_COMPONENT(CTransform);

void CTransform::RegisterSchema()
{
	const SceneComponentProperty_t properties[] =
	{
		SceneComponentProperty_t("position", &CTransform::m_Position),
		SceneComponentProperty_t("rotation", &CTransform::m_Rotation),
		SceneComponentProperty_t("scale", &CTransform::m_Scale),
	};
	CSceneComponentRegistry::Register<CTransform>("Transform", properties);
}