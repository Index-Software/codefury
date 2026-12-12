//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "terrain/CTerrainData.h"
#include "terrain/TerrainSerializer.h"
#include "dbg.h"
#include "debug/Profiler.h"
#include "config/ConfigVar.h"
#include "renderer/material/Material.h"
#include "renderer/model/Model.h"
#include "utils/UtlMemory.h"
#include "utils/Utils.h"
#include "mathsfury/Vector4.h"
#include <stdio.h>
#include <string.h>

static CConfigVar s_rTerrainMaxNodes(
	"r_terrainMaxNodes",
	int32(4096),
	ConfigVarArchive,
	int32(1),
	int32(1048576),
	"Maximum terrain nodes kept resident");

static CConfigVar s_rTerrainLodRange(
	"r_terrainLodRange",
	3.0f,
	ConfigVarArchive,
	0.1f,
	100.0f,
	"Terrain LOD range in level-0 node extents");

static CConfigVar s_rTerrainShowLod(
	"r_terrainShowLod",
	false,
	ConfigVarArchive,
	"Color terrain nodes by LOD level");

static CVertexLayout BuildTerrainLayout()
{
	CVertexLayout layout;
	layout.AddAttribute(
		"position",
		uint32(VertexFormat_t::Short4_Norm),
		0,
		VertexSemantic_t::Position);
	layout.AddAttribute(
		"normal",
		uint32(VertexFormat_t::UByte4_Norm),
		4 * sizeof(int16),
		VertexSemantic_t::Normal);
	layout.SetStride(uint32(sizeof(TerrainVertex_t)));

	return layout;
}

static CColor GetDebugLodColor(uint32 level)
{
	switch (level % 8)
	{
		case 0:
			return CColor(1.0f, 0.0f, 0.0f, 1.0f);
		case 1:
			return CColor(1.0f, 0.5f, 0.0f, 1.0f);
		case 2:
			return CColor(1.0f, 1.0f, 0.0f, 1.0f);
		case 3:
			return CColor(0.0f, 1.0f, 0.0f, 1.0f);
		case 4:
			return CColor(0.0f, 1.0f, 1.0f, 1.0f);
		case 5:
			return CColor(0.0f, 0.0f, 1.0f, 1.0f);
		case 6:
			return CColor(1.0f, 0.0f, 1.0f, 1.0f);
		default:
			return CColor(1.0f, 1.0f, 1.0f, 1.0f);
	}
}

static bool GetRegionStem(
	const char* pPath,
	char* pBuffer,
	uint32 bufferSize)
{
	const uint32 suffixLength = 5;
	const uint32 length = uint32(strlen(pPath));
	uint32 stemLength = length;
	if (length > suffixLength &&
		strcmp(pPath + length - suffixLength, ".terw") == 0)
	{
		stemLength = length - suffixLength;
	}

	if (stemLength + 1 > bufferSize)
	{
		return false;
	}

	memcpy(pBuffer, pPath, stemLength);
	pBuffer[stemLength] = 0;

	return true;
}

static bool FormatRegionPath(
	const char* pStem,
	uint32 regionX,
	uint32 regionZ,
	char* pBuffer,
	uint32 bufferSize)
{
	const int32 written = sprintf(
		pBuffer,
		"%s_%u_%u.ter",
		pStem,
		regionX,
		regionZ);

	return written >= 0 && uint32(written) < bufferSize;
}

static bool ReadWorldFile(
	const char* pPath,
	TerrainWorldData_t& outWorld)
{
	const CUtlVector<uint8> bytes = CUtils::ReadBinaryFile(
		CFixedString(pPath));
	if (bytes.Count() == 0)
	{
		Warning("[CTerrainData] Failed to read %s\n", pPath);

		return false;
	}

	if (!CTerrainSerializer::Deserialize(bytes, outWorld))
	{
		Warning("[CTerrainData] Invalid terrain world %s\n", pPath);

		return false;
	}

	return true;
}

