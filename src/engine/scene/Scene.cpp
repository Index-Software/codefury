//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Scene.h"
#include "scene/SceneComponentRegistry.h"
#include "scene/SceneSerializer.h"
#include "ecs/EntityRegistry.h"
#include "ecs/components/Mesh.h"
#include "ecs/components/Scatter.h"
#include "renderer/model/ModelData.h"
#include "ecs/components/Transform.h"
#include "ecs/components/Camera.h"
#include "ecs/components/Light.h"
#include "terrain/CTerrain.h"
#include "mathsfury/Maths.h"
#include "renderer/material/Material.h"
#include "renderer/shader/Shader.h"
#include "renderer/texture/TextureCache.h"
#include "renderer/RenderQueue.h"
#include "debug/Profiler.h"
#include "utils/AssetDatabase.h"
#include "utils/Utils.h"
#include "dbg.h"

static CRef<CSkybox> CreateSkybox(const AssetGUID_t& guid)
{
	const AssetEntry_t* entry = CAssetDatabase::FindByGUID(guid);
	if (!entry || entry->m_Type != AssetType_t::Texture)
	{
		char guidBuffer[33];
		guid.WriteHex(guidBuffer);
		Warning("[CScene] Failed to resolve skybox asset %s\n", guidBuffer);

		return CRef<CSkybox>();
	}

	IRenderer* pRenderer = CWrenBindSingleton<IRenderer>::s_pInstance;
	if (!pRenderer)
	{
		Warning("[CScene] Failed to load skybox %s\n", entry->m_Path.c_str());

		return CRef<CSkybox>();
	}

	CRef<CShader> shader = CRef<CShader>::Create(pRenderer);
	if (!shader.IsValid() ||
		!shader->CreateFromSource("skybox/SkyboxCubemap"))
	{
		Warning("[CScene] Failed to load skybox %s\n", entry->m_Path.c_str());

		return CRef<CSkybox>();
	}

	shader->SetType(ShaderType_t::Skybox);

	CRef<CTexture> texture = CTextureCache::LoadFromFile(
		pRenderer,
		entry->m_Path.c_str());
	if (!texture.IsValid())
	{
		Warning("[CScene] Failed to load skybox %s\n", entry->m_Path.c_str());

		return CRef<CSkybox>();
	}

	shader->AddTexture(texture.Get(), 0);

	CRef<CMaterial> material = CRef<CMaterial>::Create(pRenderer);
	if (!material.IsValid())
	{
		Warning("[CScene] Failed to load skybox %s\n", entry->m_Path.c_str());

		return CRef<CSkybox>();
	}

	material->SetShader(shader.Get());

	CRef<CSkybox> skybox = CRef<CSkybox>::Create(pRenderer);
	if (!skybox.IsValid() || !skybox->Init() ||
		!skybox->SetMaterial(material.Get()))
	{
		Warning("[CScene] Failed to load skybox %s\n", entry->m_Path.c_str());

		return CRef<CSkybox>();
	}

	return skybox;
}

static bool ApplyComponentProperties(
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
			CSceneComponentRegistry::FindProperty(
				type,
				propertyData.m_Name.c_str());
		if (!pProperty)
		{
			Warning(
				"[CScene] Unknown property %s of "
				"component %s for entity %s\n",
				propertyData.m_Name.c_str(),
				componentData.m_TypeName.c_str(),
				pEntityName);
			isApplied = false;

			continue;
		}

		if (!CSceneComponentRegistry::ApplyProperty(
				pComponent,
				*pProperty,
				propertyData.m_Value))
		{
			Warning(
				"[CScene] Failed to apply property %s of "
				"component %s for entity %s\n",
				propertyData.m_Name.c_str(),
				componentData.m_TypeName.c_str(),
				pEntityName);
			isApplied = false;
		}
	}

	return isApplied;
}

