//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "terrain/CTerrainData.h"
#include "terrain/TerrainSerializer.h"
#include "application/Application.h"
#include "config/ConCommand.h"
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

static CConfigVar s_rTerrainNodePool(
	"r_terrainNodePool",
	CApplication::GetPlatform() == Platform_t::PS3 ? 1024 : 2048,
	ConfigVarArchive,
	1,
	1048576,
	"Terrain node pool size");

static CConfigVar s_rTerrainLod(
	"r_terrainLod",
	0,
	ConfigVarArchive,
	0,
	16,
	"Terrain LOD: 0 full detail");

static CConfigVar s_rTerrainPinnedLevels(
	"r_terrainPinnedLevels",
	3,
	ConfigVarArchive,
	0,
	16,
	"Pinned levels from the root for single-region terrain");

static CConfigVar s_rTerrainUploadsPerFrame(
	"r_terrainUploadsPerFrame",
	16,
	ConfigVarArchive,
	1,
	1024,
	"Maximum terrain node uploads per frame");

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

static CConfigVar s_rTerrainShadows(
	"r_terrainShadows",
	true,
	ConfigVarArchive);

static CTerrainData* s_pActiveTerrainData = CF_NULL;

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

static uint32 GetTerrainSlotBytes()
{
	return uint32(s_TerrainVertexSamples * s_TerrainVertexSamples) *
		uint32(sizeof(TerrainVertex_t));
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

static bool ReadFileSize(
	const char* pPath,
	uint32& outSize)
{
	FILE* pFile = fopen(pPath, "rb");
	if (!pFile)
	{
		return false;
	}

	bool isOk = fseek(pFile, 0, SEEK_END) == 0;
	const long position = isOk ? ftell(pFile) : -1;
	fclose(pFile);
	if (position < 0 || position > 0x7fffffff)
	{
		return false;
	}

	outSize = uint32(position);

	return true;
}

static bool ReadHeightBlock(
	const char* pPath,
	uint32 offset,
	uint32 size,
	CUtlVector<uint8>& outBytes)
{
	FILE* pFile = fopen(pPath, "rb");
	if (!pFile)
	{
		return false;
	}

	bool isOk = fseek(pFile, long(offset), SEEK_SET) == 0;
	outBytes.SetCount(int32(size));
	if (isOk && size > 0)
	{
		isOk = fread(outBytes.Base(), 1, size_t(size), pFile) ==
			size_t(size);
	}

	fclose(pFile);

	return isOk;
}

static bool BuildVerticesFromHeightBytes(
	const uint8* pBytes,
	uint32 byteCount,
	float32 minHeight,
	float32 maxHeight,
	float32 spacing,
	CUtlVector<TerrainVertex_t>& outVertices)
{
	const uint32 sampleCount = s_TerrainNodeSamples * s_TerrainNodeSamples;
	if (!pBytes || byteCount < sampleCount * 2)
	{
		return false;
	}

	CUtlVector<float32> heights35;
	heights35.SetCount(int32(sampleCount));
	for (uint32 sample = 0; sample < sampleCount; sample++)
	{
		uint32 quantized = uint32(CTerrainGeometry::DecodeHeightSample(
			pBytes,
			sample * 2));
		if (quantized > 65534)
		{
			quantized = 65534;
		}

		heights35[int32(sample)] = float32(quantized) / 65534.0f;
	}

	outVertices.SetCount(int32(
		s_TerrainVertexSamples * s_TerrainVertexSamples));
	CTerrainGeometry::BuildNodeVertices(
		heights35.Base(),
		minHeight,
		maxHeight,
		spacing,
		outVertices.Base());

	return true;
}

static void LoadTerrainNodeJob(TerrainNodeLoadJob_t* pJob)
{
	CUtlVector<uint8> bytes;
	pJob->m_IsLoaded = ReadHeightBlock(
			pJob->m_Path.c_str(),
			pJob->m_Offset,
			pJob->m_Size,
			bytes) &&
		BuildVerticesFromHeightBytes(
			bytes.Base(),
			uint32(bytes.Count()),
			pJob->m_MinH,
			pJob->m_MaxH,
			pJob->m_Spacing,
			pJob->m_Vertices);
}

bool TerrainNodeIsResident(int32 nodeIndex, void* pContext)
{
	CTerrainData* pData = static_cast<CTerrainData*>(pContext);
	if (!pData || nodeIndex < 0 ||
		nodeIndex >= pData->m_NodeSlotIndices.Count())
	{
		return false;
	}

	return pData->m_NodeSlotIndices[nodeIndex] >= 0;
}

static bool ReadRegionHeader(
	const char* pPath,
	uint32 regionX,
	uint32 regionZ,
	TerrainRegionData_t& outRegion)
{
	uint32 fileSize = 0;
	if (!ReadFileSize(pPath, fileSize))
	{
		Warning("[CTerrainData] Failed to read %s\n", pPath);

		return false;
	}

	const uint32 fixedHeaderSize =
		CTerrainSerializer::GetRegionPayloadOffset(0);
	FILE* pFile = fopen(pPath, "rb");
	if (!pFile)
	{
		Warning("[CTerrainData] Failed to read %s\n", pPath);

		return false;
	}

	CUtlVector<uint8> fixedHeader;
	fixedHeader.SetCount(int32(fixedHeaderSize));
	const bool isFixedRead =
		fixedHeaderSize == 0 ||
		fread(
			fixedHeader.Base(),
			1,
			size_t(fixedHeaderSize),
			pFile) == size_t(fixedHeaderSize);
	if (!isFixedRead)
	{
		fclose(pFile);
		Warning("[CTerrainData] Failed to read %s\n", pPath);

		return false;
	}

	const uint32 nodeCount =
		uint32(fixedHeader[24]) |
		(uint32(fixedHeader[25]) << 8) |
		(uint32(fixedHeader[26]) << 16) |
		(uint32(fixedHeader[27]) << 24);
	const uint64 nodeRecordSize = uint64(
		CTerrainSerializer::GetRegionPayloadOffset(1) -
			CTerrainSerializer::GetRegionPayloadOffset(0));
	const uint64 headerSize64 = uint64(fixedHeaderSize) +
		uint64(nodeCount) * nodeRecordSize;
	if (headerSize64 > uint64(fileSize))
	{
		fclose(pFile);
		Warning("[CTerrainData] Invalid terrain region %s\n", pPath);

		return false;
	}

	CUtlVector<uint8> headerBytes;
	headerBytes.SetCount(int32(headerSize64));
	memcpy(
		headerBytes.Base(),
		fixedHeader.Base(),
		size_t(fixedHeaderSize));
	const uint32 restSize = uint32(headerSize64) - fixedHeaderSize;
	const bool isRestRead = restSize == 0 ||
		fread(
			headerBytes.Base() + fixedHeaderSize,
			1,
			size_t(restSize),
			pFile) == size_t(restSize);
	fclose(pFile);
	if (!isRestRead ||
		!CTerrainSerializer::DeserializeRegionHeader(
			headerBytes,
			fileSize,
			outRegion))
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
	m_hPoolBuffer(0),
	m_LevelCount(0),
	m_NodesPerSide(0),
	m_Generation(1),
	m_FrameCounter(0),
	m_LoadsCompleted(0),
	m_Evictions(0),
	m_PoolSize(0),
	m_MinLevel(0),
	m_MetadataBytes(0),
	m_RenderableCursor(0),
	m_HasRefreshedMaterials(false),
	m_LastShowLod(false),
	m_HasWarnedLodRangeClamp(false)
{
	m_Layout = BuildTerrainLayout();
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

	m_FrameCounter++;
	if (m_FrameCounter == 0xFFFFFFFF)
	{
		for (int32 i = 0; i < m_NodeLastUsedFrames.Count(); i++)
		{
			m_NodeLastUsedFrames[i] = 0;
		}

		m_FrameCounter = 1;
	}

	ProcessCompletions();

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
	CTerrainGeometry::SelectNodesResident(
		m_NodeInfos,
		m_NodeGrid,
		m_LevelOffsets,
		m_NodesPerSide,
		m_SampleSpacing,
		terrainOrigin,
		cameraPosition,
		pFrustumPlanes,
		baseRange,
		m_MinLevel,
		TerrainNodeIsResident,
		this,
		m_Selections,
		m_Requests);
	for (int32 i = 0; i < m_Selections.Count(); i++)
	{
		const int32 nodeIndex = m_Selections[i].m_NodeIndex;
		if (nodeIndex >= 0 && nodeIndex < m_NodeLastUsedFrames.Count())
		{
			m_NodeLastUsedFrames[nodeIndex] = m_FrameCounter;
		}
	}

	PushRequests();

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

static void TerrainStatsCommand(const CCommand&)
{
	if (s_pActiveTerrainData)
	{
		s_pActiveTerrainData->PrintStats();
	}
	else
	{
		Msg("No terrain loaded\n");
	}
}

static CConCommand s_terrainStats(
	"terrain_stats",
	TerrainStatsCommand,
	"Print terrain streaming stats");

void CTerrainData::PrintStats() const
{
	uint32 residentCount = 0;
	uint32 pinnedCount = 0;
	uint32 pendingCount = 0;
	uint32 failedCount = 0;
	for (int32 i = 0; i < m_Nodes.Count(); i++)
	{
		if (i < m_NodeSlotIndices.Count() && m_NodeSlotIndices[i] >= 0)
		{
			residentCount++;
		}

		if (i < m_NodePinFlags.Count() && m_NodePinFlags[i] != 0)
		{
			pinnedCount++;
		}

		if (m_Nodes[i].m_IsPending)
		{
			pendingCount++;
		}

		if (m_Nodes[i].m_IsFailed)
		{
			failedCount++;
		}
	}

	Msg("Terrain nodes %u\n", uint32(m_Nodes.Count()));
	Msg(
		"Terrain pool %u resident %u pinned %u\n",
		m_PoolSize,
		residentCount,
		pinnedCount);
	Msg(
		"Terrain pending %u loads %u evictions %u failed %u\n",
		pendingCount,
		m_LoadsCompleted,
		m_Evictions,
		failedCount);
	Msg(
		"Terrain metadata %llu bytes\n",
		static_cast<unsigned long long>(m_MetadataBytes));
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
	const int32 poolValue = s_rTerrainNodePool.GetInt();
	m_PoolSize = poolValue < 1 ? 1 : uint32(poolValue);

	if (m_LevelCount == 0)
	{
		Warning("[CTerrainData] Terrain %s has no levels\n", pPath);

		return false;
	}

	const uint32 requestedLod = uint32(s_rTerrainLod.GetInt() < 0
		? 0
		: s_rTerrainLod.GetInt());
	m_MinLevel = requestedLod < m_LevelCount - 1
		? requestedLod
		: m_LevelCount - 1;
	char stem[1024];
	if (!GetRegionStem(pPath, stem, uint32(sizeof(stem))))
	{
		Warning("[CTerrainData] Terrain path too long %s\n", pPath);

		return false;
	}

	m_SourcePaths.AddToTail(CUtils::GetFullPath(CFixedString(pPath)));
	if (!AddNodeRecords(world.m_NodeRecords, 0))
	{
		return false;
	}

	m_MetadataBytes += uint64(CTerrainSerializer::GetWorldPayloadOffset(
		uint32(world.m_Palette.Count()),
		world.m_RegionsPerSide,
		uint32(world.m_NodeRecords.Count())));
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

			const CFixedString fullRegionPath = CUtils::GetFullPath(
				CFixedString(regionPath));
			TerrainRegionData_t region;
			if (!ReadRegionHeader(
					fullRegionPath.c_str(),
					regionX,
					regionZ,
					region))
			{
				return false;
			}

			m_MetadataBytes += uint64(
				CTerrainSerializer::GetRegionPayloadOffset(
					uint32(region.m_NodeRecords.Count())));
			const int32 sourceIndex = m_SourcePaths.Count();
			m_SourcePaths.AddToTail(fullRegionPath);
			if (!AddNodeRecords(region.m_NodeRecords, sourceIndex))
			{
				return false;
			}
		}
	}

	m_NodeSlotIndices.SetCount(m_Nodes.Count());
	m_NodeLastUsedFrames.SetCount(m_Nodes.Count());
	m_NodePinFlags.SetCount(m_Nodes.Count());
	for (int32 i = 0; i < m_Nodes.Count(); i++)
	{
		m_NodeSlotIndices[i] = -1;
		m_NodeLastUsedFrames[i] = 0;
		m_NodePinFlags[i] = 0;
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
			errorNodeIndex < m_Nodes.Count() &&
			m_Nodes[errorNodeIndex].m_SourceIndex >= 0 &&
			m_Nodes[errorNodeIndex].m_SourceIndex <
				m_SourcePaths.Count())
		{
			Warning(
				"[CTerrainData] Duplicate or invalid terrain node in %s\n",
				m_SourcePaths[m_Nodes[errorNodeIndex].m_SourceIndex].
					c_str());
		}
		else
		{
			Warning("[CTerrainData] Terrain %s is missing nodes\n", pPath);
		}

		return false;
	}

	const uint32 rootLevel = m_LevelCount - 1;
	const bool isSingleRegion = world.m_RegionsPerSide == 1;
	uint32 singleRegionMinLevel = rootLevel + 1;
	if (isSingleRegion && s_rTerrainPinnedLevels.GetInt() > 0)
	{
		const uint32 pinnedLevels =
			uint32(s_rTerrainPinnedLevels.GetInt());
		singleRegionMinLevel = pinnedLevels > rootLevel
			? 0
			: rootLevel + 1 - pinnedLevels;
	}

	uint32 pinnedCount = 0;
	for (int32 i = 0; i < m_Nodes.Count(); i++)
	{
		const TerrainRuntimeNode_t& node = m_Nodes[i];
		const bool isFromWorld = node.m_SourceIndex == 0;
		const bool isPinned = node.m_Info.m_Level >= m_MinLevel &&
			(isFromWorld ||
				(isSingleRegion &&
					node.m_Info.m_Level >= singleRegionMinLevel));
		if (isPinned)
		{
			m_NodePinFlags[i] = 1;
			pinnedCount++;
		}
	}

	if (pinnedCount > m_PoolSize)
	{
		Warning(
			"[CTerrainData] Terrain %s needs %u pinned nodes, "
			"over the %u node pool\n",
			pPath,
			pinnedCount,
			m_PoolSize);

		return false;
	}

	if (!CreatePool(m_PoolSize))
	{
		Warning(
			"[CTerrainData] Failed to create node pool for %s\n",
			pPath);
		ReleaseBuffers();

		return false;
	}

	const uint32 worldPayloadStart = CTerrainSerializer::GetWorldPayloadOffset(
		uint32(world.m_Palette.Count()),
		world.m_RegionsPerSide,
		uint32(world.m_NodeRecords.Count()));
	if (!LoadPinnedNodes(world.m_Payload, worldPayloadStart))
	{
		ReleaseBuffers();

		return false;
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

	if (!CreateLevelMaterials())
	{
		Warning("[CTerrainData] Failed to create materials for %s\n", pPath);
		ReleaseBuffers();

		return false;
	}

	s_pActiveTerrainData = this;

	return true;
}

bool CTerrainData::AddNodeRecords(
	const CUtlVector<TerrainNodeRecord_t>& records,
	int32 sourceIndex)
{
	for (int32 i = 0; i < records.Count(); i++)
	{
		TerrainRuntimeNode_t node;
		node.m_Record = records[i];
		node.m_Info.m_MinH = records[i].m_MinH;
		node.m_Info.m_MaxH = records[i].m_MaxH;
		node.m_Info.m_Level = uint32(records[i].m_Level);
		node.m_Info.m_IX = records[i].m_IX;
		node.m_Info.m_IZ = records[i].m_IZ;
		node.m_SourceIndex = sourceIndex;
		m_Nodes.AddToTail(node);
		m_NodeInfos.AddToTail(node.m_Info);
	}

	return true;
}

bool CTerrainData::CreatePool(uint32 poolSize)
{
	m_SlotOwners.SetCount(int32(poolSize));
	for (uint32 i = 0; i < poolSize; i++)
	{
		m_SlotOwners[int32(i)] = -1;
	}

	m_hPoolBuffer = m_pRenderer->CreateVertexBuffer(
		CF_NULL,
		uint64(poolSize) * uint64(GetTerrainSlotBytes()),
		BufferUsage_t::Dynamic);

	return m_hPoolBuffer != 0;
}

bool CTerrainData::LoadPinnedNodes(
	const CUtlVector<uint8>& worldPayload,
	uint32 worldPayloadStart)
{
	for (int32 i = 0; i < m_Nodes.Count(); i++)
	{
		if (m_NodePinFlags[i] == 0)
		{
			continue;
		}

		const TerrainRuntimeNode_t& node = m_Nodes[i];
		const TerrainNodeRecord_t& record = node.m_Record;
		const float32 spacing = float32(
			CTerrainGeometry::GetLevelSampleSpacing(
				uint32(record.m_Level),
				m_SampleSpacing));
		CUtlVector<TerrainVertex_t> vertices;
		bool isBuilt = false;
		if (node.m_SourceIndex == 0)
		{
			if (record.m_HeightsOffset >= worldPayloadStart)
			{
				const uint32 payloadOffset =
					record.m_HeightsOffset - worldPayloadStart;
				if (payloadOffset < uint32(worldPayload.Count()))
				{
					isBuilt = BuildVerticesFromHeightBytes(
						worldPayload.Base() + payloadOffset,
						uint32(worldPayload.Count()) - payloadOffset,
						record.m_MinH,
						record.m_MaxH,
						spacing,
						vertices);
				}
			}
		}
		else
		{
			CUtlVector<uint8> bytes;
			isBuilt = ReadHeightBlock(
					m_SourcePaths[node.m_SourceIndex].c_str(),
					record.m_HeightsOffset,
					record.m_HeightsSize,
					bytes) &&
				BuildVerticesFromHeightBytes(
					bytes.Base(),
					uint32(bytes.Count()),
					record.m_MinH,
					record.m_MaxH,
					spacing,
					vertices);
		}

		if (!isBuilt)
		{
			Warning(
				"[CTerrainData] Failed to load pinned terrain node "
				"from %s\n",
				m_SourcePaths[node.m_SourceIndex].c_str());

			return false;
		}

		if (!UploadNode(i, vertices, false))
		{
			Warning(
				"[CTerrainData] Failed to upload pinned terrain node "
				"from %s\n",
				m_SourcePaths[node.m_SourceIndex].c_str());

			return false;
		}
	}

	return true;
}

int32 CTerrainData::FindFreeSlot() const
{
	for (int32 i = 0; i < m_SlotOwners.Count(); i++)
	{
		if (m_SlotOwners[i] < 0)
		{
			return i;
		}
	}

	return -1;
}

int32 CTerrainData::AssignSlot(int32 nodeIndex)
{
	int32 slot = FindFreeSlot();
	if (slot < 0)
	{
		const int32 victim = CTerrainGeometry::FindLruVictim(
			m_NodeSlotIndices,
			m_NodeLastUsedFrames,
			m_NodePinFlags,
			m_FrameCounter,
			m_pRenderer->GetMaxFrameLatency() + 1);
		if (victim < 0)
		{
			return -1;
		}

		slot = m_NodeSlotIndices[victim];
		m_NodeSlotIndices[victim] = -1;
		m_Evictions++;
	}

	m_SlotOwners[slot] = nodeIndex;
	m_NodeSlotIndices[nodeIndex] = slot;

	return slot;
}

bool CTerrainData::UploadNode(
	int32 nodeIndex,
	const CUtlVector<TerrainVertex_t>& vertices,
	bool shouldEvict)
{
	int32 slot = FindFreeSlot();
	if (slot < 0 && shouldEvict)
	{
		slot = AssignSlot(nodeIndex);
	}

	if (slot < 0)
	{
		return false;
	}

	m_pRenderer->UpdateBuffer(
		m_hPoolBuffer,
		vertices.Base(),
		uint64(GetTerrainSlotBytes()),
		uint64(slot) * uint64(GetTerrainSlotBytes()));
	m_SlotOwners[slot] = nodeIndex;
	m_NodeSlotIndices[nodeIndex] = slot;
	m_NodeLastUsedFrames[nodeIndex] = m_FrameCounter;

	return true;
}

void CTerrainData::ProcessCompletions()
{
	PROFILE_SCOPE("Terrain Stream");

	CUtlVector<TerrainNodeLoadJob_t*> jobs;
	m_LoadQueue.CollectCompletions(
		jobs,
		s_rTerrainUploadsPerFrame.GetInt());
	for (int32 i = 0; i < jobs.Count(); i++)
	{
		TerrainNodeLoadJob_t* pJob = jobs[i];
		if (pJob->m_Generation == m_Generation &&
			pJob->m_NodeIndex >= 0 &&
			pJob->m_NodeIndex < m_Nodes.Count())
		{
			m_Nodes[pJob->m_NodeIndex].m_IsPending = false;
			if (!pJob->m_IsLoaded)
			{
				m_Nodes[pJob->m_NodeIndex].m_IsFailed = true;
				bool hasWarned = false;
				for (int32 w = 0; w < m_WarnedFailedFiles.Count(); w++)
				{
					if (m_WarnedFailedFiles[w] == pJob->m_Path)
					{
						hasWarned = true;

						break;
					}
				}

				if (!hasWarned)
				{
					Warning(
						"[CTerrainData] Failed to load terrain node "
						"from %s\n",
						pJob->m_Path.c_str());
					m_WarnedFailedFiles.AddToTail(pJob->m_Path);
				}
			}
			else if (m_NodeSlotIndices[pJob->m_NodeIndex] < 0 &&
				UploadNode(pJob->m_NodeIndex, pJob->m_Vertices, true))
			{
				m_LoadsCompleted++;
			}
		}

		CAsyncLoadQueue<TerrainNodeLoadJob_t>::DeleteJob(pJob);
	}
}

void CTerrainData::PushRequests()
{
	PROFILE_SCOPE("Terrain Stream");

	if (m_Requests.Count() == 0)
	{
		return;
	}

	if (!m_LoadQueue.Start(
			"TerrainLoader",
			ThreadPriority_t::Low,
			128 * 1024,
			LoadTerrainNodeJob))
	{
		return;
	}

	for (int32 i = 0; i < m_Requests.Count(); i++)
	{
		const int32 nodeIndex = m_Requests[i].m_NodeIndex;
		if (nodeIndex < 0 || nodeIndex >= m_Nodes.Count())
		{
			continue;
		}

		TerrainRuntimeNode_t& node = m_Nodes[nodeIndex];
		if (node.m_IsPending || node.m_IsFailed ||
			m_NodeSlotIndices[nodeIndex] >= 0 ||
			node.m_Info.m_Level < m_MinLevel)
		{
			continue;
		}

		TerrainNodeLoadJob_t* pJob = m_LoadQueue.CreateJob();
		if (!pJob)
		{
			break;
		}

		const TerrainNodeRecord_t& record = node.m_Record;
		pJob->m_Path =
			m_SourcePaths[node.m_SourceIndex];
		pJob->m_Offset = record.m_HeightsOffset;
		pJob->m_Size = record.m_HeightsSize;
		pJob->m_NodeIndex = nodeIndex;
		pJob->m_Generation = m_Generation;
		pJob->m_Level = node.m_Info.m_Level;
		pJob->m_MinH = record.m_MinH;
		pJob->m_MaxH = record.m_MaxH;
		pJob->m_Spacing = float32(
			CTerrainGeometry::GetLevelSampleSpacing(
				node.m_Info.m_Level,
				m_SampleSpacing));
		if (!m_LoadQueue.Push(pJob))
		{
			CAsyncLoadQueue<TerrainNodeLoadJob_t>::DeleteJob(pJob);

			break;
		}

		node.m_IsPending = true;
	}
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
	StopLoadQueue();
	if (s_pActiveTerrainData == this)
	{
		s_pActiveTerrainData = CF_NULL;
	}

	if (!m_pRenderer)
	{
		return;
	}

	if (m_hIndexBuffer)
	{
		m_pRenderer->DestroyBuffer(m_hIndexBuffer);
		m_hIndexBuffer = 0;
	}

	if (m_hPoolBuffer)
	{
		m_pRenderer->DestroyBuffer(m_hPoolBuffer);
		m_hPoolBuffer = 0;
	}
}

void CTerrainData::StopLoadQueue()
{
	CUtlVector<TerrainNodeLoadJob_t*> completedJobs;
	CUtlVector<TerrainNodeLoadJob_t*> queuedJobs;
	m_LoadQueue.StopAndCollect(completedJobs, queuedJobs);
	for (int32 i = 0; i < completedJobs.Count(); i++)
	{
		CAsyncLoadQueue<TerrainNodeLoadJob_t>::DeleteJob(
			completedJobs[i]);
	}

	for (int32 i = 0; i < queuedJobs.Count(); i++)
	{
		CAsyncLoadQueue<TerrainNodeLoadJob_t>::DeleteJob(queuedJobs[i]);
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
	return s_rTerrainShadows.GetBool();
}

bool CTerrainNodeRenderable::IsPointShadowCaster() const
{
	return false;
}

void CTerrainNodeRenderable::Draw(IRenderer& renderer) const
{
	if (!m_pData || m_NodeIndex < 0 ||
		m_NodeIndex >= m_pData->m_Nodes.Count() ||
		m_NodeIndex >= m_pData->m_NodeSlotIndices.Count())
	{
		return;
	}

	const int32 slot = m_pData->m_NodeSlotIndices[m_NodeIndex];
	if (slot < 0 || slot >= int32(m_pData->m_PoolSize) ||
		!m_pData->m_hPoolBuffer || !m_pData->m_hIndexBuffer)
	{
		return;
	}

	renderer.SetVertexBuffer(
		m_pData->m_hPoolBuffer,
		0,
		uint32(sizeof(TerrainVertex_t)),
		uint32(uint64(slot) * uint64(GetTerrainSlotBytes())),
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