//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "EntityRegistry.h"
#include "Entity.h"
#include "components/Camera.h"
#include "components/Transform.h"
#include "scene/SceneComponentRegistry.h"
#include "platform.h"
#include "dbg.h"
#include <string.h>

const int32 CEntityRegistry::s_MaxEntities;

CEntityRegistry::CEntityRegistry() :
	m_NextID(1),
	m_WorldFrameCounter(1),
	m_RecomputeCounter(0)
{
	Set(this);
}

CEntity CEntityRegistry::CreateEntity()
{
	if (m_Names.IsFull() || m_Components.IsFull() ||
		m_Parents.IsFull() || m_Children.IsFull())
	{
		Error(
			"[CEntityRegistry::CreateEntity] Maximum entity count "
			"exceeded: %d\n",
			s_MaxEntities);

		return CEntity();
	}

	uint32 hID = m_NextID++;
	m_Names.Insert(hID, CFixedString(""));
	m_Components.Insert(hID, CRefList<CEntityComponent>());
	m_Children.Insert(hID, CUtlVector<uint32>());
	m_Parents.Insert(hID, 0);

	return CEntity(hID, this);
}

CEntity CEntityRegistry::CreateEntity(const char* pName)
{
	CEntity entity = CreateEntity();
	if (!entity.IsValid())
	{
		return entity;
	}

	SetEntityName(entity.GetID(), pName);

	AddComponent<CTransform>(entity.GetID());

	return entity;
}

CEntity CEntityRegistry::CreateEntity(
	const char* pName,
	const CVector3d& position,
	const CVector3& rotation,
	const CVector3& scale)
{
	CEntity entity = CreateEntity(pName);
	CTransform* pTransform = GetTransformComponent(entity.GetID());
	if (pTransform)
	{
		pTransform->SetPosition(position);
		pTransform->SetRotation(rotation);
		pTransform->SetScale(scale);
	}

	return entity;
}

CUtlVector<CEntity> CEntityRegistry::FindEntities(
	const char* pComponentTypeName)
{
	const int32 typeId =
		CSceneComponentRegistry::FindTypeIdByTypeName(pComponentTypeName);

	CUtlVector<CEntity> result;
	if (typeId == 0)
	{
		return result;
	}

	for (int32 i = 0; i < m_Components.Count(); i++)
	{
		uint32 hID = m_Components.Key(i);
		const CUtlVector<CEntityComponent*>& components =
			m_Components.Element(i).Items();
		for (int32 j = 0; j < components.Count(); j++)
		{
			if (components[j]->IsType(typeId))
			{
				result.AddToTail(CEntity(hID, this));

				break;
			}
		}
	}

	return result;
}

CEntity CEntityRegistry::FindEntityByName(const char* pName)
{
	for (int32 i = 0; i < m_Names.Count(); i++)
	{
		if (m_Names.Element(i) == pName)
		{
			return CEntity(m_Names.Key(i), this);
		}
	}

	return CEntity();
}

void CEntityRegistry::SetEntityName(uint32 hID, const char* pName)
{
	int32 index = m_Names.Find(hID);
	if (index != m_Names.InvalidIndex())
	{
		m_Names.Element(index) = pName;
	}
}

const char* CEntityRegistry::GetEntityName(uint32 hID) const
{
	int32 index = m_Names.Find(hID);
	if (index != m_Names.InvalidIndex())
	{
		return m_Names.Element(index).c_str();
	}

	return CF_NULL;
}

void CEntityRegistry::DestroyEntity(uint32 hID)
{
	CUtlVector<uint32> doomed;
	doomed.AddToTail(hID);
	for (int32 i = 0; i < doomed.Count(); i++)
	{
		int32 childIndex = m_Children.Find(doomed[i]);
		if (childIndex == m_Children.InvalidIndex())
		{
			continue;
		}

		const CUtlVector<uint32>& children = m_Children.Element(childIndex);
		for (int32 j = 0; j < children.Count(); j++)
		{
			if (doomed.Find(children[j]) == -1)
			{
				doomed.AddToTail(children[j]);
			}
		}
	}

	int32 parentIndex = m_Parents.Find(hID);
	if (parentIndex != m_Parents.InvalidIndex() &&
		m_Parents.Element(parentIndex) != 0)
	{
		uint32 hParentID = m_Parents.Element(parentIndex);
		int32 parentChildrenIndex = m_Children.Find(hParentID);
		if (parentChildrenIndex != m_Children.InvalidIndex())
		{
			m_Children.Element(parentChildrenIndex).FindAndRemove(hID);
		}
	}

	for (int32 i = doomed.Count() - 1; i >= 0; i--)
	{
		uint32 hDoomedID = doomed[i];

		RemoveComponents(hDoomedID);

		m_Components.Remove(hDoomedID);
		m_Children.Remove(hDoomedID);
		m_Parents.Remove(hDoomedID);
		m_Names.Remove(hDoomedID);
	}
}