static float32 ComputeScreenSize(
	const CMesh& mesh,
	const CTransform* pTransform,
	const CVector3d& cameraPos,
	float32 tanHalfFOV)
{
	CMatrix4 worldMatrix(1.0f);
	const CVector3& modelCenter = mesh.GetAABBCenter();
	CVector3 worldCenter;
	if (pTransform)
	{
		worldMatrix = pTransform->GetRelativeWorldMatrix(cameraPos);
		const CVector4 worldCenter4 = worldMatrix * CVector4(
			modelCenter.m_X,
			modelCenter.m_Y,
			modelCenter.m_Z,
			1.0f);
		worldCenter = CVector3(
			worldCenter4.m_X,
			worldCenter4.m_Y,
			worldCenter4.m_Z);
	}
	else
	{
		worldCenter = (CVector3d(
			modelCenter.m_X,
			modelCenter.m_Y,
			modelCenter.m_Z) - cameraPos).ToVector3();
	}
	float32 maxScale = 0.0f;
	for (int32 i = 0; i < 3; i++)
	{
		float32 scaleSq = 0.0f;
		for (int32 j = 0; j < 3; j++)
		{
			const float32 component = worldMatrix.m_Data[i * 4 + j];
			scaleSq += component * component;
		}

		maxScale = CMaths::Max(maxScale, CMaths::Sqrt(scaleSq));
	}

	const float32 boundingRadius = mesh.GetAABBExtent().Length() * maxScale;
	const float32 distance = CMaths::Max(worldCenter.Length(), 0.001f);

	return boundingRadius / (distance * tanHalfFOV);
}

void CScene::AddEntity(uint32 hID)
{
	if (hID == 0)
	{
		return;
	}

	if (m_Entities.Find(hID) == -1)
	{
		m_Entities.AddToTail(hID);
	}
}

void CScene::RemoveEntity(uint32 hID)
{
	int32 index = m_Entities.Find(hID);
	if (index != -1)
	{
		m_Entities.RemoveAt(index);
	}
}

void CScene::Clear()
{
	if (m_pRegistry)
	{
		for (int32 i = 0; i < m_Entities.Count(); i++)
		{
			m_pRegistry->DestroyEntity(m_Entities[i]);
		}
	}
	m_Entities.RemoveAll();
}

bool CScene::Contains(uint32 hID) const
{
	return m_Entities.Find(hID) != -1;
}

