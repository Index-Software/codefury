//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Mesh.h"
#include "scene/SceneComponentRegistry.h"
#include "renderer/material/MaterialCache.h"
#include "renderer/model/ModelCache.h"
#include "utils/AssetDatabase.h"
#include "dbg.h"

static bool LoadModel(CMesh* pMesh, const AssetGUID_t& modelGUID)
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
		Warning("[CMesh] Failed to resolve model %s\n", guidBuffer);

		return false;
	}

	if (entry->m_Type != AssetType_t::Model)
	{
		Warning("[CMesh] Failed to resolve model %s\n", entry->m_Path.c_str());

		return false;
	}

	IRenderer* pRenderer = CWrenBindSingleton<IRenderer>::s_pInstance;
	if (!pRenderer)
	{
		Warning("[CMesh] Failed to load model %s\n", entry->m_Path.c_str());

		return false;
	}

	CRef<CModel> model = CModelCache::LoadFromFile(
		pRenderer,
		entry->m_Path.c_str());
	if (!model.IsValid() || !model->HasSubMeshes())
	{
		Warning("[CMesh] Failed to load model %s\n", entry->m_Path.c_str());

		return false;
	}

	pMesh->SetData(model.Get());

	return true;
}

static bool LoadMaterials(
	CMesh* pMesh,
	const CUtlVector<AssetGUID_t>& materialGUIDs)
{
	IRenderer* pRenderer = CWrenBindSingleton<IRenderer>::s_pInstance;
	if (!pRenderer)
	{
		Warning("[CMesh] Failed to load material\n");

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
			Warning("[CMesh] Failed to resolve material %s\n", guidBuffer);
			isLoaded = false;

			continue;
		}

		if (entry->m_Type != AssetType_t::Material)
		{
			Warning(
				"[CMesh] Failed to resolve material %s\n",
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
				"[CMesh] Failed to load material %s\n",
				entry->m_Path.c_str());
			isLoaded = false;

			continue;
		}

		pMesh->SetMaterial(i, material.Get());
	}

	return isLoaded;
}

const CVertexLayout CMesh::s_EmptyLayout;
const CUtlVector<SubMesh_t> CMesh::s_EmptySubMeshes;
const CVector3 CMesh::s_ZeroVector(0.0f, 0.0f, 0.0f);

SCENE_REGISTER_COMPONENT(CMesh);

CMesh::CMesh(const CMesh& other) :
	CEntityComponent(other),
	m_ModelGUID(other.m_ModelGUID),
	m_Materials(other.m_Materials),
	m_MaterialGUIDs(other.m_MaterialGUIDs),
	m_pData(other.m_pData),
	m_CurrentLod(other.m_CurrentLod)
{
}

CMesh& CMesh::operator=(const CMesh& other)
{
	m_ModelGUID = other.m_ModelGUID;
	m_Materials = other.m_Materials;
	m_MaterialGUIDs = other.m_MaterialGUIDs;
	m_pData = other.m_pData;
	m_CurrentLod = other.m_CurrentLod;

	return *this;
}

void CMesh::RegisterSchema()
{
	const SceneComponentProperty_t properties[] =
	{
		SceneComponentProperty_t("model", &CMesh::m_ModelGUID),
		SceneComponentProperty_t("materials", &CMesh::m_MaterialGUIDs),
	};
	CSceneComponentRegistry::Register<CMesh>("Mesh", properties);
}

bool CMesh::OnSceneLoaded()
{
	const bool isModelLoaded = LoadModel(this, m_ModelGUID);
	const bool areMaterialsLoaded = LoadMaterials(this, m_MaterialGUIDs);

	return isModelLoaded && areMaterialsLoaded;
}

void CMesh::SetData(CModel* pData)
{
	m_pData.Reset(pData);
	m_CurrentLod = -1;
	m_Materials.RemoveAll();

	if (!m_pData.IsValid())
	{
		return;
	}

	int32 slotCount = m_pData->GetSubMeshes().Count();
	if (m_pData->GetMaterialCount() > slotCount)
	{
		slotCount = m_pData->GetMaterialCount();
	}

	IRenderer* pRenderer = m_pData->GetRenderer();
	CMaterial* pDefaultMaterial = CF_NULL;
	if (m_pData->GetMaterialCount() > 0 && pRenderer)
	{
		pDefaultMaterial = GetDefaultLitMaterial(pRenderer);
	}
	for (int32 i = 0; i < slotCount; i++)
	{
		CMaterial* pMaterial = pDefaultMaterial;
		if (pRenderer && i < m_pData->GetMaterialCount())
		{
			const char* pName = m_pData->GetMaterialName(i);
			if (pName[0])
			{
				const CFixedString path =
					CFixedString("assets/materials/") + pName + ".mat";
				CRef<CMaterial> loaded = CMaterialCache::LoadFromFile(
					pRenderer,
					path.c_str());
				if (loaded.IsValid())
				{
					pMaterial = loaded.Get();
				}
			}
		}

		m_Materials.Set(i, pMaterial);
	}
}

void CMesh::SetVertices(const CUtlVector<float32>& verts)
{
	if (!m_pData.IsValid())
	{
		m_pData = CRef<CModel>::Create();
	}

	if (m_pData.IsValid())
	{
		m_pData->SetVertices(verts);
	}
}

void CMesh::SetIndices(const CUtlVector<uint32>& indices)
{
	if (!m_pData.IsValid())
	{
		m_pData = CRef<CModel>::Create();
	}

	if (m_pData.IsValid())
	{
		m_pData->SetIndices(indices);
	}
}

void CMesh::AddSubMesh(
	uint32 vertexOffset,
	uint32 vertexCount,
	uint32 indexOffset,
	uint32 indexCount,
	CMaterial* pMaterial)
{
	if (!m_pData.IsValid())
	{
		m_pData = CRef<CModel>::Create();
		if (!m_pData.IsValid())
		{
			return;
		}
	}

	const int32 materialSlot = m_pData->GetSubMeshes().Count();
	m_pData->AddSubMesh(
		vertexOffset,
		vertexCount,
		indexOffset,
		indexCount,
		uint32(materialSlot));
	m_Materials.Set(materialSlot, pMaterial);
}

void CMesh::SetMaterial(CMaterial* pMaterial)
{
	if (HasSubMeshes())
	{
		for (int32 i = 0; i < m_Materials.Count(); i++)
		{
			m_Materials.Set(i, pMaterial);
		}
	}
	else
	{
		m_Materials.Assign(pMaterial);
	}
}

void CMesh::SetMaterial(int32 index, CMaterial* pMaterial)
{
	m_Materials.Set(index, pMaterial);
}

CMaterial* CMesh::GetMaterial(int32 index) const
{
	return m_Materials.Get(index);
}

bool CMesh::Upload(IRenderer& renderer)
{
	return m_pData.IsValid() && m_pData->Upload(renderer);
}

void CMesh::Draw(IRenderer& renderer) const
{
	if (m_pData.IsValid())
	{
		m_pData->Draw(renderer);
	}
}