void CEntityRegistry::AddComponent(uint32 hID, CEntityComponent* pComp)
{
	if (pComp && hID != 0)
	{
		int32 index = m_Components.Find(hID);
		if (index == m_Components.InvalidIndex())
		{
			m_Components.Insert(hID, CRefList<CEntityComponent>());
			index = m_Components.Find(hID);
			if (index == m_Components.InvalidIndex())
			{
				return;
			}
		}

		pComp->m_TypeId =
			CSceneComponentRegistry::FindTypeIdByTypeName(pComp->TypeName());

		m_Components.Element(index).Add(pComp);
	}
}

void CEntityRegistry::RemoveComponents(uint32 hID)
{
	int32 index = m_Components.Find(hID);
	if (index != m_Components.InvalidIndex())
	{
		m_Components.Element(index).RemoveAll();
	}
}

const CUtlVector<CEntityComponent*>* CEntityRegistry::GetComponents(
	uint32 hID) const
{
	int32 index = m_Components.Find(hID);

	return (index != m_Components.InvalidIndex())
		? &m_Components.Element(index).Items()
		: CF_NULL;
}

CRef<CEntityComponent> CEntityRegistry::GetComponentByType(
	uint32 hID,
	const char* pTypeName)
{
	return CRef<CEntityComponent>(
		GetComponentByTypeId(
			hID,
			CSceneComponentRegistry::FindTypeIdByTypeName(pTypeName)));
}

const CEntityComponent* CEntityRegistry::GetComponentByType(
	uint32 hID,
	const char* pTypeName) const
{
	return GetComponentByTypeId(
		hID,
		CSceneComponentRegistry::FindTypeIdByTypeName(pTypeName));
}

CEntityComponent* CEntityRegistry::GetComponentByTypeId(
	uint32 hID,
	int32 typeId)
{
	if (typeId == 0)
	{
		return CF_NULL;
	}

	int32 index = m_Components.Find(hID);
	if (index == m_Components.InvalidIndex())
	{
		return CF_NULL;
	}

	const CUtlVector<CEntityComponent*>& components =
		m_Components.Element(index).Items();
	for (int32 i = 0; i < components.Count(); i++)
	{
		if (components[i]->IsType(typeId))
		{
			return components[i];
		}
	}

	return CF_NULL;
}

const CEntityComponent* CEntityRegistry::GetComponentByTypeId(
	uint32 hID,
	int32 typeId) const
{
	if (typeId == 0)
	{
		return CF_NULL;
	}

	int32 index = m_Components.Find(hID);
	if (index == m_Components.InvalidIndex())
	{
		return CF_NULL;
	}

	const CUtlVector<CEntityComponent*>& components =
		m_Components.Element(index).Items();
	for (int32 i = 0; i < components.Count(); i++)
	{
		if (components[i]->IsType(typeId))
		{
			return components[i];
		}
	}

	return CF_NULL;
}

void CEntityRegistry::SetParent(uint32 hID, uint32 hParentID)
{
	if (hID == 0)
	{
		return;
	}

	uint32 hAncestorID = hParentID;
	for (int32 step = 0;
		hAncestorID != 0 && step <= m_Parents.Count();
		step++)
	{
		if (hAncestorID == hID)
		{
			Error("[CEntityRegistry] SetParent would create a cycle\n");

			return;
		}

		hAncestorID = GetParent(hAncestorID);
	}

	int32 parentIndex = m_Parents.Find(hID);
	bool hasParentEntry = parentIndex != m_Parents.InvalidIndex();
	uint32 hOldParentID = hasParentEntry ? m_Parents.Element(parentIndex) : 0;

	if (hasParentEntry)
	{
		m_Parents.Element(parentIndex) = hParentID;
	}
	else if (m_Parents.Insert(hID, hParentID) == m_Parents.InvalidIndex())
	{
		return;
	}

	int32 childrenIndex = m_Children.InvalidIndex();
	if (hParentID != 0)
	{
		childrenIndex = m_Children.Find(hParentID);
		if (childrenIndex == m_Children.InvalidIndex())
		{
			childrenIndex = m_Children.Insert(hParentID, CUtlVector<uint32>());
		}

		if (childrenIndex == m_Children.InvalidIndex())
		{
			if (hasParentEntry)
			{
				int32 rollbackIndex = m_Parents.Find(hID);
				if (rollbackIndex != m_Parents.InvalidIndex())
				{
					m_Parents.Element(rollbackIndex) = hOldParentID;
				}
			}
			else
			{
				m_Parents.Remove(hID);
			}

			return;
		}
	}

	if (hasParentEntry && hOldParentID != 0)
	{
		int32 oldParentChildrenIndex = m_Children.Find(hOldParentID);
		if (oldParentChildrenIndex != m_Children.InvalidIndex())
		{
			m_Children.Element(oldParentChildrenIndex).FindAndRemove(hID);
		}
	}

	if (hParentID != 0)
	{
		m_Children.Element(childrenIndex).AddToTail(hID);
	}
}