static bool ReadRegionFile(
	const char* pPath,
	uint32 regionX,
	uint32 regionZ,
	TerrainRegionData_t& outRegion)
{
	const CUtlVector<uint8> bytes = CUtils::ReadBinaryFile(
		CFixedString(pPath));
	if (bytes.Count() == 0)
	{
		Warning("[CTerrainData] Failed to read %s\n", pPath);

		return false;
	}

	if (!CTerrainSerializer::Deserialize(bytes, outRegion))
	{
		Warning("[CTerrainData] Invalid terrain region %s\n", pPath);

		return false;
	}

	if (outRegion.m_RX != regionX || outRegion.m_RZ != regionZ)
	{
		Warning(
			"[CTerrainData] Terrain region %s has wrong coordinates\n",
			pPath);

		return false;
	}

	return true;
}

CTerrainData::CTerrainData(IRenderer* pRenderer) :
	m_pRenderer(pRenderer),
	m_LastColor(0.5f, 0.5f, 0.5f, 1.0f),
	m_SampleSpacing(0.0),
	m_hIndexBuffer(0),
	m_LevelCount(0),
	m_NodesPerSide(0),
	m_RenderableCursor(0),
	m_HasRefreshedMaterials(false),
	m_LastShowLod(false),
	m_HasWarnedLodRangeClamp(false)
{
	m_Layout = BuildTerrainLayout();
	m_HeightsScratch.SetCount(int32(
		s_TerrainNodeSamples * s_TerrainNodeSamples));
}

CTerrainData::~CTerrainData()
{
	ReleaseBuffers();
	for (int32 i = 0; i < m_Renderables.Count(); i++)
	{
		CTerrainNodeRenderable* pRenderable = m_Renderables[i];
		pRenderable->~CTerrainNodeRenderable();
		CUtlMemory::Free(pRenderable);
	}
	m_Renderables.RemoveAll();
}

CRef<CTerrainData> CTerrainData::LoadFromFile(
	IRenderer* pRenderer,
	const char* pPath)
{
	if (!pRenderer || !pPath)
	{
		Warning("[CTerrainData] Failed to load terrain %s\n", pPath);

		return CRef<CTerrainData>();
	}

	CRef<CTerrainData> data = CRef<CTerrainData>::Create(pRenderer);
	if (!data.IsValid() || !data->Load(pPath))
	{
		return CRef<CTerrainData>();
	}

	return data;
}

CMaterial* CTerrainData::GetLevelMaterial(uint32 level) const
{
	if (level >= m_LevelCount)
	{
		return CF_NULL;
	}

	return m_Materials.Get(int32(level));
}

const CUtlVector<TerrainSelection_t>& CTerrainData::Select(
	const CVector3d& cameraPosition,
	const CVector3d& terrainOrigin,
	const Plane_t* pFrustumPlanes,
	const CColor& color)
{
	PROFILE_SCOPE("Terrain Select");

	const float64 requestedRange = float64(s_rTerrainLodRange.GetFloat()) *
		CTerrainGeometry::GetNodeExtent(0, m_SampleSpacing) *
		float64(CModel::GetLodBias());
	const float64 baseRange = CTerrainGeometry::ClampBaseRange(
		requestedRange,
		m_SampleSpacing);
	if (baseRange > requestedRange && !m_HasWarnedLodRangeClamp)
	{
		Warning(
			"[CTerrainData] Terrain LOD range %f clamped to %f\n",
			float32(requestedRange),
			float32(baseRange));
		m_HasWarnedLodRangeClamp = true;
	}

	RefreshLevelMaterials(
		baseRange,
		s_rTerrainShowLod.GetBool(),
		color);
	CTerrainGeometry::SelectNodes(
		m_NodeInfos,
		m_NodeGrid,
		m_LevelOffsets,
		m_NodesPerSide,
		m_SampleSpacing,
		terrainOrigin,
		cameraPosition,
		pFrustumPlanes,
		baseRange,
		m_Selections);

	return m_Selections;
}

