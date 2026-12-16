//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCENE_H
#define SCENE_H

#pragma once

#include "renderer/Renderer.h"
#include "WrenBind.h"
#include "renderer/RenderQueue.h"
#include "renderer/Skybox.h"
#include "utils/UtlVector.h"
#include "ecs/Entity.h"

class CRenderQueueManager;
class CEntityRegistry;
class CCamera;

class CScene : public CWrenBindSingleton<CScene>
{
	WREN_SINGLETON_DECL()
public:
	CScene() :
		m_pRegistry(CF_NULL),
		m_Fog(),
		m_Wind(),
		m_hMainCamera(0),
		m_pFrameCamera(CF_NULL)
	{
		Set(this);
	}

	explicit CScene(CEntityRegistry* pRegistry) :
		m_pRegistry(pRegistry),
		m_Fog(),
		m_Wind(),
		m_hMainCamera(0),
		m_pFrameCamera(CF_NULL)
	{
		Set(this);
	}

	~CScene()
	{
		Clear();
	}

	CEntity CreateEntity() WREN_BIND_SINGLETON("createEntity()", s_pScene);
	CEntity CreateEntity(const char* pName)
		WREN_BIND_SINGLETON("createEntity(_)", s_pScene);
	CEntity CreateEntity(
		const char* pName,
		const CVector3d& position,
		const CVector3& rotation = CVector3(0.0f, 0.0f, 0.0f),
		const CVector3& scale = CVector3(1.0f, 1.0f, 1.0f))
		WREN_BIND_FWD(
			"createEntity(_,_)", "WrenFwd_CScene_CreateEntity2")
		WREN_BIND_FWD(
			"createEntity(_,_,_)", "WrenFwd_CScene_CreateEntity3")
		WREN_BIND_SINGLETON("createEntity(_,_,_,_)", s_pScene);
	void AddEntity(uint32 hID) WREN_BIND_SINGLETON("addEntity(_)", s_pScene);
	void RemoveEntity(uint32 hID)
		WREN_BIND_SINGLETON("removeEntity(_)", s_pScene);
	void Clear() WREN_BIND_SINGLETON("clear()", s_pScene);
	bool Contains(uint32 hID) const
		WREN_BIND_SINGLETON("contains(_)", s_pScene);
	bool LoadScene(const char* pPath)
		WREN_BIND_SINGLETON("loadScene(_)", s_pScene);
	CEntity Instantiate(const char* pPath, const char* pEntityName)
		WREN_BIND_SINGLETON("instantiate(_,_)", s_pScene);
	CEntity Instantiate(
		const char* pPath,
		const char* pEntityName,
		uint32 hParentID)
		WREN_BIND_SINGLETON("instantiate(_,_,_)", s_pScene);

	void SetSkybox(CSkybox* pSkybox)
		WREN_BIND_SINGLETON("setSkybox(_)", s_pScene);
	CRef<CSkybox> GetSkybox() const WREN_BIND_SINGLETON("getSkybox()", s_pScene)
	{
		return m_pSkybox;
	}

	void SetFogColor(const CColor& color)
		WREN_BIND_SINGLETON("setFogColor(_)", s_pScene);
	const CColor& GetFogColor() const
		WREN_BIND_SINGLETON("getFogColor()", s_pScene);
	void SetFogDensity(float32 density)
		WREN_BIND_SINGLETON("setFogDensity(_)", s_pScene);
	float32 GetFogDensity() const
		WREN_BIND_SINGLETON("getFogDensity()", s_pScene);
	void SetFogHeightFalloff(float32 heightFalloff)
		WREN_BIND_SINGLETON("setFogHeightFalloff(_)", s_pScene);
	float32 GetFogHeightFalloff() const
		WREN_BIND_SINGLETON("getFogHeightFalloff()", s_pScene);
	void SetFogHeight(float32 height)
		WREN_BIND_SINGLETON("setFogHeight(_)", s_pScene);
	float32 GetFogHeight() const
		WREN_BIND_SINGLETON("getFogHeight()", s_pScene);
	void SetFogStartDistance(float32 startDistance)
		WREN_BIND_SINGLETON("setFogStartDistance(_)", s_pScene);
	float32 GetFogStartDistance() const
		WREN_BIND_SINGLETON("getFogStartDistance()", s_pScene);
	void SetFogMaxOpacity(float32 maxOpacity)
		WREN_BIND_SINGLETON("setFogMaxOpacity(_)", s_pScene);
	float32 GetFogMaxOpacity() const
		WREN_BIND_SINGLETON("getFogMaxOpacity()", s_pScene);

	void SetWindDirection(float32 x, float32 z)
		WREN_BIND_SINGLETON("setWindDirection(_,_)", s_pScene);
	float32 GetWindDirectionX() const
		WREN_BIND_SINGLETON("getWindDirectionX()", s_pScene);
	float32 GetWindDirectionZ() const
		WREN_BIND_SINGLETON("getWindDirectionZ()", s_pScene);
	void SetWindStrength(float32 strength)
		WREN_BIND_SINGLETON("setWindStrength(_)", s_pScene);
	float32 GetWindStrength() const
		WREN_BIND_SINGLETON("getWindStrength()", s_pScene);
	void SetWindSpeed(float32 speed)
		WREN_BIND_SINGLETON("setWindSpeed(_)", s_pScene);
	float32 GetWindSpeed() const
		WREN_BIND_SINGLETON("getWindSpeed()", s_pScene);

	void SetMainCamera(uint32 hEntity) WREN_BIND_SINGLETON(
		"setMainCamera(_)",
		s_pScene)
	{
		m_hMainCamera = hEntity;
	}

	uint32 GetMainCameraHandle() const WREN_BIND_SINGLETON(
		"getMainCamera()", s_pScene)
	{
		return m_hMainCamera;
	}

	uint32 GetMainCameraEntity() const;
	CCamera* GetMainCamera() const;

	void Update(
		CRenderQueueManager& renderQueueManager,
		IRenderer& renderer);

	void Render(
		CRenderQueueManager& renderQueueManager,
		IRenderer& renderer);

private:
	CUtlVector<uint32> m_Entities;
	CEntityRegistry* m_pRegistry;
	CRef<CSkybox> m_pSkybox;
	Fog_t m_Fog;
	Wind_t m_Wind;
	uint32 m_hMainCamera;
	CCamera* m_pFrameCamera;
};

#endif // SCENE_H