bool CScene::LoadScene(const char* pPath)
{
	if (!pPath)
	{
		Warning("[CScene] Failed to load scene\n");

		return false;
	}

	const CUtlVector<uint8> bytes = CUtils::ReadBinaryFile(
		CFixedString(pPath));
	SceneData_t sceneData;
	if (!CSceneSerializer::Deserialize(bytes, sceneData))
	{
		Warning("[CScene] Failed to load scene %s\n", pPath);

		return false;
	}

	if (!m_pRegistry)
	{
		Warning("[CScene] Failed to load scene %s\n", pPath);

		return false;
	}

	Clear();
	m_hMainCamera = 0;
	SetSkybox(CF_NULL);
	m_Fog = Fog_t();
	m_Wind = Wind_t();

	if (sceneData.m_HasFog)
	{
		SetFogColor(CColor(
			sceneData.m_Fog.m_R,
			sceneData.m_Fog.m_G,
			sceneData.m_Fog.m_B));
		SetFogDensity(sceneData.m_Fog.m_Density);
		SetFogHeightFalloff(sceneData.m_Fog.m_HeightFalloff);
		SetFogHeight(sceneData.m_Fog.m_Height);
		SetFogStartDistance(sceneData.m_Fog.m_StartDistance);
		SetFogMaxOpacity(sceneData.m_Fog.m_MaxOpacity);
	}

	if (sceneData.m_HasWind)
	{
		SetWindDirection(
			sceneData.m_Wind.m_DirectionX,
			sceneData.m_Wind.m_DirectionZ);
		SetWindStrength(sceneData.m_Wind.m_Strength);
		SetWindSpeed(sceneData.m_Wind.m_Speed);
	}

	bool hasFailed = false;

	CUtlVector<uint32> entityIDs;
	entityIDs.SetCount(sceneData.m_Entities.Count());

	for (int32 i = 0; i < sceneData.m_Entities.Count(); i++)
	{
		const SceneEntityData_t& entityData = sceneData.m_Entities[i];
		CEntity entity = m_pRegistry->CreateEntity();
		if (!entity.IsValid())
		{
			entityIDs[i] = 0;
			hasFailed = true;

			continue;
		}

		const uint32 hID = entity.GetID();
		entityIDs[i] = hID;
		m_pRegistry->SetEntityName(hID, entityData.m_Name.c_str());
		AddEntity(hID);

		bool hasTransform = false;
		for (int32 c = 0; c < entityData.m_Components.Count(); c++)
		{
			if (entityData.m_Components[c].m_TypeName == "Transform")
			{
				hasTransform = true;
			}
		}

		if (!hasTransform)
		{
			m_pRegistry->AddComponent<CTransform>(hID);
		}

		for (int32 c = 0; c < entityData.m_Components.Count(); c++)
		{
			const SceneComponentData_t& componentData =
				entityData.m_Components[c];
			const SceneComponentType_t* pType =
				CSceneComponentRegistry::FindType(
					componentData.m_TypeName.c_str());
			if (!pType)
			{
				Warning(
					"[CScene] Unknown component type %s for entity %s\n",
					componentData.m_TypeName.c_str(),
					entityData.m_Name.c_str());
				hasFailed = true;

				continue;
			}

			CRef<CEntityComponent> component;
			if (pType->m_Factory)
			{
				component = pType->m_Factory();
			}

			if (!component.IsValid())
			{
				Warning(
					"[CScene] Failed to create component %s "
					"for entity %s\n",
					componentData.m_TypeName.c_str(),
					entityData.m_Name.c_str());
				hasFailed = true;

				continue;
			}

			if (!ApplyComponentProperties(
					component.Get(),
					*pType,
					componentData,
					entityData.m_Name.c_str()))
			{
				hasFailed = true;
			}

			m_pRegistry->AddComponent(hID, component.Get());
			if (!component->OnSceneLoaded())
			{
				hasFailed = true;
			}
		}
	}

	for (int32 i = 0; i < sceneData.m_Entities.Count(); i++)
	{
		const int32 parentIndex = sceneData.m_Entities[i].m_ParentIndex;
		if (parentIndex < 0 || entityIDs[i] == 0)
		{
			continue;
		}

		const uint32 hParentID = entityIDs[parentIndex];
		m_pRegistry->SetParent(entityIDs[i], hParentID);
		if (m_pRegistry->GetParent(entityIDs[i]) != hParentID)
		{
			Warning(
				"[CScene] Failed to set parent for entity %s\n",
				sceneData.m_Entities[i].m_Name.c_str());
			hasFailed = true;
		}
	}

	for (int32 i = 0; i < sceneData.m_Entities.Count(); i++)
	{
		CTerrain* pTerrain = entityIDs[i] != 0
			? m_pRegistry->GetComponent<CTerrain>(entityIDs[i])
			: CF_NULL;
		if (!pTerrain || !pTerrain->GetData())
		{
			continue;
		}

		CTransform* pTransform =
			m_pRegistry->GetComponent<CTransform>(entityIDs[i]);
		pTerrain->GetData()->SetTerrainOrigin(pTransform
			? pTransform->GetWorldPosition()
			: CVector3d(0.0, 0.0, 0.0));
	}

	if (sceneData.m_SkyboxGUID.IsValid())
	{
		CRef<CSkybox> skybox = CreateSkybox(sceneData.m_SkyboxGUID);
		if (!skybox.IsValid())
		{
			hasFailed = true;
		}

		SetSkybox(skybox.IsValid() ? skybox.Get() : CF_NULL);
	}

	if (hasFailed)
	{
		if (IRenderer* pRenderer =
			CWrenBindSingleton<IRenderer>::s_pInstance)
		{
			const RendererMemoryStats_t stats =
				pRenderer->GetMemoryStats();
			if (stats.m_HeapSizeBytes > 0)
			{
				Error(
					"[CScene] Failed to load the scene: static heap "
					"%llu/%llu bytes used, largest free %llu bytes\n",
					static_cast<unsigned long long>(stats.m_HeapUsedBytes),
					static_cast<unsigned long long>(stats.m_HeapSizeBytes),
					static_cast<unsigned long long>(
						stats.m_HeapLargestFreeBytes));
			}
		}
	}

	return !hasFailed;
}