void CTerrainData::BeginRenderables()
{
	m_RenderableCursor = 0;
}

CTerrainNodeRenderable* CTerrainData::AcquireRenderable(
	const TerrainSelection_t& selection,
	const CVector3d& terrainOrigin)
{
	if (selection.m_NodeIndex < 0 ||
		selection.m_NodeIndex >= m_Nodes.Count())
	{
		return CF_NULL;
	}

	if (m_RenderableCursor >= m_Renderables.Count())
	{
		void* pMemory = CUtlMemory::Alloc(sizeof(CTerrainNodeRenderable));
		if (!pMemory)
		{
			return CF_NULL;
		}

		m_Renderables.AddToTail(
			new(pMemory) CTerrainNodeRenderable());
	}

	CTerrainNodeRenderable* pRenderable =
		m_Renderables[m_RenderableCursor];
	pRenderable->m_pData = this;
	pRenderable->m_NodeIndex = selection.m_NodeIndex;
	pRenderable->m_QuadrantMask = selection.m_QuadrantMask;
	pRenderable->m_TerrainOrigin = terrainOrigin;
	m_RenderableCursor++;

	return pRenderable;
}

bool CTerrainData::Load(const char* pPath)
{
	TerrainWorldData_t world;
	if (!ReadWorldFile(pPath, world))
	{
		return false;
	}

	m_SampleSpacing = float64(world.m_SampleSpacing);
	m_NodesPerSide = world.m_NodesPerSide;
	m_LevelCount = uint32(world.m_LevelCount);
	char stem[1024];
	if (!GetRegionStem(pPath, stem, uint32(sizeof(stem))))
	{
		Warning("[CTerrainData] Terrain path too long %s\n", pPath);

		return false;
	}

	CUtlVector<TerrainRegionData_t> regions;
	CUtlVector<CFixedString> regionPaths;
	uint32 totalNodes = uint32(world.m_NodeRecords.Count());
	for (uint32 regionZ = 0; regionZ < world.m_RegionsPerSide; regionZ++)
	{
		for (uint32 regionX = 0; regionX < world.m_RegionsPerSide; regionX++)
		{
			const uint32 presentIndex =
				regionZ * world.m_RegionsPerSide + regionX;
			if (world.m_RegionPresent[presentIndex] == 0)
			{
				continue;
			}

			char regionPath[1024];
			if (!FormatRegionPath(
					stem,
					regionX,
					regionZ,
					regionPath,
					uint32(sizeof(regionPath))))
			{
				Warning(
					"[CTerrainData] Terrain region path too long %s\n",
					pPath);

				return false;
			}

			TerrainRegionData_t region;
			if (!ReadRegionFile(
					regionPath,
					regionX,
					regionZ,
					region))
			{
				return false;
			}

			totalNodes += uint32(region.m_NodeRecords.Count());
			regions.AddToTail(region);
			regionPaths.AddToTail(CFixedString(regionPath));
		}
	}

	const int32 maxNodes = s_rTerrainMaxNodes.GetInt();
	if (totalNodes > uint32(maxNodes))
	{
		Warning(
			"[CTerrainData] Terrain %s has %u nodes, over the %d "
			"node limit (streaming arrives in a later phase)\n",
			pPath,
			totalNodes,
			maxNodes);

		return false;
	}

	const uint32 worldPayloadStart = CTerrainSerializer::GetWorldPayloadOffset(
		uint32(world.m_Palette.Count()),
		world.m_RegionsPerSide,
		uint32(world.m_NodeRecords.Count()));
	if (!AddNodes(
			world.m_NodeRecords,
			world.m_Payload,
			worldPayloadStart,
			pPath))
	{
		ReleaseBuffers();

		return false;
	}

	for (int32 i = 0; i < regions.Count(); i++)
	{
		const TerrainRegionData_t& region = regions[i];
		const uint32 regionPayloadStart =
			CTerrainSerializer::GetRegionPayloadOffset(
				uint32(region.m_NodeRecords.Count()));
		if (!AddNodes(
				region.m_NodeRecords,
				region.m_Payload,
				regionPayloadStart,
				regionPaths[i].c_str()))
		{
			ReleaseBuffers();

			return false;
		}
	}

	CUtlVector<uint16> indices;
	CTerrainGeometry::BuildIndexBuffer(indices);
	m_hIndexBuffer = m_pRenderer->CreateIndexBuffer(
		indices.Base(),
		uint64(indices.Count()) * sizeof(uint16),
		IndexFormat_t::UInt16,
		BufferUsage_t::Static);
	if (!m_hIndexBuffer)
	{
		Warning(
			"[CTerrainData] Failed to create index buffer for %s\n",
			pPath);
		ReleaseBuffers();

		return false;
	}

	int32 errorNodeIndex = -1;
	if (!CTerrainGeometry::BuildNodeGrid(
			m_NodeInfos,
			m_NodesPerSide,
			m_NodeGrid,
			m_LevelOffsets,
			errorNodeIndex))
	{
		if (errorNodeIndex >= 0 &&
			errorNodeIndex < m_NodeSourcePaths.Count())
		{
			Warning(
				"[CTerrainData] Duplicate or invalid terrain node in %s\n",
				m_NodeSourcePaths[errorNodeIndex].c_str());
		}
		else
		{
			Warning("[CTerrainData] Terrain %s is missing nodes\n", pPath);
		}

		ReleaseBuffers();

		return false;
	}

	if (!CreateLevelMaterials())
	{
		Warning("[CTerrainData] Failed to create materials for %s\n", pPath);
		ReleaseBuffers();

		return false;
	}

	m_NodeSourcePaths.RemoveAll();

	return true;
}

