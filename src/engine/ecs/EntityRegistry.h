//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef ENTITY_REGISTRY_H
#define ENTITY_REGISTRY_H

#pragma once

#include "Entity.h"
#include "EntityComponent.h"
#include "utils/RefCounted.h"
#include "utils/UtlVector.h"
#include "utils/UtlMap.h"
#include "utils/FixedString.h"
#include "mathsfury/Maths.h"
#include "WrenBind.h"
#include "scene/SceneComponentRegistry.h"

class CCamera;
class CTransform;

class CEntityRegistry : public CWrenBindSingleton<CEntityRegistry>
{
	WREN_SINGLETON_DECL()
public:
	CEntityRegistry();

	CEntity CreateEntity() WREN_BIND_SINGLETON("createEntity()", s_pRegistry);
	CEntity CreateEntity(const char* pName)
		WREN_BIND_SINGLETON("createEntity(_)", s_pRegistry);
	CEntity CreateEntity(
		const char* pName,
		const CVector3d& position,
		const CVector3& rotation = CVector3(0.0f, 0.0f, 0.0f),
		const CVector3& scale = CVector3(1.0f, 1.0f, 1.0f))
		WREN_BIND_FWD(
			"createEntity(_,_)", "WrenFwd_CEntityRegistry_CreateEntity2")
		WREN_BIND_FWD(
			"createEntity(_,_,_)", "WrenFwd_CEntityRegistry_CreateEntity3")
		WREN_BIND_SINGLETON("createEntity(_,_,_,_)", s_pRegistry);
	CUtlVector<CEntity> FindEntities(const char* pComponentTypeName)
		WREN_BIND_SINGLETON("findEntities(_)", s_pRegistry);
	CEntity FindEntityByName(const char* pName)
		WREN_BIND_SINGLETON("findEntityByName(_)", s_pRegistry);
	void SetEntityName(uint32 hID, const char* pName)
		WREN_BIND_SINGLETON("setEntityName(_,_)", s_pRegistry);
	const char* GetEntityName(uint32 hID) const
		WREN_BIND_SINGLETON("getEntityName(_)", s_pRegistry);
	void DestroyEntity(uint32 hID)
		WREN_BIND_SINGLETON("destroyEntity(_)", s_pRegistry);

	void AddComponent(uint32 hID, CEntityComponent* pComp)
		WREN_BIND_FWD(
			"addComponent(_,_)", "WrenFwd_CEntityRegistry_AddComponent");
	template<typename T>
	T* AddComponent(uint32 hID)
	{
		if (hID == 0)
		{
			return CF_NULL;
		}

		CRef<T> component = CRef<T>::Create();
		if (!component.IsValid())
		{
			return CF_NULL;
		}

		AddComponent(hID, component.Get());

		int32 index = m_Components.Find(hID);
		if (index == m_Components.InvalidIndex())
		{
			return CF_NULL;
		}

		const CUtlVector<CEntityComponent*>& components =
			m_Components.Element(index).Items();
		for (int32 i = 0; i < components.Count(); i++)
		{
			if (components[i] == static_cast<CEntityComponent*>(component.Get()))
			{
				return component.Get();
			}
		}

		return CF_NULL;
	}

	void RemoveComponents(uint32 hID)
		WREN_BIND_SINGLETON("removeComponents(_)", s_pRegistry);
	const CUtlVector<CEntityComponent*>* GetComponents(uint32 hID) const;

	CRef<CEntityComponent> GetComponentByType(uint32 hID, const char* pTypeName)
		WREN_BIND_SINGLETON("getComponent(_,_)", s_pRegistry)
		WREN_BIND_SINGLETON("getComponentByType(_,_)", s_pRegistry);
	const CEntityComponent* GetComponentByType(
		uint32 hID,
		const char* pTypeName) const;

	template<typename T>
	T* GetComponent(uint32 hID)
	{
		static const int32 s_TypeId =
			CSceneComponentRegistry::FindTypeIdByTypeName(T().TypeName());

		return static_cast<T*>(GetComponentByTypeId(hID, s_TypeId));
	}

	template<typename T>
	const T* GetComponent(uint32 hID) const
	{
		static const int32 s_TypeId =
			CSceneComponentRegistry::FindTypeIdByTypeName(T().TypeName());

		return static_cast<const T*>(GetComponentByTypeId(hID, s_TypeId));
	}

	void SetParent(uint32 hID, uint32 hParentID)
		WREN_BIND_SINGLETON("setParent(_,_)", s_pRegistry);
	uint32 GetParent(uint32 hID) const
		WREN_BIND_SINGLETON("getParent(_)", s_pRegistry);
	const CUtlVector<uint32>* GetChildren(uint32 hID) const
		WREN_BIND_SINGLETON("getChildren(_)", s_pRegistry);
	CMatrix4 GetWorldMatrix(uint32 hID) const;
	void UpdateWorldMatrices(const CUtlVector<uint32>& entities);
	void UpdateWorldMatrix(uint32 hID);
	uint32 GetWorldFrame() const
	{
		return m_WorldFrameCounter;
	}

	CVector3d GetWorldPosition(uint32 hID) const
		WREN_BIND_SINGLETON("getWorldPosition(_)", s_pRegistry);
	CCamera* GetCameraComponent(uint32 hID);
	CTransform* GetTransformComponent(uint32 hID);
private:
	static const int32 s_MaxEntities = 8192;

	CEntityComponent* GetComponentByTypeId(uint32 hID, int32 typeId);
	const CEntityComponent* GetComponentByTypeId(
		uint32 hID,
		int32 typeId) const;

	void ComputeWorldState(
		uint32 hID,
		CMatrix4& outBasis,
		CVector3d& outPosition) const;

	void BeginWorldFrame();
	uint32 AllocateRecomputeStamp();

	CUtlMap<uint32, CFixedString, s_MaxEntities> m_Names;
	CUtlMap<uint32, CRefList<CEntityComponent>, s_MaxEntities> m_Components;
	CUtlMap<uint32, uint32, s_MaxEntities> m_Parents;
	CUtlMap<uint32, CUtlVector<uint32>, s_MaxEntities> m_Children;
	CUtlVector<uint32> m_WorldChain;
	CUtlVector<CTransform*> m_WorldChainTransforms;
	mutable CUtlVector<uint32> m_AncestorScratch;

	uint32 m_NextID;
	uint32 m_WorldFrameCounter;
	uint32 m_RecomputeCounter;
};

#endif // ENTITY_REGISTRY_H