uint32 CEntityRegistry::GetParent(uint32 hID) const
{
	int32 index = m_Parents.Find(hID);

	return (index != m_Parents.InvalidIndex()) ? m_Parents.Element(index) : 0;
}

const CUtlVector<uint32>* CEntityRegistry::GetChildren(uint32 hID) const
{
	int32 index = m_Children.Find(hID);

	return (index != m_Children.InvalidIndex())
		? &m_Children.Element(index)
		: CF_NULL;
}

static CVector3d TransformVector(
	const CMatrix4& basis,
	const CVector3d& value)
{
	return CVector3d(
		float64(basis.m_Data[0]) * value.m_X +
			float64(basis.m_Data[4]) * value.m_Y +
			float64(basis.m_Data[8]) * value.m_Z,
		float64(basis.m_Data[1]) * value.m_X +
			float64(basis.m_Data[5]) * value.m_Y +
			float64(basis.m_Data[9]) * value.m_Z,
		float64(basis.m_Data[2]) * value.m_X +
			float64(basis.m_Data[6]) * value.m_Y +
			float64(basis.m_Data[10]) * value.m_Z);
}

void CEntityRegistry::ComputeWorldState(
	uint32 hID,
	CMatrix4& outBasis,
	CVector3d& outPosition) const
{
	m_AncestorScratch.RemoveAll();

	uint32 hCurrentID = hID;
	int32 steps = 0;
	while (hCurrentID != 0 && steps <= m_Parents.Count())
	{
		steps++;
		m_AncestorScratch.AddToTail(hCurrentID);
		hCurrentID = GetParent(hCurrentID);
	}

	outBasis = CMatrix4(1.0f);
	outPosition = CVector3d(0.0, 0.0, 0.0);
	for (int32 i = m_AncestorScratch.Count() - 1; i >= 0; i--)
	{
		const CTransform* pTransform =
			GetComponent<CTransform>(m_AncestorScratch[i]);
		if (pTransform)
		{
			outPosition = outPosition +
				TransformVector(outBasis, pTransform->m_Position);
			outBasis = outBasis * pTransform->GetBasisMatrix();
		}
	}

	m_AncestorScratch.RemoveAll();
}

CMatrix4 CEntityRegistry::GetWorldMatrix(uint32 hID) const
{
	CMatrix4 basis;
	CVector3d position;
	ComputeWorldState(hID, basis, position);
	basis.m_Data[12] = float32(position.m_X);
	basis.m_Data[13] = float32(position.m_Y);
	basis.m_Data[14] = float32(position.m_Z);

	return basis;
}

void CEntityRegistry::UpdateWorldMatrices(const CUtlVector<uint32>& entities)
{
	BeginWorldFrame();

	for (int32 i = 0; i < entities.Count(); i++)
	{
		UpdateWorldMatrix(entities[i]);
	}
}

void CEntityRegistry::UpdateWorldMatrix(uint32 hID)
{
	if (hID == 0)
	{
		return;
	}

	m_WorldChain.RemoveAll();
	m_WorldChainTransforms.RemoveAll();

	CMatrix4 parentBasis(1.0f);
	CVector3d parentPosition(0.0, 0.0, 0.0);
	uint32 parentStamp = 0;
	uint32 stampedAncestorID = 0;
	uint32 hCurrentID = hID;
	int32 steps = 0;
	while (hCurrentID != 0 && steps <= m_Parents.Count())
	{
		steps++;

		CTransform* pTransform = GetTransformComponent(hCurrentID);
		if (pTransform && pTransform->m_WorldFrame == m_WorldFrameCounter)
		{
			parentBasis = pTransform->m_WorldBasis;
			parentPosition = pTransform->m_WorldPosition;
			parentStamp = pTransform->m_RecomputeStamp;
			stampedAncestorID = hCurrentID;

			break;
		}

		m_WorldChain.AddToTail(hCurrentID);
		m_WorldChainTransforms.AddToTail(pTransform);
		hCurrentID = GetParent(hCurrentID);
	}

	for (int32 i = m_WorldChain.Count() - 1; i >= 0; i--)
	{
		CTransform* pTransform = m_WorldChainTransforms[i];
		if (!pTransform)
		{
			continue;
		}

		uint32 parentID = (i + 1 < m_WorldChain.Count())
			? m_WorldChain[i + 1]
			: stampedAncestorID;
		bool isClean = pTransform->m_HasWorldMatrix &&
			pTransform->m_CachedPosition == pTransform->m_Position &&
			pTransform->m_CachedRotation == pTransform->m_Rotation &&
			pTransform->m_CachedScale == pTransform->m_Scale &&
			pTransform->m_ConsumedParentID == parentID &&
			pTransform->m_ConsumedParentStamp == parentStamp;
		if (isClean)
		{
			pTransform->m_WorldFrame = m_WorldFrameCounter;
			parentBasis = pTransform->m_WorldBasis;
			parentPosition = pTransform->m_WorldPosition;
			parentStamp = pTransform->m_RecomputeStamp;

			continue;
		}

		CMatrix4 worldBasis = parentBasis * pTransform->GetBasisMatrix();
		CVector3d worldPosition = parentPosition +
			TransformVector(parentBasis, pTransform->m_Position);
		pTransform->SetWorldState(worldBasis, worldPosition);
		pTransform->m_WorldFrame = m_WorldFrameCounter;
		pTransform->m_CachedPosition = pTransform->m_Position;
		pTransform->m_CachedRotation = pTransform->m_Rotation;
		pTransform->m_CachedScale = pTransform->m_Scale;
		pTransform->m_ConsumedParentID = parentID;
		pTransform->m_ConsumedParentStamp = parentStamp;
		pTransform->m_RecomputeStamp = AllocateRecomputeStamp();
		parentBasis = worldBasis;
		parentPosition = worldPosition;
		parentStamp = pTransform->m_RecomputeStamp;
	}

	m_WorldChain.RemoveAll();
	m_WorldChainTransforms.RemoveAll();
}