bool CTerrainData::AddNodes(
	const CUtlVector<TerrainNodeRecord_t>& records,
	const CUtlVector<uint8>& payload,
	uint32 payloadStart,
	const char* pSourcePath)
{
	if (m_HeightsScratch.Count() !=
		int32(s_TerrainNodeSamples * s_TerrainNodeSamples))
	{
		m_HeightsScratch.SetCount(int32(
			s_TerrainNodeSamples * s_TerrainNodeSamples));
	}

	for (int32 i = 0; i < records.Count(); i++)
	{
		const TerrainNodeRecord_t& record = records[i];
		if (record.m_HeightsOffset < payloadStart)
		{
			Warning(
				"[CTerrainData] Invalid heights block in %s\n",
				pSourcePath);

			return false;
		}

		const uint32 payloadOffset = record.m_HeightsOffset - payloadStart;
		if (uint64(payloadOffset) + uint64(record.m_HeightsSize) >
			uint64(payload.Count()))
		{
			Warning(
				"[CTerrainData] Invalid heights block in %s\n",
				pSourcePath);

			return false;
		}

		for (uint32 sample = 0; sample < s_TerrainNodeSamples *
				s_TerrainNodeSamples; sample++)
		{
			uint32 quantized = uint32(CTerrainGeometry::DecodeHeightSample(
				payload.Base(),
				payloadOffset + sample * 2));
			if (quantized > 65534)
			{
				quantized = 65534;
			}

			m_HeightsScratch[int32(sample)] =
				float32(quantized) / 65534.0f;
		}

		const float32 spacing = float32(CTerrainGeometry::GetNodeExtent(
			uint32(record.m_Level),
			m_SampleSpacing));
		CUtlVector<TerrainVertex_t> vertices;
		vertices.SetCount(int32(
			s_TerrainVertexSamples * s_TerrainVertexSamples));
		CTerrainGeometry::BuildNodeVertices(
			m_HeightsScratch.Base(),
			record.m_MinH,
			record.m_MaxH,
			spacing,
			vertices.Base());
		BufferHandle hVertexBuffer = m_pRenderer->CreateVertexBuffer(
			vertices.Base(),
			uint64(vertices.Count()) * sizeof(TerrainVertex_t),
			BufferUsage_t::Static);
		if (!hVertexBuffer)
		{
			Warning(
				"[CTerrainData] Failed to create vertex buffer for %s\n",
				pSourcePath);

			return false;
		}

		TerrainRuntimeNode_t node;
		node.m_Info.m_MinH = record.m_MinH;
		node.m_Info.m_MaxH = record.m_MaxH;
		node.m_Info.m_Level = uint32(record.m_Level);
		node.m_Info.m_IX = record.m_IX;
		node.m_Info.m_IZ = record.m_IZ;
		node.m_hVertexBuffer = hVertexBuffer;
		m_Nodes.AddToTail(node);
		m_NodeInfos.AddToTail(node.m_Info);
		m_NodeSourcePaths.AddToTail(CFixedString(pSourcePath));
	}

	return true;
}

