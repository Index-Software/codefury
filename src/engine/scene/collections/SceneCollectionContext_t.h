//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENECOLLECTIONCONTEXT_H
#define SCENECOLLECTIONCONTEXT_H

#pragma once

#include "renderer/RenderTypes.h"
#include "renderer/Skybox.h"
#include "utils/UtlVector.h"
#include "mathsfury/Vector3d.h"

class CCamera;
class CEntityRegistry;
class CRenderQueueManager;
class IRenderer;

struct SceneCollectionContext_t
{
	const CUtlVector<uint32>& m_Entities;
	CEntityRegistry* m_pRegistry;
	CRef<CSkybox> m_pSkybox;
	const Fog_t& m_Fog;
	const Wind_t& m_Wind;
	bool& m_HasWarnedSecondTerrain;
	CRenderQueueManager& m_RenderQueueManager;
	IRenderer& m_Renderer;
	CCamera* m_pCamera;
	CVector3d m_CameraPos;
	float32 m_LodBias;
	float32 m_TanHalfFOV;
	bool m_HasValidFov;

	SceneCollectionContext_t(
		const CUtlVector<uint32>& entities,
		CEntityRegistry* pRegistry,
		const CRef<CSkybox>& pSkybox,
		const Fog_t& fog,
		const Wind_t& wind,
		bool& hasWarnedSecondTerrain,
		CRenderQueueManager& renderQueueManager,
		IRenderer& renderer,
		CCamera* pCamera,
		const CVector3d& cameraPos) :
		m_Entities(entities),
		m_pRegistry(pRegistry),
		m_pSkybox(pSkybox),
		m_Fog(fog),
		m_Wind(wind),
		m_HasWarnedSecondTerrain(hasWarnedSecondTerrain),
		m_RenderQueueManager(renderQueueManager),
		m_Renderer(renderer),
		m_pCamera(pCamera),
		m_CameraPos(cameraPos),
		m_LodBias(0.0f),
		m_TanHalfFOV(0.0f),
		m_HasValidFov(false)
	{
	}
};

#endif // SCENECOLLECTIONCONTEXT_H