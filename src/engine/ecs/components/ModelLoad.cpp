//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ecs/components/ModelLoad.h"
#include "ecs/components/Mesh.h"
#include "scene/SceneComponentRegistry.h"
#include "renderer/material/MaterialCache.h"
#include "renderer/model/ModelCache.h"
#include "utils/AssetDatabase.h"
#include "dbg.h"

bool LoadMeshModel(
	CMesh* pMesh,
	const AssetGUID_t& modelGUID,
	const char* pComponentName)
{
	if (!modelGUID.IsValid())
	{
		return true;
	}

	const AssetEntry_t* entry = CAssetDatabase::FindByGUID(modelGUID);
	if (!entry)
	{
		char guidBuffer[33];
		modelGUID.WriteHex(guidBuffer);
		Warning(
			"[%s] Failed to resolve model %s\n",
			pComponentName,
			guidBuffer);

		return false;
	}

	if (entry->m_Type != AssetType_t::Model)
	{
		Warning(
			"[%s] Failed to resolve model %s\n",
			pComponentName,
			entry->m_Path.c_str());

		return false;
	}

	IRenderer* pRenderer = CWrenBindSingleton<IRenderer>::s_pInstance;
	if (!pRenderer)
	{
		Warning(
			"[%s] Failed to load model %s\n",
			pComponentName,
			entry->m_Path.c_str());

		return false;
	}

	CRef<CModel> model = CModelCache::LoadFromFile(
		pRenderer,
		entry->m_Path.c_str());
	if (!model.IsValid() || !model->HasSubMeshes())
	{
		Warning("[%s] Failed to load model %s\n", pComponentName, entry->m_Path.c_str());

		return false;
	}

	pMesh->SetData(model.Get());

	return true;
}

bool LoadMeshMaterials(
	CMesh* pMesh,
	const CUtlVector<AssetGUID_t>& materialGUIDs,
	const char* pComponentName)
{
	IRenderer* pRenderer = CWrenBindSingleton<IRenderer>::s_pInstance;
	if (!pRenderer)
	{
		Warning("[%s] Failed to load material\n", pComponentName);

		return false;
	}

	bool isLoaded = true;

	for (int32 i = 0; i < materialGUIDs.Count(); i++)
	{
		const AssetGUID_t& materialGUID = materialGUIDs[i];
		if (!materialGUID.IsValid())
		{
			continue;
		}

		const AssetEntry_t* entry = CAssetDatabase::FindByGUID(materialGUID);
		if (!entry)
		{
			char guidBuffer[33];
			materialGUID.WriteHex(guidBuffer);
			Warning(
				"[%s] Failed to resolve material %s\n",
				pComponentName,
				guidBuffer);
			isLoaded = false;

			continue;
		}

		if (entry->m_Type != AssetType_t::Material)
		{
			Warning(
				"[%s] Failed to resolve material %s\n",
				pComponentName,
				entry->m_Path.c_str());
			isLoaded = false;

			continue;
		}

		CRef<CMaterial> material = CMaterialCache::LoadFromFile(
			pRenderer,
			entry->m_Path.c_str());
		if (!material.IsValid())
		{
			Warning(
				"[%s] Failed to load material %s\n",
				pComponentName,
				entry->m_Path.c_str());
			isLoaded = false;

			continue;
		}

		pMesh->SetMaterial(i, material.Get());
	}

	return isLoaded;
}