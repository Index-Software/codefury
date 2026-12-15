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
#include "scene/collections/CLightCollection.h"
#include "scene/collections/CMeshCollection.h"
#include "scene/collections/CScatterCollection.h"
#include "scene/collections/CSkyboxCollection.h"
#include "scene/collections/CTerrainCollection.h"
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

CEntity CScene::CreateEntity()
{
	if (!m_pRegistry)
	{
		return CEntity();
	}

	CEntity entity = m_pRegistry->CreateEntity();
	if (entity.IsValid())
	{
		AddEntity(entity.GetID());
	}

	return entity;
}

CEntity CScene::CreateEntity(const char* pName)
{
	if (!m_pRegistry)
	{
		return CEntity();
	}

	CEntity entity = m_pRegistry->CreateEntity(pName);
	if (entity.IsValid())
	{
		AddEntity(entity.GetID());
	}

	return entity;
}

CEntity CScene::CreateEntity(
	const char* pName,
	const CVector3d& position,
	const CVector3& rotation,
	const CVector3& scale)
{
	if (!m_pRegistry)
	{
		return CEntity();
	}

	CEntity entity = m_pRegistry->CreateEntity(
		pName,
		position,
		rotation,
		scale);
	if (entity.IsValid())
	{
		AddEntity(entity.GetID());
	}

	return entity;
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

CEntity CScene::Instantiate(const char* pPath, const char* pEntityName)
{
	return Instantiate(pPath, pEntityName, 0);
}

CEntity CScene::Instantiate(
	const char* pPath,
	const char* pEntityName,
	uint32 hParentID)
{
	if (!pPath || !pEntityName || !m_pRegistry)
	{
		Error(
			"[CScene] Failed to instantiate entity %s from %s\n",
			pEntityName ? pEntityName : "<null>",
			pPath ? pPath : "<null>");

		return CEntity();
	}

	const CUtlVector<uint8> bytes = CUtils::ReadBinaryFile(
		CFixedString(pPath));
	SceneData_t sceneData;
	if (!CSceneSerializer::Deserialize(bytes, sceneData))
	{
		Error(
			"[CScene] Failed to instantiate entity %s from %s\n",
			pEntityName,
			pPath);

		return CEntity();
	}

	int32 rootIndex = -1;
	for (int32 i = 0; i < sceneData.m_Entities.Count(); i++)
	{
		if (sceneData.m_Entities[i].m_Name == pEntityName)
		{
			rootIndex = i;

			break;
		}
	}

	if (rootIndex == -1)
	{
		Error(
			"[CScene] Entity %s not found in %s\n",
			pEntityName,
			pPath);

		return CEntity();
	}

	if (hParentID != 0 && !m_pRegistry->GetComponents(hParentID))
	{
		Error(
			"[CScene] Invalid parent entity %u for %s from %s\n",
			hParentID,
			pEntityName,
			pPath);

		return CEntity();
	}

	CUtlVector<int32> subtreeIndices;
	for (int32 i = 0; i < sceneData.m_Entities.Count(); i++)
	{
		int32 currentIndex = i;
		while (currentIndex != -1)
		{
			if (currentIndex == rootIndex)
			{
				subtreeIndices.AddToTail(i);

				break;
			}

			currentIndex = sceneData.m_Entities[currentIndex].m_ParentIndex;
		}
	}

	CUtlVector<uint32> entityIDs;
	entityIDs.SetCount(sceneData.m_Entities.Count());
	for (int32 i = 0; i < entityIDs.Count(); i++)
	{
		entityIDs[i] = 0;
	}

	bool hasFailed = false;
	for (int32 s = 0; s < subtreeIndices.Count() && !hasFailed; s++)
	{
		const int32 i = subtreeIndices[s];
		const SceneEntityData_t& entityData = sceneData.m_Entities[i];
		CEntity entity = m_pRegistry->CreateEntity();
		if (!entity.IsValid())
		{
			hasFailed = true;

			break;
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

				break;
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

				break;
			}

			if (!ApplyComponentProperties(
					component.Get(),
					*pType,
					componentData,
					entityData.m_Name.c_str()))
			{
				hasFailed = true;

				break;
			}

			m_pRegistry->AddComponent(hID, component.Get());
			if (!component->OnSceneLoaded())
			{
				hasFailed = true;

				break;
			}
		}
	}

	if (!hasFailed)
	{
		for (int32 s = 0; s < subtreeIndices.Count(); s++)
		{
			const int32 i = subtreeIndices[s];
			uint32 hNewParentID = hParentID;
			if (i != rootIndex)
			{
				const int32 parentIndex =
					sceneData.m_Entities[i].m_ParentIndex;
				hNewParentID = parentIndex >= 0
					? entityIDs[parentIndex]
					: 0;
			}

			if (hNewParentID == 0)
			{
				if (i != rootIndex)
				{
					hasFailed = true;
				}

				continue;
			}

			m_pRegistry->SetParent(entityIDs[i], hNewParentID);
			if (m_pRegistry->GetParent(entityIDs[i]) != hNewParentID)
			{
				Warning(
					"[CScene] Failed to set parent for entity %s\n",
					sceneData.m_Entities[i].m_Name.c_str());
				hasFailed = true;

				break;
			}
		}
	}

	if (hasFailed)
	{
		Error(
			"[CScene] Failed to instantiate entity %s from %s\n",
			pEntityName,
			pPath);

		for (int32 s = subtreeIndices.Count() - 1; s >= 0; s--)
		{
			const uint32 hID = entityIDs[subtreeIndices[s]];
			if (hID == 0)
			{
				continue;
			}

			RemoveEntity(hID);
			m_pRegistry->DestroyEntity(hID);
		}

		return CEntity();
	}

	return CEntity(entityIDs[rootIndex], m_pRegistry);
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

	uint32 hCamera = GetMainCameraEntity();
	CCamera* pCameraComponent = hCamera != 0 && m_pRegistry
		? m_pRegistry->GetCameraComponent(hCamera)
		: CF_NULL;
	m_pFrameCamera = pCameraComponent;
	if (!pCameraComponent)
	{
		return;
	}

	pCameraComponent->SetAspect(renderer.GetAspectRatio());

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
		else
			WarningOnce(
				"[CScene] Camera entity has no transform, "
				"keeping the default view\n");
	}

	const CVector3d cameraPos = pCameraComponent->GetWorldPosition();
	renderQueueManager.SetRenderOrigin(cameraPos);

	SceneCollectionContext_t collectionContext(
		m_Entities,
		m_pRegistry,
		GetSkybox(),
		m_Fog,
		m_Wind,
		renderQueueManager,
		renderer,
		pCameraComponent,
		cameraPos);

	CSkyboxCollection::Collect(collectionContext);

	CLightCollection::Collect(collectionContext);

	const float32 lodBias = CModel::GetLodBias();
	const float32 fov = pCameraComponent->GetFOV();
	const float32 tanHalfFOV = CMaths::Tan(fov * 0.5f * CMaths::Deg2Rad);
	const bool hasValidFov =
		fov > 0.0f && fov < 180.0f && tanHalfFOV > 0.0f;

	collectionContext.m_LodBias = lodBias;
	collectionContext.m_TanHalfFOV = tanHalfFOV;
	collectionContext.m_HasValidFov = hasValidFov;

	CMeshCollection::Collect(collectionContext);

	CScatterCollection::Collect(collectionContext);

	CTerrainCollection::Collect(collectionContext);
}

void CScene::Render(
	CRenderQueueManager& renderQueueManager,
	IRenderer& renderer)
{
	PROFILE_SCOPE("Scene Render");

	renderQueueManager.Clear();

	Update(renderQueueManager, renderer);

	renderQueueManager.SortQueues();

	CCamera* pCamera = m_pFrameCamera;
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