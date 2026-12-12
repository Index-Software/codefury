//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "terrain/CTerrain.h"
#include "dbg.h"
#include "scene/SceneComponentRegistry.h"
#include "WrenBind.h"
#include "utils/AssetDatabase.h"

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