CVector3d CEntityRegistry::GetWorldPosition(uint32 hID) const
{
	CMatrix4 basis;
	CVector3d position;
	ComputeWorldState(hID, basis, position);

	return position;
}

CCamera* CEntityRegistry::GetCameraComponent(uint32 hID)
{
	static const int32 typeId =
		CSceneComponentRegistry::FindTypeIdByTypeName("CCamera");

	int32 index = m_Components.Find(hID);
	if (index == m_Components.InvalidIndex())
	{
		return CF_NULL;
	}

	const CUtlVector<CEntityComponent*>& components =
		m_Components.Element(index).Items();
	for (int32 i = 0; i < components.Count(); i++)
	{
		CEntityComponent* pComp = components[i];
		if (pComp && pComp->IsType(typeId))
		{
			return static_cast<CCamera*>(pComp);
		}
	}

	return CF_NULL;
}

CTransform* CEntityRegistry::GetTransformComponent(uint32 hID)
{
	static const int32 typeId =
		CSceneComponentRegistry::FindTypeIdByTypeName("CTransform");

	int32 index = m_Components.Find(hID);
	if (index == m_Components.InvalidIndex())
	{
		return CF_NULL;
	}

	const CUtlVector<CEntityComponent*>& components =
		m_Components.Element(index).Items();
	for (int32 i = 0; i < components.Count(); i++)
	{
		CEntityComponent* pComp = components[i];
		if (pComp && pComp->IsType(typeId))
		{
			return static_cast<CTransform*>(pComp);
		}
	}

	return CF_NULL;
}

void CEntityRegistry::BeginWorldFrame()
{
	m_WorldFrameCounter++;
	if (m_WorldFrameCounter != 0)
	{
		return;
	}

	const int32 typeId =
		CSceneComponentRegistry::FindTypeIdByTypeName("CTransform");

	for (int32 i = 0; i < m_Components.Count(); i++)
	{
		const CUtlVector<CEntityComponent*>& components =
			m_Components.Element(i).Items();
		for (int32 j = 0; j < components.Count(); j++)
		{
			CEntityComponent* pComponent = components[j];
			if (pComponent && pComponent->IsType(typeId))
			{
				static_cast<CTransform*>(pComponent)->m_WorldFrame = 0;
			}
		}
	}

	m_WorldFrameCounter = 1;
}

uint32 CEntityRegistry::AllocateRecomputeStamp()
{
	m_RecomputeCounter++;
	if (m_RecomputeCounter != 0)
	{
		return m_RecomputeCounter;
	}

	const int32 typeId =
		CSceneComponentRegistry::FindTypeIdByTypeName("CTransform");

	for (int32 i = 0; i < m_Components.Count(); i++)
	{
		const CUtlVector<CEntityComponent*>& components =
			m_Components.Element(i).Items();
		for (int32 j = 0; j < components.Count(); j++)
		{
			CEntityComponent* pComponent = components[j];
			if (pComponent && pComponent->IsType(typeId))
			{
				CTransform* pTransform = static_cast<CTransform*>(pComponent);
				pTransform->m_RecomputeStamp = 0;
				pTransform->m_ConsumedParentStamp = 0;
			}
		}
	}

	m_RecomputeCounter = 1;

	return m_RecomputeCounter;
}