bool CTerrainData::CreateLevelMaterials()
{
	m_Materials.RemoveAll();
	m_MorphStarts.SetCount(int32(m_LevelCount));
	m_MorphEnds.SetCount(int32(m_LevelCount));
	for (uint32 i = 0; i < m_LevelCount; i++)
	{
		m_MorphStarts[int32(i)] = -1.0f;
		m_MorphEnds[int32(i)] = -1.0f;
	}

	for (uint32 level = 0; level < m_LevelCount; level++)
	{
		CRef<CMaterial> material = CRef<CMaterial>::Create(m_pRenderer);
		if (!material.IsValid())
		{
			return false;
		}

		material->SetShader("lighting/Terrain");
		if (material->GetShader().IsValid())
		{
			material->SetFloat("Smoothness", 0.0f);
			material->SetFloat("Metallic", 0.0f);
			material->SetFloat("MorphStart", 0.0f);
			material->SetFloat("MorphEnd", 0.0f);
			material->SetVector(
				"Color",
				CVector4(0.5f, 0.5f, 0.5f, 1.0f));
		}

		m_Materials.Add(material.Get());
	}

	return true;
}

void CTerrainData::RefreshLevelMaterials(
	float64 baseRange,
	bool showLod,
	const CColor& color)
{
	const bool isColorChanged = !m_HasRefreshedMaterials ||
		m_LastShowLod != showLod ||
		color.m_R != m_LastColor.m_R ||
		color.m_G != m_LastColor.m_G ||
		color.m_B != m_LastColor.m_B ||
		color.m_A != m_LastColor.m_A;
	for (uint32 level = 0; level < m_LevelCount; level++)
	{
		CMaterial* pMaterial = GetLevelMaterial(level);
		if (!pMaterial || !pMaterial->GetShader().IsValid())
		{
			continue;
		}

		float32 morphStart = 0.0f;
		float32 morphEnd = 0.0f;
		CTerrainGeometry::GetMorphRange(
			baseRange,
			level,
			morphStart,
			morphEnd);
		if (!m_HasRefreshedMaterials ||
			morphStart != m_MorphStarts[int32(level)] ||
			morphEnd != m_MorphEnds[int32(level)])
		{
			pMaterial->SetFloat("MorphStart", morphStart);
			pMaterial->SetFloat("MorphEnd", morphEnd);
			m_MorphStarts[int32(level)] = morphStart;
			m_MorphEnds[int32(level)] = morphEnd;
		}

		if (isColorChanged)
		{
			const CColor levelColor = showLod
				? GetDebugLodColor(level)
				: color;
			pMaterial->SetVector(
				"Color",
				CVector4(
					levelColor.m_R,
					levelColor.m_G,
					levelColor.m_B,
					levelColor.m_A));
		}
	}

	m_LastColor = color;
	m_LastShowLod = showLod;
	m_HasRefreshedMaterials = true;
}

