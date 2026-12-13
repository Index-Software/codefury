//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ecs/components/Scatter.h"
#include "ecs/components/ModelLoad.h"
#include "ecs/components/Transform.h"
#include "scene/SceneComponentRegistry.h"
#include "mathsfury/Maths.h"
#include "mathsfury/Vector4.h"
#include "dbg.h"
#include <math.h>

static const int32 s_MaxInstancesPerScatter = 65536;

SCENE_REGISTER_COMPONENT(CScatter);

CScatter::CScatter(const CScatter& other) :
	CEntityComponent(other),
	m_CachedWorldBasis(other.m_CachedWorldBasis),
	m_CachedWorldPosition(other.m_CachedWorldPosition),
	m_ModelGUID(other.m_ModelGUID),
	m_MaterialGUIDs(other.m_MaterialGUIDs),
	m_Instances(other.m_Instances),
	m_Chunks(other.m_Chunks),
	m_pMesh(other.m_pMesh),
	m_hInstanceBuffer(0),
	m_ChunkSize(other.m_ChunkSize),
	m_pRenderer(CF_NULL),
	m_CastShadows(other.m_CastShadows),
	m_IsDirty(true),
	m_HasBuilt(false),
	m_HasWarnedInstanceCap(other.m_HasWarnedInstanceCap)
{
}

CScatter& CScatter::operator=(const CScatter& other)
{
	if (this != &other)
	{
		ReleaseInstanceBuffer();
		m_CachedWorldBasis = other.m_CachedWorldBasis;
		m_CachedWorldPosition = other.m_CachedWorldPosition;
		m_ModelGUID = other.m_ModelGUID;
		m_MaterialGUIDs = other.m_MaterialGUIDs;
		m_Instances = other.m_Instances;
		m_Chunks = other.m_Chunks;
		m_pMesh = other.m_pMesh;
		m_hInstanceBuffer = 0;
		m_ChunkSize = other.m_ChunkSize;
		m_pRenderer = CF_NULL;
		m_CastShadows = other.m_CastShadows;
		m_HasWarnedInstanceCap = other.m_HasWarnedInstanceCap;
		m_IsDirty = true;
		m_HasBuilt = false;
	}

	return *this;
}

CScatter::~CScatter()
{
	ReleaseInstanceBuffer();
}

void CScatter::RegisterSchema()
{
	const SceneComponentProperty_t properties[] =
	{
		SceneComponentProperty_t("model", &CScatter::m_ModelGUID),
		SceneComponentProperty_t("materials", &CScatter::m_MaterialGUIDs),
		SceneComponentProperty_t("chunkSize", &CScatter::m_ChunkSize),
		SceneComponentProperty_t("castShadows", &CScatter::m_CastShadows),
	};
	CSceneComponentRegistry::Register<CScatter>("Scatter", properties);
}

bool CScatter::OnSceneLoaded()
{
	if (!m_pMesh.IsValid())
	{
		m_pMesh = CRef<CMesh>::Create();
	}

	if (!m_pMesh.IsValid())
	{
		return false;
	}

	const bool isModelLoaded = LoadMeshModel(
		m_pMesh.Get(),
		m_ModelGUID,
		"CScatter");
	const bool areMaterialsLoaded = LoadMeshMaterials(
		m_pMesh.Get(),
		m_MaterialGUIDs,
		"CScatter");

	return isModelLoaded && areMaterialsLoaded;
}

void CScatter::AddInstance(
	const CVector3& position,
	float32 yaw,
	float32 scale)
{
	if (m_Instances.Count() >= s_MaxInstancesPerScatter)
	{
		if (!m_HasWarnedInstanceCap)
		{
			Warning("[CScatter] Instance cap reached, ignoring instance\n");
			m_HasWarnedInstanceCap = true;
		}

		return;
	}

	m_Instances.AddToTail(ScatterInstance_t(position, yaw, scale));
	m_IsDirty = true;
}

void CScatter::ClearInstances()
{
	m_Instances.RemoveAll();
	m_IsDirty = true;
}

void CScatter::EnsureBuilt(IRenderer& renderer, const CTransform* pTransform)
{
	CMatrix4 worldBasis(1.0f);
	CVector3d worldPosition(0.0, 0.0, 0.0);
	if (pTransform)
	{
		worldBasis = pTransform->GetWorldBasis();
		worldPosition = pTransform->GetWorldPosition();
	}

	if (m_HasBuilt && !m_IsDirty &&
		worldBasis == m_CachedWorldBasis &&
		worldPosition == m_CachedWorldPosition)
	{
		return;
	}

	Rebuild(renderer, worldBasis, worldPosition);
	m_CachedWorldBasis = worldBasis;
	m_CachedWorldPosition = worldPosition;
	m_HasBuilt = true;
	m_IsDirty = false;
}