void CScene::SetSkybox(CSkybox* pSkybox)
{
	m_pSkybox.Reset(pSkybox);
}

void CScene::SetFogColor(const CColor& color)
{
	m_Fog.m_Color = color;
}

const CColor& CScene::GetFogColor() const
{
	return m_Fog.m_Color;
}

void CScene::SetFogDensity(float32 density)
{
	m_Fog.m_Density = density < 0.0f ? 0.0f : density;
}

float32 CScene::GetFogDensity() const
{
	return m_Fog.m_Density;
}

void CScene::SetFogHeightFalloff(float32 heightFalloff)
{
	m_Fog.m_HeightFalloff = heightFalloff < 0.0f ? 0.0f : heightFalloff;
}

float32 CScene::GetFogHeightFalloff() const
{
	return m_Fog.m_HeightFalloff;
}

void CScene::SetFogHeight(float32 height)
{
	m_Fog.m_Height = height;
}

float32 CScene::GetFogHeight() const
{
	return m_Fog.m_Height;
}

void CScene::SetFogStartDistance(float32 startDistance)
{
	m_Fog.m_StartDistance = startDistance < 0.0f ? 0.0f : startDistance;
}

float32 CScene::GetFogStartDistance() const
{
	return m_Fog.m_StartDistance;
}

void CScene::SetFogMaxOpacity(float32 maxOpacity)
{
	if (maxOpacity < 0.0f)
	{
		maxOpacity = 0.0f;
	}

	if (maxOpacity > 1.0f)
	{
		maxOpacity = 1.0f;
	}

	m_Fog.m_MaxOpacity = maxOpacity;
}

float32 CScene::GetFogMaxOpacity() const
{
	return m_Fog.m_MaxOpacity;
}

void CScene::SetWindDirection(float32 x, float32 z)
{
	const float32 lengthSq = x * x + z * z;
	if (lengthSq <= 0.0f || !IsFinite(lengthSq))
	{
		m_Wind.m_DirectionX = 1.0f;
		m_Wind.m_DirectionZ = 0.0f;

		return;
	}

	const float32 inverseLength = 1.0f / CMaths::Sqrt(lengthSq);
	m_Wind.m_DirectionX = x * inverseLength;
	m_Wind.m_DirectionZ = z * inverseLength;
}

float32 CScene::GetWindDirectionX() const
{
	return m_Wind.m_DirectionX;
}

float32 CScene::GetWindDirectionZ() const
{
	return m_Wind.m_DirectionZ;
}

void CScene::SetWindStrength(float32 strength)
{
	m_Wind.m_Strength = strength < 0.0f ? 0.0f : strength;
}

float32 CScene::GetWindStrength() const
{
	return m_Wind.m_Strength;
}

void CScene::SetWindSpeed(float32 speed)
{
	m_Wind.m_Speed = speed < 0.0f ? 0.0f : speed;
}

float32 CScene::GetWindSpeed() const
{
	return m_Wind.m_Speed;
}

