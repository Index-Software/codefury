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
#include "ecs/components/ScatterPlacement.h"
#include "ecs/components/ScatterData.h"
#include "ecs/components/ScatterSerializer.h"
#include "ecs/components/TerrainScatterSurface.h"
#include "terrain/CTerrain.h"
#include "config/ConfigVar.h"
#include "scene/SceneComponentRegistry.h"
#include "mathsfury/Maths.h"
#include "mathsfury/Vector4.h"
#include "utils/Time.h"
#include "dbg.h"
#include <float.h>
#include <math.h>

static const int32 s_CellsPerBatch = 32;
static const float32 s_DefaultChunkSize = 16.0f;

static CConfigVar s_rScatterMaxInstances(
	"r_scatterMaxInstances",
	65536,
	ConfigVarNone);

static CConfigVar g_ScatterDensity(
	"r_scatterDensity",
	1.0f,
	ConfigVarArchive,
	0.0f,
	4.0f,
	"Scales generated scatter density");

static uint64 ScatterPackCellKey(
	int32 cellX,
	int32 cellZ)
{
	return (uint64(uint32(cellX)) << 32) | uint64(uint32(cellZ));
}

static CMatrix4 ScatterTiltMatrix(const CVector3& up)
{
	const float32 k = 1.0f / (1.0f + up.m_Y);
	CMatrix4 tilt(1.0f);
	tilt.m_Data[0] = 1.0f - k * up.m_X * up.m_X;
	tilt.m_Data[1] = -up.m_X;
	tilt.m_Data[2] = -k * up.m_X * up.m_Z;
	tilt.m_Data[4] = up.m_X;
	tilt.m_Data[5] = up.m_Y;
	tilt.m_Data[6] = up.m_Z;
	tilt.m_Data[8] = -k * up.m_X * up.m_Z;
	tilt.m_Data[9] = -up.m_Z;
	tilt.m_Data[10] = 1.0f - k * up.m_Z * up.m_Z;

	return tilt;
}

SCENE_REGISTER_COMPONENT(CScatter);

