//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/collections/CLightCollection.h"
#include "ecs/EntityRegistry.h"
#include "ecs/components/Light.h"
#include "ecs/components/Transform.h"
#include "renderer/RenderQueue.h"

void CLightCollection::Collect(SceneCollectionContext_t& context)
{
	LightContext_t lightContext;
	for (int32 entityIndex = 0; entityIndex < context.m_Entities.Count(); entityIndex++)
	{
		uint32 hID = context.m_Entities[entityIndex];
		CLight* pLight = context.m_pRegistry->GetComponent<CLight>(hID);
		if (!pLight || lightContext.m_Count >= CF_MAX_LIGHTS)
		{
			continue;
		}

		CTransform* pTransform = context.m_pRegistry->GetComponent<CTransform>(hID);
		Light_t& light = lightContext.m_Lights[lightContext.m_Count++];
		light.m_WorldPosition = pTransform
			? pTransform->GetWorldPosition()
			: CVector3d(0.0, 0.0, 0.0);
		light.m_Position =
			(light.m_WorldPosition - context.m_CameraPos).ToVector3();
		light.m_Direction = pLight->m_Direction;
		light.m_Color = pLight->m_Color;
		light.m_Intensity = pLight->m_Intensity;
		light.m_Radius = pLight->m_Radius;
		light.m_ShadowCenterOffset = pLight->m_ShadowCenterOffset;
		light.m_ShadowDistance = pLight->m_ShadowDistance;
		light.m_ShadowOrthoSize = pLight->m_ShadowOrthoSize;
		light.m_ShadowNearPlane = pLight->m_ShadowNearPlane;
		light.m_ShadowFarPlane = pLight->m_ShadowFarPlane;
		light.m_ShadowResolution = pLight->m_ShadowResolution;
		light.m_ShadowStrength = pLight->m_ShadowStrength;
		light.m_ShadowBias = pLight->m_ShadowBias;
		light.m_ShadowCascadeCount = pLight->m_ShadowCascadeCount;
		light.m_ShadowCascadeSplits = pLight->m_ShadowCascadeSplits;
		light.m_Type = pLight->m_Type;
	}

	context.m_RenderQueueManager.SetLightContext(lightContext);
	context.m_RenderQueueManager.SetFog(context.m_Fog);
	context.m_RenderQueueManager.SetWind(context.m_Wind);
}