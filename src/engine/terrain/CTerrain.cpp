//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "terrain/CTerrain.h"
#include "dbg.h"
#include "ecs/EntityRegistry.h"
#include "scene/SceneComponentRegistry.h"
#include "WrenBind.h"
#include "utils/AssetDatabase.h"

static CTerrain* s_pActiveTerrain = CF_NULL;

static bool LoadTerrain(CTerrain* pTerrain, const AssetGUID_t& terrainGUID)
{
	if (!terrainGUID.IsValid())
	{
		return true;
	}

	const AssetEntry_t* entry = CAssetDatabase::FindByGUID(terrainGUID);
	if (!entry)
	{
		char guidBuffer[33];
		terrainGUID.WriteHex(guidBuffer);
		Warning("[CTerrain] Failed to resolve terrain %s\n", guidBuffer);

		return false;
	}

	if (entry->m_Type != AssetType_t::Terrain)
	{
		Warning("[CTerrain] Failed to resolve terrain %s\n", entry->m_Path.c_str());

		return false;
	}

	IRenderer* pRenderer = CWrenBindSingleton<IRenderer>::s_pInstance;
	if (!pRenderer)
	{
		Warning("[CTerrain] Failed to load terrain %s\n", entry->m_Path.c_str());

		return false;
	}

	CRef<CTerrainData> data = CTerrainData::LoadFromFile(
		pRenderer,
		entry->m_Path.c_str());
	if (!data.IsValid())
	{
		return false;
	}

	pTerrain->SetData(data.Get());

	return true;
}

SCENE_REGISTER_COMPONENT(CTerrain);

CTerrain::CTerrain(const CTerrain& other) :
	CEntityComponent(other),
	m_Color(other.m_Color),
	m_TerrainGUID(other.m_TerrainGUID),
	m_pData(other.m_pData)
{
}

CTerrain& CTerrain::operator=(const CTerrain& other)
{
	m_Color = other.m_Color;
	m_TerrainGUID = other.m_TerrainGUID;
	m_pData = other.m_pData;

	return *this;
}

CTerrain::~CTerrain()
{
	if (s_pActiveTerrain == this)
	{
		s_pActiveTerrain = CF_NULL;
	}
}

void CTerrain::SetData(CTerrainData* pData)
{
	m_pData.Reset(pData);
	if (pData)
	{
		s_pActiveTerrain = this;
	}
	else if (s_pActiveTerrain == this)
	{
		s_pActiveTerrain = CF_NULL;
	}
}

CTerrain* CTerrain::Find()
{
	if (s_pActiveTerrain && s_pActiveTerrain->m_pData.IsValid())
	{
		return s_pActiveTerrain;
	}

	CEntityRegistry* pRegistry =
		CWrenBindSingleton<CEntityRegistry>::s_pInstance;
	if (!pRegistry)
	{
		return CF_NULL;
	}

	const CUtlVector<CEntity> entities =
		pRegistry->FindEntities("CTerrain");
	for (int32 i = 0; i < entities.Count(); i++)
	{
		CTerrain* pTerrain = pRegistry->GetComponent<CTerrain>(
			entities[i].GetID());
		if (pTerrain && pTerrain->GetData())
		{
			s_pActiveTerrain = pTerrain;

			return pTerrain;
		}
	}

	return CF_NULL;
}

void CTerrain::RegisterSchema()
{
	const SceneComponentProperty_t properties[] =
	{
		SceneComponentProperty_t("terrain", &CTerrain::m_TerrainGUID),
		SceneComponentProperty_t("color", &CTerrain::m_Color),
	};
	CSceneComponentRegistry::Register<CTerrain>("Terrain", properties);
}

bool CTerrain::OnSceneLoaded()
{
	return LoadTerrain(this, m_TerrainGUID);
}