CScatter::CScatter(const CScatter& other) :
	CEntityComponent(other),
	m_CachedWorldBasis(other.m_CachedWorldBasis),
	m_CachedWorldPosition(other.m_CachedWorldPosition),
	m_ModelGUID(other.m_ModelGUID),
	m_InstanceDataGUID(other.m_InstanceDataGUID),
	m_MaterialGUIDs(other.m_MaterialGUIDs),
	m_Instances(other.m_Instances),
	m_Chunks(other.m_Chunks),
	m_pMesh(other.m_pMesh),
	m_hInstanceBuffer(0),
	m_ChunkSize(other.m_ChunkSize),
	m_DrawDistance(other.m_DrawDistance),
	m_LodBias(other.m_LodBias),
	m_pRenderer(CF_NULL),
	m_CastShadows(other.m_CastShadows),
	m_Seed(other.m_Seed),
	m_Size(other.m_Size),
	m_Density(other.m_Density),
	m_MinScale(other.m_MinScale),
	m_MaxScale(other.m_MaxScale),
	m_RandomYaw(other.m_RandomYaw),
	m_MaxSlopeDegrees(other.m_MaxSlopeDegrees),
	m_AlignToGround(other.m_AlignToGround),
	m_HeightOffset(other.m_HeightOffset),
	m_Exclusions(other.m_Exclusions),
	m_InstanceCount(other.m_InstanceCount),
	m_MaxInstances(other.m_MaxInstances),
	m_IsDirty(true),
	m_HasBuilt(false)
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
		m_InstanceDataGUID = other.m_InstanceDataGUID;
		m_MaterialGUIDs = other.m_MaterialGUIDs;
		m_Instances = other.m_Instances;
		m_Chunks = other.m_Chunks;
		m_pMesh = other.m_pMesh;
		m_hInstanceBuffer = 0;
		m_ChunkSize = other.m_ChunkSize;
		m_DrawDistance = other.m_DrawDistance;
		m_LodBias = other.m_LodBias;
		m_pRenderer = CF_NULL;
		m_CastShadows = other.m_CastShadows;
		m_Seed = other.m_Seed;
		m_Size = other.m_Size;
		m_Density = other.m_Density;
		m_MinScale = other.m_MinScale;
		m_MaxScale = other.m_MaxScale;
		m_RandomYaw = other.m_RandomYaw;
		m_MaxSlopeDegrees = other.m_MaxSlopeDegrees;
		m_AlignToGround = other.m_AlignToGround;
		m_HeightOffset = other.m_HeightOffset;
		m_Exclusions = other.m_Exclusions;
		m_InstanceCount = other.m_InstanceCount;
		m_MaxInstances = other.m_MaxInstances;
		m_Generation = ScatterGenerationState_t();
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
		SceneComponentProperty_t("instanceData", &CScatter::m_InstanceDataGUID),
		SceneComponentProperty_t("chunkSize", &CScatter::m_ChunkSize),
		SceneComponentProperty_t("maxInstances", &CScatter::m_MaxInstances),
		SceneComponentProperty_t("seed", &CScatter::m_Seed),
		SceneComponentProperty_t("size", &CScatter::m_Size),
		SceneComponentProperty_t("density", &CScatter::m_Density),
		SceneComponentProperty_t("minScale", &CScatter::m_MinScale),
		SceneComponentProperty_t("maxScale", &CScatter::m_MaxScale),
		SceneComponentProperty_t("randomYaw", &CScatter::m_RandomYaw),
		SceneComponentProperty_t("maxSlopeDegrees", &CScatter::m_MaxSlopeDegrees),
		SceneComponentProperty_t("alignToGround", &CScatter::m_AlignToGround),
		SceneComponentProperty_t("heightOffset", &CScatter::m_HeightOffset),
		SceneComponentProperty_t("exclusions", &CScatter::m_Exclusions),
		SceneComponentProperty_t("castShadows", &CScatter::m_CastShadows),
		SceneComponentProperty_t("drawDistance", &CScatter::m_DrawDistance),
		SceneComponentProperty_t("lodBias", &CScatter::m_LodBias),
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

	if (m_InstanceDataGUID.IsValid())
	{
		const AssetEntry_t* entry = CAssetDatabase::FindByGUID(
			m_InstanceDataGUID);
		if (!entry)
		{
			char guidBuffer[33];
			m_InstanceDataGUID.WriteHex(guidBuffer);
			Error(
				"[CScatter] Failed to resolve instance data %s\n",
				guidBuffer);
		}
		else if (entry->m_Type != AssetType_t::ScatterData)
		{
			Error(
				"[CScatter] Failed to resolve instance data %s\n",
				entry->m_Path.c_str());
		}
		else
		{
			LoadInstanceData(entry->m_Path.c_str());
		}
	}

	return isModelLoaded && areMaterialsLoaded;
}