void CScene::Update(
	CRenderQueueManager& renderQueueManager,
	IRenderer& renderer)
{
	PROFILE_SCOPE("Scene Update");

	if (m_pRegistry)
	{
		m_pRegistry->UpdateWorldMatrices(m_Entities);
	}

	CCamera* pCameraComponent = GetMainCamera();
	if (!pCameraComponent)
	{
		return;
	}

	pCameraComponent->SetAspect(renderer.GetAspectRatio());

	uint32 hCamera = GetMainCameraEntity();
	if (hCamera != 0 && m_pRegistry)
	{
		CTransform* pCameraTransform =
			m_pRegistry->GetComponent<CTransform>(hCamera);
		if (pCameraTransform)
		{
			if (pCameraTransform->m_WorldFrame !=
				m_pRegistry->GetWorldFrame())
			{
				m_pRegistry->UpdateWorldMatrix(hCamera);
			}

			pCameraComponent->SetWorldState(
				pCameraTransform->GetWorldBasis(),
				pCameraTransform->GetWorldPosition());
		}
		else if (!m_HasWarnedCameraTransform)
		{
			Warning(
				"[CScene] Camera entity has no transform, "
				"keeping the default view\n");
			m_HasWarnedCameraTransform = true;
		}
	}

	const CVector3d cameraPos = pCameraComponent->GetWorldPosition();
	renderQueueManager.SetRenderOrigin(cameraPos);

	if (m_pSkybox && m_pSkybox->GetMesh())
	{
		m_pSkybox->SetPosition(cameraPos);

		CMaterial* pSkyMaterial = m_pSkybox->GetMaterial();
		if (pSkyMaterial)
		{
			CTexture* pSkyTexture = pSkyMaterial->GetTexture().Get();
			if (!pSkyTexture && pSkyMaterial->GetShader())
			{
				pSkyTexture = pSkyMaterial->GetShader()->GetTexture(0).Get();
			}

			if (pSkyTexture)
			{
				renderQueueManager.SetGlobalEnvironmentMap(pSkyTexture);
			}
		}

		RenderItem_t skybox(
			0,
			m_pSkybox->GetMesh(),
			m_pSkybox->GetTransform(),
			0.0f,
			-1);
		renderQueueManager.AddItem(RenderQueue_t::Background, skybox);
	}

	LightContext_t lightContext;
	for (int32 entityIndex = 0; entityIndex < m_Entities.Count(); entityIndex++)
	{
		uint32 hID = m_Entities[entityIndex];
		CLight* pLight = m_pRegistry->GetComponent<CLight>(hID);
		if (!pLight || lightContext.m_Count >= CF_MAX_LIGHTS)
		{
			continue;
		}

		CTransform* pTransform = m_pRegistry->GetComponent<CTransform>(hID);
		Light_t& light = lightContext.m_Lights[lightContext.m_Count++];
		light.m_WorldPosition = pTransform
			? pTransform->GetWorldPosition()
			: CVector3d(0.0, 0.0, 0.0);
		light.m_Position =
			(light.m_WorldPosition - cameraPos).ToVector3();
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

	renderQueueManager.SetLightContext(lightContext);
	renderQueueManager.SetFog(m_Fog);
	renderQueueManager.SetWind(m_Wind);

	const float32 lodBias = CModel::GetLodBias();
	const float32 fov = pCameraComponent->GetFOV();
	const float32 tanHalfFOV = CMaths::Tan(fov * 0.5f * CMaths::Deg2Rad);
	const bool hasValidFov =
		fov > 0.0f && fov < 180.0f && tanHalfFOV > 0.0f;

	for (int32 entityIndex = 0; entityIndex < m_Entities.Count(); entityIndex++)
	{
		uint32 hID = m_Entities[entityIndex];
		CMesh* pMesh = m_pRegistry->GetComponent<CMesh>(hID);
		CTransform* pTransform = m_pRegistry->GetComponent<CTransform>(hID);

		if (!pMesh)
		{
			continue;
		}

		CVector3d entityPosition = pTransform
			? pTransform->GetWorldPosition()
			: CVector3d(0.0, 0.0, 0.0);
		CVector3d cameraOffset = entityPosition - cameraPos;
		float32 sortKey = float32(cameraOffset.LengthSq());

		if (pMesh->HasSubMeshes())
		{
			const CUtlVector<SubMesh_t>& subMeshes = pMesh->GetSubMeshes();
			CModel* pModel = pMesh->GetData();
			int32 selectedLod = 0;
			if (pModel && pModel->GetLodCount() > 1 && hasValidFov)
			{
				const float32 screenSize = ComputeScreenSize(
					*pMesh,
					pTransform,
					cameraPos,
					tanHalfFOV) *
					lodBias;
				selectedLod = pModel->SelectLod(
					screenSize,
					pMesh->GetCurrentLod());
			}

			uint32 firstSubMesh = 0;
			uint32 subMeshCount = uint32(subMeshes.Count());
			if (pModel)
			{
				pMesh->SetCurrentLod(selectedLod);
				const ModelLod_t lod = pModel->GetLod(selectedLod);
				firstSubMesh = lod.m_FirstSubMesh;
				subMeshCount = lod.m_SubMeshCount;
				if (firstSubMesh > uint32(subMeshes.Count()))
				{
					firstSubMesh = uint32(subMeshes.Count());
				}
				if (subMeshCount >
					uint32(subMeshes.Count()) - firstSubMesh)
				{
					subMeshCount =
						uint32(subMeshes.Count()) - firstSubMesh;
				}
			}

			for (uint32 i = firstSubMesh;
				i < firstSubMesh + subMeshCount;
				i++)
			{
				RenderItem_t item(
					hID,
					pMesh,
					pTransform,
					sortKey,
					static_cast<int32>(i));
				CMaterial* pMaterial = GetMaterialForRenderItem(item, renderer);
				int32 queue = pMaterial ? pMaterial->GetRenderQueue() : 0;
				renderQueueManager.AddItem(queue, item);
			}
		}
		else
		{
			RenderItem_t item(hID, pMesh, pTransform, sortKey, -1);
			CMaterial* pMaterial = GetMaterialForRenderItem(item, renderer);
			int32 queue = pMaterial ? pMaterial->GetRenderQueue() : 0;
			renderQueueManager.AddItem(queue, item);
		}
	}

	{
		PROFILE_SCOPE("Scatter Items");
		for (int32 entityIndex = 0; entityIndex < m_Entities.Count(); entityIndex++)
		{
			uint32 hID = m_Entities[entityIndex];
			CRef<CEntityComponent> scatterComponent = m_pRegistry
				? m_pRegistry->GetComponentByType(hID, "CScatter")
				: CRef<CEntityComponent>();
			CScatter* pScatter = scatterComponent.IsValid()
				? static_cast<CScatter*>(scatterComponent.Get())
				: CF_NULL;
			if (!pScatter)
			{
				continue;
			}

			CTransform* pTransform =
				m_pRegistry->GetComponent<CTransform>(hID);
			pScatter->EnsureBuilt(renderer, pTransform);
			CMesh* pMesh = pScatter->GetMesh();
			if (!pMesh || !pMesh->HasSubMeshes())
			{
				continue;
			}

			CModel* pModel = pMesh->GetData();
			if (!pModel)
			{
				continue;
			}

			const CUtlVector<SubMesh_t>& subMeshes = pMesh->GetSubMeshes();
			const ModelLod_t lod = pModel->GetLod(0);
			uint32 firstSubMesh = lod.m_FirstSubMesh;
			uint32 subMeshCount = lod.m_SubMeshCount;
			if (firstSubMesh > uint32(subMeshes.Count()))
			{
				firstSubMesh = uint32(subMeshes.Count());
			}
			if (subMeshCount > uint32(subMeshes.Count()) - firstSubMesh)
			{
				subMeshCount = uint32(subMeshes.Count()) - firstSubMesh;
			}

			for (int32 chunkIndex = 0;
				chunkIndex < pScatter->GetChunkCount();
				chunkIndex++)
			{
				const ScatterChunk_t* pChunk = pScatter->GetChunk(chunkIndex);
				if (!pChunk || pChunk->m_Count == 0)
				{
					continue;
				}

				const CVector3d cameraOffset = pChunk->m_Anchor - cameraPos;
				const float32 sortKey = float32(cameraOffset.LengthSq());
				for (uint32 i = firstSubMesh;
					i < firstSubMesh + subMeshCount;
					i++)
				{
					RenderItem_t item;
					item.m_pMesh = pMesh;
					item.m_pTransform = CF_NULL;
					item.m_pScatter = pScatter;
					item.m_SortKey = sortKey;
					item.m_hEntity = hID;
					item.m_SubMeshIndex = static_cast<int32>(i);
					item.m_ChunkIndex = chunkIndex;
					CMaterial* pMaterial =
						GetMaterialForRenderItem(item, renderer);
					int32 queue = pMaterial ? pMaterial->GetRenderQueue() : 0;
					renderQueueManager.AddItem(queue, item);
				}
			}
		}
	}
	bool hasTerrain = false;
	Plane_t frustumPlanes[6];
	bool hasFrustumPlanes = false;
	for (int32 entityIndex = 0; entityIndex < m_Entities.Count(); entityIndex++)
	{
		uint32 hID = m_Entities[entityIndex];
		CTerrain* pTerrain = m_pRegistry->GetComponent<CTerrain>(hID);
		if (!pTerrain || !pTerrain->GetData())
		{
			continue;
		}

		if (hasTerrain)
		{
			if (!m_HasWarnedSecondTerrain)
			{
				Warning(
					"[CScene] Only one terrain per scene is supported, "
					"ignoring terrain on entity %u\n",
					hID);
				m_HasWarnedSecondTerrain = true;
			}

			continue;
		}
		hasTerrain = true;

		CTerrainData* pData = pTerrain->GetData();
		CTransform* pTransform = m_pRegistry->GetComponent<CTransform>(hID);
		const CVector3d terrainOrigin = pTransform
			? pTransform->GetWorldPosition()
			: CVector3d(0.0, 0.0, 0.0);
		pData->SetTerrainOrigin(terrainOrigin);
		if (!hasFrustumPlanes)
		{
			renderer.ExtractFrustumPlanes(
				pCameraComponent->GetViewProjectionMatrix(),
				frustumPlanes);
			hasFrustumPlanes = true;
		}

		const CUtlVector<TerrainSelection_t>& selections = pData->Select(
			cameraPos,
			terrainOrigin,
			frustumPlanes,
			pTerrain->GetColor());
		pData->BeginRenderables();
		for (int32 selectionIndex = 0;
			selectionIndex < selections.Count();
			selectionIndex++)
		{
			CTerrainNodeRenderable* pRenderable = pData->AcquireRenderable(
				selections[selectionIndex],
				terrainOrigin);
			if (!pRenderable)
			{
				continue;
			}

			RenderItem_t item(
				hID,
				pRenderable,
				selections[selectionIndex].m_SortKey);
			CMaterial* pMaterial = GetMaterialForRenderItem(item, renderer);
			int32 queue = pMaterial
				? pMaterial->GetRenderQueue()
				: RenderQueue_t::Opaque;
			renderQueueManager.AddItem(queue, item);
		}
	}
}

void CScene::Render(
	CRenderQueueManager& renderQueueManager,
	IRenderer& renderer)
{
	PROFILE_SCOPE("Scene Render");

	renderQueueManager.Clear();

	Update(renderQueueManager, renderer);

	renderQueueManager.SortQueues();

	CCamera* pCamera = GetMainCamera();
	if (pCamera)
	{
		renderQueueManager.Render(
			renderer,
			pCamera->GetViewProjectionMatrix(),
			pCamera);
	}
}

uint32 CScene::GetMainCameraEntity() const
{
	if (m_hMainCamera != 0)
	{
		return m_hMainCamera;
	}

	for (int32 i = 0; i < m_Entities.Count(); i++)
	{
		if (m_pRegistry &&
			m_pRegistry->GetCameraComponent(m_Entities[i]))
		{
			return m_Entities[i];
		}
	}

	if (m_pRegistry)
	{
		CEntity cameraEntity = m_pRegistry->FindEntityByName("Camera");
		if (cameraEntity.IsValid())
		{
			return cameraEntity.GetID();
		}
	}

	return 0;
}

CCamera* CScene::GetMainCamera() const
{
	uint32 hCamera = GetMainCameraEntity();

	return hCamera != 0 && m_pRegistry
		? m_pRegistry->GetCameraComponent(hCamera)
		: CF_NULL;
}