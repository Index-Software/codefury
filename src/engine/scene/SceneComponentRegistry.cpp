//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/SceneComponentRegistry.h"
#include "scene/SceneData.h"
#include "dbg.h"
#include <string.h>

CUtlVector<SceneComponentType_t>& CSceneComponentRegistry::Instance()
{
	static CUtlVector<SceneComponentType_t> s_Types;

	return s_Types;
}

SceneComponentType_t* CSceneComponentRegistry::FindTypeMutable(
	const char* pTypeName)
{
	if (!pTypeName)
	{
		return CF_NULL;
	}

	CUtlVector<SceneComponentType_t>& types = Instance();
	for (int32 i = 0; i < types.Count(); i++)
	{
		if (strcmp(types[i].m_TypeName.c_str(), pTypeName) == 0)
		{
			return &types[i];
		}
	}

	return CF_NULL;
}

void CSceneComponentRegistry::Register(
	const char* pTypeName,
	SceneComponentFactory_t pFactory,
	const SceneComponentProperty_t* pProperties,
	int32 count)
{
	if (!pTypeName || !pTypeName[0])
	{
		return;
	}

	if (FindTypeMutable(pTypeName))
	{
		Warning(
			"[CSceneComponentRegistry] Duplicate schema for %s\n",
			pTypeName);

		return;
	}

	SceneComponentType_t type;
	type.m_TypeName = pTypeName;
	type.m_TypeId = Instance().Count() + 1;
	type.m_Factory = pFactory;
	Instance().AddToTail(type);

	SceneComponentType_t* pType = &Instance()[Instance().Count() - 1];
	for (int32 i = 0; i < count; i++)
	{
		if (pProperties[i].m_Name)
		{
			pType->m_Properties.AddToTail(pProperties[i]);
		}
	}
}

const SceneComponentType_t* CSceneComponentRegistry::FindType(
	const char* pTypeName)
{
	return FindTypeMutable(pTypeName);
}

const SceneComponentType_t* CSceneComponentRegistry::FindTypeById(
	int32 typeId)
{
	if (typeId <= 0)
	{
		return CF_NULL;
	}

	CUtlVector<SceneComponentType_t>& types = Instance();
	for (int32 i = 0; i < types.Count(); i++)
	{
		if (types[i].m_TypeId == typeId)
		{
			return &types[i];
		}
	}

	return CF_NULL;
}

int32 CSceneComponentRegistry::FindTypeIdByTypeName(
	const char* pTypeName)
{
	const SceneComponentType_t* pType = FindType(pTypeName);
	if (!pType && pTypeName && pTypeName[0] == 'C' && pTypeName[1])
	{
		pType = FindType(pTypeName + 1);
	}

	return pType ? pType->m_TypeId : 0;
}

const SceneComponentProperty_t* CSceneComponentRegistry::FindProperty(
	const SceneComponentType_t& type,
	const char* pName)
{
	if (pName)
	{
		for (int32 i = 0; i < type.m_Properties.Count(); i++)
		{
			const char* pExisting = type.m_Properties[i].m_Name;
			if (pExisting && strcmp(pExisting, pName) == 0)
			{
				return &type.m_Properties[i];
			}
		}
	}

	return CF_NULL;
}

bool CSceneComponentRegistry::ApplyProperty(
	CEntityComponent* pComponent,
	const SceneComponentProperty_t& property,
	const SceneValue_t& value)
{
	if (!pComponent || !property.m_AssignMember)
	{
		return false;
	}

	return property.m_AssignMember(
		pComponent,
		property.m_MemberData,
		value);
}

bool CSceneComponentRegistry::ApplyProperties(
	CEntityComponent* pComponent,
	const SceneComponentType_t& type,
	const SceneComponentData_t& componentData,
	const char* pEntityName)
{
	bool isApplied = true;
	for (int32 p = 0; p < componentData.m_Properties.Count(); p++)
	{
		const ScenePropertyData_t& propertyData =
			componentData.m_Properties[p];
		const SceneComponentProperty_t* pProperty =
			FindProperty(
				type,
				propertyData.m_Name.c_str());
		if (!pProperty)
		{
			Warning(
				"[CSceneComponentRegistry] Unknown property %s of "
				"component %s for entity %s\n",
				propertyData.m_Name.c_str(),
				componentData.m_TypeName.c_str(),
				pEntityName);
			isApplied = false;

			continue;
		}

		if (!ApplyProperty(
				pComponent,
				*pProperty,
				propertyData.m_Value))
		{
			Warning(
				"[CSceneComponentRegistry] Failed to apply property %s of "
				"component %s for entity %s\n",
				propertyData.m_Name.c_str(),
				componentData.m_TypeName.c_str(),
				pEntityName);
			isApplied = false;
		}
	}

	return isApplied;
}