void CScatter::AddInstance(
	const CVector3& position,
	float32 yaw,
	float32 scale)
{
	if (m_Instances.Count() >= GetEffectiveMaxInstances())
	{
		WarningOnce("[CScatter] Instance cap reached, ignoring instance\n");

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

bool CScatter::LoadInstanceData(const char* pPath)
{
	if (!pPath)
	{
		Warning("[CScatter] Failed to load instance data\n");

		return false;
	}

	ScatterData_t data;
	if (!CScatterSerializer::LoadFromFile(pPath, data))
	{
		return false;
	}

	ClearInstances();

	for (int32 i = 0; i < data.m_Instances.Count(); i++)
	{
		const ScatterInstanceData_t& instance = data.m_Instances[i];
		AddInstance(
			CVector3(
				instance.m_X,
				instance.m_Y,
				instance.m_Z),
			instance.m_Yaw,
			instance.m_Scale);
	}

	return true;
}

const CVertexLayout& CScatter::GetInstanceLayout()
{
	static CVertexLayout s_InstanceLayout;
	static bool s_IsInstanceLayoutBuilt = false;
	if (!s_IsInstanceLayoutBuilt)
	{
		s_InstanceLayout.AddAttribute(
			"instanceRow0",
			uint32(VertexFormat_t::Float4),
			0,
			VertexSemantic_t::TexCoord2);
		s_InstanceLayout.AddAttribute(
			"instanceRow1",
			uint32(VertexFormat_t::Float4),
			4 * sizeof(float32),
			VertexSemantic_t::TexCoord3);
		s_InstanceLayout.AddAttribute(
			"instanceRow2",
			uint32(VertexFormat_t::Float4),
			8 * sizeof(float32),
			VertexSemantic_t::TexCoord4);
		s_InstanceLayout.SetStride(12 * sizeof(float32));
		s_IsInstanceLayoutBuilt = true;
	}

	return s_InstanceLayout;
}

void CScatter::Update(
	IRenderer& renderer,
	const CTransform* pTransform,
	float64 deadline)
{
	CMatrix4 worldBasis(1.0f);
	CVector3d worldPosition(0.0, 0.0, 0.0);
	if (pTransform)
	{
		worldBasis = pTransform->GetWorldBasis();
		worldPosition = pTransform->GetWorldPosition();
	}

	if (m_IsDirty && m_Generation.m_IsActive)
	{
		m_Generation = ScatterGenerationState_t();
	}

	if (!m_Generation.m_IsActive)
	{
		if (m_HasBuilt && !m_IsDirty &&
			worldBasis == m_CachedWorldBasis &&
			worldPosition == m_CachedWorldPosition)
		{
			return;
		}

		if (m_Exclusions.Count() % 3 != 0)
		{
			WarningOnce(
				"[CScatter] Exclusions count is not a multiple of 3, "
				"ignoring trailing values\n");
		}

		m_Generation.m_Rules.m_Seed = uint32(m_Seed);
		m_Generation.m_Rules.m_Size = m_Size;
		m_Generation.m_Rules.m_Density = m_Density * g_ScatterDensity.GetFloat();
		m_Generation.m_Rules.m_MinScale = m_MinScale;
		m_Generation.m_Rules.m_MaxScale = m_MaxScale;
		m_Generation.m_Rules.m_RandomYaw = m_RandomYaw;
		m_Generation.m_Rules.m_MaxSlopeDegrees = m_MaxSlopeDegrees;
		m_Generation.m_Rules.m_AlignToGround = m_AlignToGround;
		m_Generation.m_Rules.m_HeightOffset = m_HeightOffset;
		m_Generation.m_Rules.m_Exclusions = m_Exclusions;
		TerrainScatterTransform_t(worldBasis, worldPosition).GetGridPosition(
			m_Generation.m_Rules.m_GridX,
			m_Generation.m_Rules.m_GridZ);
		m_Generation.m_WorldBasis = worldBasis;
		m_Generation.m_WorldPosition = worldPosition;
		m_Generation.m_IsActive = true;
		m_IsDirty = false;
	}

	const float64 buildDeadline = m_HasBuilt ? deadline : DBL_MAX;
	CMesh* pMesh = m_pMesh.Get();
	const bool hasMeshData =
		pMesh && pMesh->HasSubMeshes() && pMesh->GetData();
	if (!m_Generation.m_IsPlaced)
	{
		if (!PlaceInstances(pMesh, buildDeadline))
		{
			return;
		}

		m_Generation.m_IsPlaced = true;
	}

	if (hasMeshData && !BuildChunks(pMesh, buildDeadline))
	{
		return;
	}

	ReleaseInstanceBuffer();
	m_pRenderer = &renderer;
	m_Chunks = m_Generation.m_Chunks;
	m_InstanceCount = m_Generation.m_PlacedInstances.Count();
	m_CachedWorldBasis = m_Generation.m_WorldBasis;
	m_CachedWorldPosition = m_Generation.m_WorldPosition;
	m_HasBuilt = true;
	if (m_Generation.m_InstanceRows.Count() > 0)
	{
		m_hInstanceBuffer = renderer.CreateVertexBuffer(
			m_Generation.m_InstanceRows.Base(),
			uint64(m_Generation.m_InstanceRows.Count()) * uint64(sizeof(float32)),
			BufferUsage_t::Static);
		if (!m_hInstanceBuffer)
		{
			Warning("[CScatter] Failed to create instance buffer\n");
		}
	}

	m_Generation = ScatterGenerationState_t();
}

int32 CScatter::GetChunkLod(int32 chunkIndex) const
{
	const ScatterChunk_t* pChunk = GetChunk(chunkIndex);

	return pChunk && pChunk->m_CurrentLod >= 0 ? pChunk->m_CurrentLod : 0;
}

int32 CScatter::SelectChunkLod(int32 chunkIndex, float32 screenSize)
{
	ScatterChunk_t* pChunk = chunkIndex >= 0 && chunkIndex < m_Chunks.Count()
		? &m_Chunks[chunkIndex]
		: CF_NULL;
	if (!pChunk)
	{
		return 0;
	}

	CMesh* pMesh = m_pMesh.Get();
	CModel* pModel = pMesh ? pMesh->GetData() : CF_NULL;
	if (!pModel || pModel->GetLodCount() <= 1)
	{
		pChunk->m_CurrentLod = 0;

		return 0;
	}

	const int32 selectedLod = pModel->SelectLod(screenSize, pChunk->m_CurrentLod);
	pChunk->m_CurrentLod = selectedLod;

	return selectedLod;
}

int32 CScatter::GetEffectiveMaxInstances() const
{
	if (m_MaxInstances > 0)
	{
		return m_MaxInstances;
	}

	const int32 value = s_rScatterMaxInstances.GetInt();

	return value < 1 ? 1 : value;
}

void CScatter::ReleaseInstanceBuffer()
{
	if (m_hInstanceBuffer && m_pRenderer)
	{
		m_pRenderer->DestroyBuffer(m_hInstanceBuffer);
	}

	m_hInstanceBuffer = 0;
}

bool CScatter::PlaceInstances(const CMesh* pMesh, float64 deadline)
{
	CTerrain* pTerrain = CTerrain::Find();
	CTerrainScatterSurface terrainSurface(
		pTerrain,
		m_Generation.m_WorldBasis,
		m_Generation.m_WorldPosition);
	CFlatScatterSurface flatSurface;
	const IScatterSurface* pSurface = &flatSurface;
	if (pTerrain != nullptr)
	{
		pSurface = &terrainSurface;
	}

	bool isComplete = false;
	do
	{
		isComplete = ScatterPlacement::GenerateRows(
			m_Generation.m_Rules,
			*pSurface,
			s_CellsPerBatch,
			m_Generation.m_NextCellRow,
			m_Generation.m_PlacedInstances);
	} while (!isComplete && CTime::GetTimeSinceStartup() < deadline);

	if (!isComplete)
	{
		return false;
	}

	const int32 maxInstances = GetEffectiveMaxInstances();
	bool isTruncated = false;
	if (m_Generation.m_PlacedInstances.Count() > maxInstances)
	{
		m_Generation.m_PlacedInstances.SetCount(maxInstances);
		isTruncated = true;
	}

	for (int32 i = 0; i < m_Instances.Count(); i++)
	{
		if (m_Generation.m_PlacedInstances.Count() >= maxInstances)
		{
			isTruncated = true;

			break;
		}

		ScatterInstance_t instance = m_Instances[i];
		if (m_Generation.m_Rules.m_AlignToGround > 0.0f && pTerrain)
		{
			CVector3 normal;
			if (terrainSurface.SampleNormalExact(
				instance.m_Position.m_X,
				instance.m_Position.m_Z,
				normal))
			{
				instance.m_Up = ScatterPlacement::ComputeUp(
					normal,
					m_Generation.m_Rules.m_AlignToGround);
			}
		}

		m_Generation.m_PlacedInstances.AddToTail(instance);
	}

	if (isTruncated)
	{
		WarningOnce("[CScatter] Instance cap reached, truncating instances\n");
	}

	if (pMesh && pMesh->HasSubMeshes() && pMesh->GetData())
	{
		const float32 chunkSize = m_ChunkSize > 0.0f
			? m_ChunkSize
			: s_DefaultChunkSize;
		const float64 chunkSizeValue = float64(chunkSize);
		ScatterCellMap_t cellMap;
		cellMap.Init(1024);
		for (int32 i = 0; i < m_Generation.m_PlacedInstances.Count(); i++)
		{
			const ScatterInstance_t& instance = m_Generation.m_PlacedInstances[i];
			const int32 cellX = int32(floor(
				float64(instance.m_Position.m_X) / chunkSizeValue));
			const int32 cellZ = int32(floor(
				float64(instance.m_Position.m_Z) / chunkSizeValue));
			const uint64 cellKey = ScatterPackCellKey(cellX, cellZ);
			int32 chunkIndex = cellMap.Find(cellKey);
			if (chunkIndex < 0)
			{
				chunkIndex = m_Generation.m_ChunkCellXs.Count();
				m_Generation.m_ChunkCellXs.AddToTail(cellX);
				m_Generation.m_ChunkCellZs.AddToTail(cellZ);
				m_Generation.m_ChunkInstanceIndices.AddToTail(CUtlVector<int32>());
				cellMap.Insert(cellKey, chunkIndex);
			}

			m_Generation.m_ChunkInstanceIndices[chunkIndex].AddToTail(i);
		}

		m_Generation.m_InstanceRows.EnsureCapacity(m_Generation.m_PlacedInstances.Count() * 12);
	}

	return true;
}

bool CScatter::BuildChunks(const CMesh* pMesh, float64 deadline)
{
	if (!pMesh)
	{
		return true;
	}

	const CMatrix4& worldBasis = m_Generation.m_WorldBasis;
	const CVector3d& worldPosition = m_Generation.m_WorldPosition;
	const float32 chunkSize = m_ChunkSize > 0.0f
		? m_ChunkSize
		: s_DefaultChunkSize;
	const float64 chunkSizeValue = float64(chunkSize);
	const CVector3 modelCenter = pMesh->GetAABBCenter();
	const CVector3 modelExtent = pMesh->GetAABBExtent();
	CUtlVector<float32>& instanceRows = m_Generation.m_InstanceRows;
	uint32 firstInstance = uint32(instanceRows.Count() / 12);
	while (m_Generation.m_NextChunk < m_Generation.m_ChunkCellXs.Count())
	{
		const int32 chunkIndex = m_Generation.m_NextChunk++;
		const float64 localCenterX =
			(float64(m_Generation.m_ChunkCellXs[chunkIndex]) + 0.5) * chunkSizeValue;
		const float64 localCenterZ =
			(float64(m_Generation.m_ChunkCellZs[chunkIndex]) + 0.5) * chunkSizeValue;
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
		float32 chunkMaxScale = 0.0f;
		bool hasMaxScale = false;
		CVector3 boundsMin(0.0f, 0.0f, 0.0f);
		CVector3 boundsMax(0.0f, 0.0f, 0.0f);
		const CUtlVector<int32>& indices =
			m_Generation.m_ChunkInstanceIndices[chunkIndex];
		for (int32 k = 0; k < indices.Count(); k++)
		{
			const ScatterInstance_t& instance = m_Generation.m_PlacedInstances[indices[k]];
			if (!hasMaxScale || instance.m_Scale > chunkMaxScale)
			{
				chunkMaxScale = instance.m_Scale;
				hasMaxScale = true;
			}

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
				instance.m_Yaw * CMaths::Rad2Deg,
				CVector3(0.0f, 1.0f, 0.0f));
			if (instance.m_Up != CVector3(0.0f, 1.0f, 0.0f))
			{
				instanceRotation =
					ScatterTiltMatrix(instance.m_Up) * instanceRotation;
			}
			CMatrix4 instanceMatrix = worldBasis *
				instanceRotation.ToTransformMatrix(
					CVector3(0.0f, 0.0f, 0.0f),
					CVector3(
						instance.m_Scale,
						instance.m_Scale,
						instance.m_Scale));
			instanceMatrix.m_Data[12] = float32(instanceWorldX - anchorX);
			instanceMatrix.m_Data[13] = float32(instanceWorldY - anchorY);
			instanceMatrix.m_Data[14] = float32(instanceWorldZ - anchorZ);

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
					boundsMin = CVector3(
						transformed.m_X,
						transformed.m_Y,
						transformed.m_Z);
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

			const float64 entityOffsetX =
				float64(worldBasis.m_Data[0]) * float64(instance.m_Position.m_X) +
				float64(worldBasis.m_Data[4]) * float64(instance.m_Position.m_Y) +
				float64(worldBasis.m_Data[8]) * float64(instance.m_Position.m_Z);
			const float64 entityOffsetY =
				float64(worldBasis.m_Data[1]) * float64(instance.m_Position.m_X) +
				float64(worldBasis.m_Data[5]) * float64(instance.m_Position.m_Y) +
				float64(worldBasis.m_Data[9]) * float64(instance.m_Position.m_Z);
			const float64 entityOffsetZ =
				float64(worldBasis.m_Data[2]) * float64(instance.m_Position.m_X) +
				float64(worldBasis.m_Data[6]) * float64(instance.m_Position.m_Y) +
				float64(worldBasis.m_Data[10]) * float64(instance.m_Position.m_Z);
			instanceMatrix.m_Data[12] = float32(entityOffsetX);
			instanceMatrix.m_Data[13] = float32(entityOffsetY);
			instanceMatrix.m_Data[14] = float32(entityOffsetZ);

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
		chunk.m_MaxScale = hasMaxScale ? chunkMaxScale : 1.0f;
		firstInstance += chunk.m_Count;
		m_Generation.m_Chunks.AddToTail(chunk);

		if (CTime::GetTimeSinceStartup() >= deadline)
		{
			return false;
		}
	}

	return true;
}