void CTerrainData::ReleaseBuffers()
{
	if (!m_pRenderer)
	{
		return;
	}

	if (m_hIndexBuffer)
	{
		m_pRenderer->DestroyBuffer(m_hIndexBuffer);
		m_hIndexBuffer = 0;
	}

	for (int32 i = 0; i < m_Nodes.Count(); i++)
	{
		if (m_Nodes[i].m_hVertexBuffer)
		{
			m_pRenderer->DestroyBuffer(m_Nodes[i].m_hVertexBuffer);
			m_Nodes[i].m_hVertexBuffer = 0;
		}
	}
}

CTerrainNodeRenderable::CTerrainNodeRenderable() :
	m_pData(CF_NULL),
	m_TerrainOrigin(0.0, 0.0, 0.0),
	m_NodeIndex(-1),
	m_QuadrantMask(0)
{
}

CTerrainNodeRenderable::~CTerrainNodeRenderable()
{
}

CMatrix4 CTerrainNodeRenderable::GetRelativeModelMatrix(
	const CVector3d& origin) const
{
	if (!m_pData || m_NodeIndex < 0 ||
		m_NodeIndex >= m_pData->m_Nodes.Count())
	{
		return CMatrix4(1.0f);
	}

	const TerrainRuntimeNode_t& node = m_pData->m_Nodes[m_NodeIndex];
	const float64 extent = CTerrainGeometry::GetNodeExtent(
		node.m_Info.m_Level,
		m_pData->m_SampleSpacing);
	const CVector3d nodeOrigin = m_TerrainOrigin + CVector3d(
		float64(node.m_Info.m_IX) * extent,
		0.0,
		float64(node.m_Info.m_IZ) * extent);
	CVector3d relative = nodeOrigin - origin;
	relative.m_Y += float64(node.m_Info.m_MinH);
	const float32 heightScale = node.m_Info.m_MaxH > node.m_Info.m_MinH
		? node.m_Info.m_MaxH - node.m_Info.m_MinH
		: 1.0f;

	return CMatrix4(1.0f).ToTransformMatrix(
		relative.ToVector3(),
		CVector3(
			float32(extent),
			heightScale,
			float32(extent)));
}

void CTerrainNodeRenderable::GetLocalBounds(
	CVector3& outCenter,
	CVector3& outExtent) const
{
	outCenter = CVector3(0.5f, 0.5f, 0.5f);
	outExtent = CVector3(0.5f, 0.5f, 0.5f);
}

CMaterial* CTerrainNodeRenderable::GetMaterial() const
{
	if (!m_pData || m_NodeIndex < 0 ||
		m_NodeIndex >= m_pData->m_Nodes.Count())
	{
		return CF_NULL;
	}

	return m_pData->GetLevelMaterial(
		m_pData->m_Nodes[m_NodeIndex].m_Info.m_Level);
}

bool CTerrainNodeRenderable::IsShadowCaster() const
{
	return false;
}

void CTerrainNodeRenderable::Draw(IRenderer& renderer) const
{
	if (!m_pData || m_NodeIndex < 0 ||
		m_NodeIndex >= m_pData->m_Nodes.Count())
	{
		return;
	}

	const TerrainRuntimeNode_t& node = m_pData->m_Nodes[m_NodeIndex];
	if (!node.m_hVertexBuffer || !m_pData->m_hIndexBuffer)
	{
		return;
	}

	renderer.SetVertexBuffer(
		node.m_hVertexBuffer,
		0,
		uint32(sizeof(TerrainVertex_t)),
		0,
		&m_pData->m_Layout);
	renderer.SetIndexBuffer(m_pData->m_hIndexBuffer, 0);
	const uint32 quadrantIndexCount =
		s_TerrainIndexQuadrantCount * s_TerrainIndexQuadrantCount * 6;
	for (uint32 quadrant = 0; quadrant < 4; quadrant++)
	{
		if ((m_QuadrantMask & (uint32(1) << quadrant)) == 0)
		{
			continue;
		}

		renderer.DrawIndexed(
			quadrantIndexCount,
			quadrant * quadrantIndexCount,
			0);
	}
}