void CScatter::ReleaseInstanceBuffer()
{
	if (m_hInstanceBuffer && m_pRenderer)
	{
		m_pRenderer->DestroyBuffer(m_hInstanceBuffer);
	}

	m_hInstanceBuffer = 0;
}

void CScatter::Rebuild(
	IRenderer& renderer,
	const CMatrix4& worldBasis,
	const CVector3d& worldPosition)
{
	ReleaseInstanceBuffer();
	m_pRenderer = &renderer;
	m_Chunks.RemoveAll();

	CMesh* pMesh = m_pMesh.Get();
	if (!pMesh || !pMesh->HasSubMeshes() || m_Instances.Count() == 0)
	{
		return;
	}

	if (!pMesh->GetData())
	{
		return;
	}

	const float32 chunkSize = m_ChunkSize > 0.0f ? m_ChunkSize : 16.0f;
	const float64 chunkSizeValue = float64(chunkSize);

	CUtlVector<int32> chunkCellXs;
	CUtlVector<int32> chunkCellZs;
	CUtlVector<CUtlVector<int32> > chunkInstanceIndices;
	for (int32 i = 0; i < m_Instances.Count(); i++)
	{
		const ScatterInstance_t& instance = m_Instances[i];
		const int32 cellX = int32(floor(
			float64(instance.m_Position.m_X) / chunkSizeValue));
		const int32 cellZ = int32(floor(
			float64(instance.m_Position.m_Z) / chunkSizeValue));
		int32 chunkIndex = -1;
		for (int32 j = 0; j < chunkCellXs.Count(); j++)
		{
			if (chunkCellXs[j] == cellX && chunkCellZs[j] == cellZ)
			{
				chunkIndex = j;

				break;
			}
		}

		if (chunkIndex == -1)
		{
			chunkIndex = chunkCellXs.Count();
			chunkCellXs.AddToTail(cellX);
			chunkCellZs.AddToTail(cellZ);
			chunkInstanceIndices.AddToTail(CUtlVector<int32>());
		}

		chunkInstanceIndices[chunkIndex].AddToTail(i);
	}

	const CVector3 modelCenter = pMesh->GetAABBCenter();
	const CVector3 modelExtent = pMesh->GetAABBExtent();
	CUtlVector<float32> instanceRows;
	uint32 firstInstance = 0;
	for (int32 chunkIndex = 0;
		chunkIndex < chunkCellXs.Count();
		chunkIndex++)
	{
		const float64 localCenterX =
			(float64(chunkCellXs[chunkIndex]) + 0.5) * chunkSizeValue;
		const float64 localCenterZ =
			(float64(chunkCellZs[chunkIndex]) + 0.5) * chunkSizeValue;
		const float64 anchorX = worldPosition.m_X +
			float64(worldBasis.m_Data[0]) * localCenterX +
			float64(worldBasis.m_Data[8]) * localCenterZ;
		const float64 anchorY = worldPosition.m_Y +
			float64(worldBasis.m_Data[1]) * localCenterX +
			float64(worldBasis.m_Data[9]) * localCenterZ;
		const float64 anchorZ = worldPosition.m_Z +
			float64(worldBasis.m_Data[2]) * localCenterX +
			float64(worldBasis.m_Data[10]) * localCenterZ;

		bool hasBounds = false;
		CVector3 boundsMin(0.0f, 0.0f, 0.0f);
		CVector3 boundsMax(0.0f, 0.0f, 0.0f);
		const CUtlVector<int32>& indices = chunkInstanceIndices[chunkIndex];
		for (int32 k = 0; k < indices.Count(); k++)
		{
			const ScatterInstance_t& instance = m_Instances[indices[k]];
			const float64 instanceWorldX = worldPosition.m_X +
				float64(worldBasis.m_Data[0]) * float64(instance.m_Position.m_X) +
				float64(worldBasis.m_Data[4]) * float64(instance.m_Position.m_Y) +
				float64(worldBasis.m_Data[8]) * float64(instance.m_Position.m_Z);
			const float64 instanceWorldY = worldPosition.m_Y +
				float64(worldBasis.m_Data[1]) * float64(instance.m_Position.m_X) +
				float64(worldBasis.m_Data[5]) * float64(instance.m_Position.m_Y) +
				float64(worldBasis.m_Data[9]) * float64(instance.m_Position.m_Z);
			const float64 instanceWorldZ = worldPosition.m_Z +
				float64(worldBasis.m_Data[2]) * float64(instance.m_Position.m_X) +
				float64(worldBasis.m_Data[6]) * float64(instance.m_Position.m_Y) +
				float64(worldBasis.m_Data[10]) * float64(instance.m_Position.m_Z);

			CMatrix4 instanceRotation = CMaths::Rotate(
				CMatrix4(1.0f),
				instance.m_Yaw,
				CVector3(0.0f, 1.0f, 0.0f));
			CMatrix4 instanceMatrix = worldBasis * instanceRotation.ToTransformMatrix(
				CVector3(0.0f, 0.0f, 0.0f),
				CVector3(instance.m_Scale, instance.m_Scale, instance.m_Scale));
			instanceMatrix.m_Data[12] = float32(instanceWorldX - anchorX);
			instanceMatrix.m_Data[13] = float32(instanceWorldY - anchorY);
			instanceMatrix.m_Data[14] = float32(instanceWorldZ - anchorZ);

			instanceRows.AddToTail(instanceMatrix.m_Data[0]);
			instanceRows.AddToTail(instanceMatrix.m_Data[4]);
			instanceRows.AddToTail(instanceMatrix.m_Data[8]);
			instanceRows.AddToTail(instanceMatrix.m_Data[12]);
			instanceRows.AddToTail(instanceMatrix.m_Data[1]);
			instanceRows.AddToTail(instanceMatrix.m_Data[5]);
			instanceRows.AddToTail(instanceMatrix.m_Data[9]);
			instanceRows.AddToTail(instanceMatrix.m_Data[13]);
			instanceRows.AddToTail(instanceMatrix.m_Data[2]);
			instanceRows.AddToTail(instanceMatrix.m_Data[6]);
			instanceRows.AddToTail(instanceMatrix.m_Data[10]);
			instanceRows.AddToTail(instanceMatrix.m_Data[14]);

			for (int32 corner = 0; corner < 8; corner++)
			{
				const CVector3 cornerPosition(
					modelCenter.m_X + ((corner & 1) != 0
						? modelExtent.m_X
						: -modelExtent.m_X),
					modelCenter.m_Y + ((corner & 2) != 0
						? modelExtent.m_Y
						: -modelExtent.m_Y),
					modelCenter.m_Z + ((corner & 4) != 0
						? modelExtent.m_Z
						: -modelExtent.m_Z));
				const CVector4 transformed = instanceMatrix * CVector4(
					cornerPosition.m_X,
					cornerPosition.m_Y,
					cornerPosition.m_Z,
					1.0f);
				if (!hasBounds)
				{
					boundsMin = CVector3(transformed.m_X, transformed.m_Y, transformed.m_Z);
					boundsMax = boundsMin;
					hasBounds = true;
				}
				else
				{
					boundsMin.m_X = CMaths::Min(boundsMin.m_X, transformed.m_X);
					boundsMin.m_Y = CMaths::Min(boundsMin.m_Y, transformed.m_Y);
					boundsMin.m_Z = CMaths::Min(boundsMin.m_Z, transformed.m_Z);
					boundsMax.m_X = CMaths::Max(boundsMax.m_X, transformed.m_X);
					boundsMax.m_Y = CMaths::Max(boundsMax.m_Y, transformed.m_Y);
					boundsMax.m_Z = CMaths::Max(boundsMax.m_Z, transformed.m_Z);
				}
			}
		}

		ScatterChunk_t chunk;
		chunk.m_Anchor = CVector3d(anchorX, anchorY, anchorZ);
		if (hasBounds)
		{
			chunk.m_Center = CVector3(
				(boundsMin.m_X + boundsMax.m_X) * 0.5f,
				(boundsMin.m_Y + boundsMax.m_Y) * 0.5f,
				(boundsMin.m_Z + boundsMax.m_Z) * 0.5f);
			chunk.m_Extent = CVector3(
				(boundsMax.m_X - boundsMin.m_X) * 0.5f,
				(boundsMax.m_Y - boundsMin.m_Y) * 0.5f,
				(boundsMax.m_Z - boundsMin.m_Z) * 0.5f);
		}
		chunk.m_First = firstInstance;
		chunk.m_Count = uint32(indices.Count());
		firstInstance += chunk.m_Count;
		m_Chunks.AddToTail(chunk);
	}

	if (instanceRows.Count() > 0)
	{
		m_hInstanceBuffer = renderer.CreateVertexBuffer(
			instanceRows.Base(),
			uint64(instanceRows.Count()) * uint64(sizeof(float32)),
			BufferUsage_t::Static);
		if (!m_hInstanceBuffer)
		{
			Warning("[CScatter] Failed to create instance buffer\n");
		}
	}
}