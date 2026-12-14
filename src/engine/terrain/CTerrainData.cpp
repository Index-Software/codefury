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
#include "renderer/material/MaterialCache.h"
#include "renderer/model/Model.h"
#include "renderer/shader/ShaderTypes.h"
#include "renderer/texture/TextureCache.h"
#include "renderer/texture/TextureData.h"
#include "renderer/texture/TextureSerializer.h"
#include "utils/AssetDatabase.h"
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

static CConfigVar s_rTerrainHeightCache(
	"r_terrainHeightCache",
	CApplication::GetPlatform() == Platform_t::PS3 ? 64 : 256,
	ConfigVarArchive,
	0,
	1048576,
	"Terrain exact height cache size");

static CConfigVar s_rTerrainWeightsPool(
	"r_terrainWeightsPool",
	CApplication::GetPlatform() == Platform_t::PS3 ? 128 : 256,
	ConfigVarArchive,
	0,
	1048576,
	"Terrain weights texture pool size");

static CConfigVar s_rTerrainBaseColorPool(
	"r_terrainBaseColorPool",
	CApplication::GetPlatform() == Platform_t::PS3 ? 128 : 256,
	ConfigVarArchive,
	0,
	1048576,
	"Terrain base color texture pool size");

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

static bool DecodeHeightBytes(
	const uint8* pBytes,
	uint32 byteCount,
	CUtlVector<uint16>& outHeights)
{
	const uint32 sampleCount = s_TerrainNodeSamples * s_TerrainNodeSamples;
	if (!pBytes || byteCount < sampleCount * 2)
	{
		return false;
	}

	outHeights.SetCount(int32(sampleCount));
	for (uint32 sample = 0; sample < sampleCount; sample++)
	{
		uint32 quantized = uint32(CTerrainGeometry::DecodeHeightSample(
			pBytes,
			sample * 2));
		if (quantized > 65534)
		{
			quantized = 65534;
		}

		outHeights[int32(sample)] = uint16(quantized);
	}

	return true;
}

static bool BuildVerticesFromHeightBytes(
	const uint8* pBytes,
	uint32 byteCount,
	float32 minHeight,
	float32 maxHeight,
	float32 spacing,
	CUtlVector<TerrainVertex_t>& outVertices,
	CUtlVector<uint16>& outHeights)
{
	const uint32 sampleCount = s_TerrainNodeSamples * s_TerrainNodeSamples;
	if (!DecodeHeightBytes(pBytes, byteCount, outHeights))
	{
		return false;
	}

	CUtlVector<float32> heights35;
	heights35.SetCount(int32(sampleCount));
	for (uint32 sample = 0; sample < sampleCount; sample++)
	{
		heights35[int32(sample)] =
			float32(outHeights[int32(sample)]) / 65534.0f;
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

static bool ParseTextureBlock(
	const uint8* pBytes,
	uint32 byteCount,
	TextureFileFormat_t::Enum expectedFormat,
	uint32 expectedSize,
	uint32 expectedMipCount,
	bool expectSRGB,
	CUtlVector<uint8>& outPayload)
{
	if (!pBytes || byteCount == 0)
	{
		return false;
	}

	CUtlVector<uint8> bytes;
	bytes.SetCount(int32(byteCount));
	memcpy(bytes.Base(), pBytes, byteCount);
	TextureData_t data;
	if (!CTextureSerializer::Deserialize(bytes, data) ||
		data.m_Format != uint8(expectedFormat) ||
		data.m_Kind != uint8(TextureFileKind_t::Texture2D) ||
		data.m_Width != expectedSize ||
		data.m_Height != expectedSize ||
		data.m_MipCount != uint8(expectedMipCount) ||
		((data.m_Flags & uint8(TextureFileFlags_t::SRGB)) != 0) !=
			expectSRGB)
	{
		return false;
	}

	outPayload = data.m_Payload;

	return true;
}

static bool LoadTextureBlock(
	const char* pPath,
	uint32 offset,
	uint32 size,
	TextureFileFormat_t::Enum expectedFormat,
	uint32 expectedSize,
	uint32 expectedMipCount,
	bool expectSRGB,
	CUtlVector<uint8>& outPayload)
{
	CUtlVector<uint8> bytes;
	return ReadHeightBlock(pPath, offset, size, bytes) &&
		ParseTextureBlock(
			bytes.Base(),
			uint32(bytes.Count()),
			expectedFormat,
			expectedSize,
			expectedMipCount,
			expectSRGB,
			outPayload);
}

static void LoadTerrainNodeJob(TerrainNodeLoadJob_t* pJob)
{
	pJob->m_AreVerticesLoaded = !pJob->m_LoadVertices;
	pJob->m_AreWeightsLoaded = !pJob->m_LoadWeights;
	pJob->m_AreBaseColorLoaded = !pJob->m_LoadBaseColor;
	if (pJob->m_LoadVertices)
	{
		CUtlVector<uint8> bytes;
		CUtlVector<uint16> cpuHeights;
		pJob->m_AreVerticesLoaded = ReadHeightBlock(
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
				pJob->m_Vertices,
				cpuHeights);
		if (pJob->m_AreVerticesLoaded)
		{
			pJob->m_CpuHeights = cpuHeights;
		}
	}

	if (pJob->m_LoadWeights)
	{
		pJob->m_AreWeightsLoaded = pJob->m_WeightsSize > 0 &&
			LoadTextureBlock(
				pJob->m_Path.c_str(),
				pJob->m_WeightsOffset,
				pJob->m_WeightsSize,
				TextureFileFormat_t::ARGB8,
				pJob->m_ExpectedWeightsSize,
				s_TerrainWeightsMipCount,
				false,
				pJob->m_WeightsPayload);
	}

	if (pJob->m_LoadBaseColor)
	{
		pJob->m_AreBaseColorLoaded = pJob->m_BaseColorSize > 0 &&
			LoadTextureBlock(
				pJob->m_Path.c_str(),
				pJob->m_BaseColorOffset,
				pJob->m_BaseColorSize,
				TextureFileFormat_t::BC1,
				pJob->m_ExpectedBaseColorSize,
				CTextureLayout::GetFullMipCount(
					pJob->m_ExpectedBaseColorSize,
					pJob->m_ExpectedBaseColorSize),
				true,
				pJob->m_BaseColorPayload);
	}

	pJob->m_IsLoaded = pJob->m_AreVerticesLoaded &&
		pJob->m_AreWeightsLoaded &&
		pJob->m_AreBaseColorLoaded;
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
	m_TerrainOrigin(0.0, 0.0, 0.0),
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
	m_HeightCacheCapacity(0),
	m_HeightCacheTick(0),
	m_MetadataBytes(0),
	m_RenderableCursor(0),
	m_HasRefreshedMaterials(false),
	m_LastShowLod(false),
	m_HasWarnedLodRangeClamp(false),
	m_hWhiteTexture(0),
	m_hFlatNormalTexture(0),
	m_hTerrainNodeBuffer(0),
	m_hTerrainNodeLayout(0),
	m_MaterialLevels(0),
	m_BaseColorMinLevel(0xFF),
	m_WeightsTextureSize(0),
	m_BaseColorTextureSize(0),
	m_WeightsPoolSize(0),
	m_BaseColorPoolSize(0),
	m_WeightsLoads(0),
	m_BaseColorLoads(0),
	m_WeightsEvictions(0),
	m_BaseColorEvictions(0),
	m_DetailFadeStart(0.0f),
	m_DetailFadeEnd(0.0f),
	m_DetailBlendMode(uint8(TerrainDetailBlend_t::Replace))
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

CMaterial* CTerrainData::GetNearLevelMaterial(uint32 level) const
{
	return m_NearMaterials.Get(int32(level));
}

static bool IsQueryPointInWorld(
	float64 localX,
	float64 localZ,
	uint32 nodesPerSide,
	float64 sampleSpacing)
{
	if (!(localX >= 0.0) || !(localZ >= 0.0))
	{
		return false;
	}

	const float64 worldSize = float64(nodesPerSide) *
		CTerrainGeometry::GetNodeExtent(0, sampleSpacing);

	return localX <= worldSize && localZ <= worldSize;
}

static void GetQueryGridPosition(
	float64 localX,
	float64 localZ,
	uint32 level,
	float64 sampleSpacing,
	uint32 ix,
	uint32 iz,
	float64& outGridX,
	float64& outGridZ)
{
	const float64 extent = CTerrainGeometry::GetNodeExtent(
		level,
		sampleSpacing);
	const float64 levelSpacing = CTerrainGeometry::GetLevelSampleSpacing(
		level,
		sampleSpacing);
	outGridX = (localX - float64(ix) * extent) / levelSpacing;
	outGridZ = (localZ - float64(iz) * extent) / levelSpacing;
	if (outGridX < 0.0)
	{
		outGridX = 0.0;
	}

	if (outGridX > float64(s_TerrainNodeQuads))
	{
		outGridX = float64(s_TerrainNodeQuads);
	}

	if (outGridZ < 0.0)
	{
		outGridZ = 0.0;
	}

	if (outGridZ > float64(s_TerrainNodeQuads))
	{
		outGridZ = float64(s_TerrainNodeQuads);
	}
}

bool CTerrainData::GetHeight(
	float64 worldX,
	float64 worldZ,
	float64& outHeight) const
{
	const uint16* pHeights = CF_NULL;
	int32 nodeIndex = -1;
	float64 gridX = 0.0;
	float64 gridZ = 0.0;
	if (!GetResidentQueryBlock(
			worldX - m_TerrainOrigin.m_X,
			worldZ - m_TerrainOrigin.m_Z,
			pHeights,
			nodeIndex,
			gridX,
			gridZ))
	{
		return false;
	}

	const TerrainNodeInfo_t& info = m_Nodes[nodeIndex].m_Info;
	if (!CTerrainGeometry::SampleNodeHeight(
			pHeights,
			info.m_MinH,
			info.m_MaxH,
			gridX,
			gridZ,
			outHeight))
	{
		return false;
	}

	outHeight += m_TerrainOrigin.m_Y;

	return true;
}

bool CTerrainData::GetNormal(
	float64 worldX,
	float64 worldZ,
	CVector3& outNormal) const
{
	const uint16* pHeights = CF_NULL;
	int32 nodeIndex = -1;
	float64 gridX = 0.0;
	float64 gridZ = 0.0;
	if (!GetResidentQueryBlock(
			worldX - m_TerrainOrigin.m_X,
			worldZ - m_TerrainOrigin.m_Z,
			pHeights,
			nodeIndex,
			gridX,
			gridZ))
	{
		return false;
	}

	const TerrainNodeInfo_t& info = m_Nodes[nodeIndex].m_Info;

	return CTerrainGeometry::SampleNodeNormal(
		pHeights,
		info.m_MinH,
		info.m_MaxH,
		CTerrainGeometry::GetLevelSampleSpacing(
			info.m_Level,
			m_SampleSpacing),
		gridX,
		gridZ,
		outNormal);
}

// Exact queries may read from disk synchronously on a cache miss
bool CTerrainData::GetHeightExact(
	float64 worldX,
	float64 worldZ,
	float64& outHeight)
{
	CUtlVector<uint16> scratch;
	const uint16* pHeights = CF_NULL;
	int32 nodeIndex = -1;
	float64 gridX = 0.0;
	float64 gridZ = 0.0;
	if (!GetExactQueryBlock(
			worldX - m_TerrainOrigin.m_X,
			worldZ - m_TerrainOrigin.m_Z,
			pHeights,
			nodeIndex,
			gridX,
			gridZ,
			scratch))
	{
		return false;
	}

	const TerrainNodeInfo_t& info = m_Nodes[nodeIndex].m_Info;
	if (!CTerrainGeometry::SampleNodeHeight(
			pHeights,
			info.m_MinH,
			info.m_MaxH,
			gridX,
			gridZ,
			outHeight))
	{
		return false;
	}

	outHeight += m_TerrainOrigin.m_Y;

	return true;
}

bool CTerrainData::GetNormalExact(
	float64 worldX,
	float64 worldZ,
	CVector3& outNormal)
{
	CUtlVector<uint16> scratch;
	const uint16* pHeights = CF_NULL;
	int32 nodeIndex = -1;
	float64 gridX = 0.0;
	float64 gridZ = 0.0;
	if (!GetExactQueryBlock(
			worldX - m_TerrainOrigin.m_X,
			worldZ - m_TerrainOrigin.m_Z,
			pHeights,
			nodeIndex,
			gridX,
			gridZ,
			scratch))
	{
		return false;
	}

	const TerrainNodeInfo_t& info = m_Nodes[nodeIndex].m_Info;

	return CTerrainGeometry::SampleNodeNormal(
		pHeights,
		info.m_MinH,
		info.m_MaxH,
		CTerrainGeometry::GetLevelSampleSpacing(
			info.m_Level,
			m_SampleSpacing),
		gridX,
		gridZ,
		outNormal);
}

bool CTerrainData::GetResidentQueryBlock(
	float64 localX,
	float64 localZ,
	const uint16*& outHeights,
	int32& outNodeIndex,
	float64& outGridX,
	float64& outGridZ) const
{
	outHeights = CF_NULL;
	outNodeIndex = -1;
	outGridX = 0.0;
	outGridZ = 0.0;
	if (m_LevelCount == 0 ||
		m_NodesPerSide == 0 ||
		!(m_SampleSpacing > 0.0) ||
		!IsQueryPointInWorld(
			localX,
			localZ,
			m_NodesPerSide,
			m_SampleSpacing))
	{
		return false;
	}

	const uint32 heightSampleCount =
		s_TerrainNodeSamples * s_TerrainNodeSamples;
	for (uint32 level = m_MinLevel; level < m_LevelCount; level++)
	{
		uint32 ix = 0;
		uint32 iz = 0;
		if (!CTerrainGeometry::LocateNode(
				localX,
				localZ,
				level,
				m_SampleSpacing,
				m_NodesPerSide,
				ix,
				iz))
		{
			continue;
		}

		int32 nodeIndex = -1;
		if (!CTerrainGeometry::FindNode(
				m_NodeGrid,
				m_LevelOffsets,
				m_NodesPerSide,
				level,
				ix,
				iz,
				nodeIndex))
		{
			continue;
		}

		if (nodeIndex < 0 || nodeIndex >= m_NodeSlotIndices.Count())
		{
			continue;
		}

		const int32 slot = m_NodeSlotIndices[nodeIndex];
		if (slot < 0 ||
			slot >= m_SlotOwners.Count() ||
			m_SlotOwners[slot] != nodeIndex)
		{
			continue;
		}

		const uint32 base = uint32(slot) * heightSampleCount;
		if (base + heightSampleCount >
			uint32(m_CpuHeights.Count()))
		{
			continue;
		}

		outHeights = m_CpuHeights.Base() + int32(base);
		outNodeIndex = nodeIndex;
		GetQueryGridPosition(
			localX,
			localZ,
			level,
			m_SampleSpacing,
			ix,
			iz,
			outGridX,
			outGridZ);

		return true;
	}

	return false;
}

bool CTerrainData::GetExactQueryBlock(
	float64 localX,
	float64 localZ,
	const uint16*& outHeights,
	int32& outNodeIndex,
	float64& outGridX,
	float64& outGridZ,
	CUtlVector<uint16>& outScratch)
{
	outHeights = CF_NULL;
	outNodeIndex = -1;
	outGridX = 0.0;
	outGridZ = 0.0;
	if (m_LevelCount == 0 ||
		m_NodesPerSide == 0 ||
		!(m_SampleSpacing > 0.0) ||
		!IsQueryPointInWorld(
			localX,
			localZ,
			m_NodesPerSide,
			m_SampleSpacing))
	{
		return false;
	}

	uint32 ix = 0;
	uint32 iz = 0;
	if (!CTerrainGeometry::LocateNode(
			localX,
			localZ,
			0,
			m_SampleSpacing,
			m_NodesPerSide,
			ix,
			iz))
	{
		return false;
	}

	int32 nodeIndex = -1;
	if (!CTerrainGeometry::FindNode(
			m_NodeGrid,
			m_LevelOffsets,
			m_NodesPerSide,
			0,
			ix,
			iz,
			nodeIndex))
	{
		return false;
	}

	const uint16* pHeights = CF_NULL;
	if (!AcquireExactHeights(nodeIndex, pHeights, outScratch))
	{
		return false;
	}

	outHeights = pHeights;
	outNodeIndex = nodeIndex;
	GetQueryGridPosition(
		localX,
		localZ,
		0,
		m_SampleSpacing,
		ix,
		iz,
		outGridX,
		outGridZ);

	return true;
}

int32 CTerrainData::FindHeightCacheEntry(int32 nodeIndex) const
{
	for (int32 i = 0; i < m_HeightCacheNodeIndices.Count(); i++)
	{
		if (m_HeightCacheNodeIndices[i] == nodeIndex)
		{
			return i;
		}
	}

	return -1;
}

int32 CTerrainData::GetHeightCacheVictim() const
{
	int32 victim = -1;
	uint32 victimTick = 0;
	for (int32 i = 0; i < m_HeightCacheNodeIndices.Count(); i++)
	{
		if (m_HeightCacheNodeIndices[i] < 0)
		{
			return i;
		}

		if (victim < 0 ||
			m_HeightCacheLastUsed[i] < victimTick)
		{
			victim = i;
			victimTick = m_HeightCacheLastUsed[i];
		}
	}

	return victim;
}

void CTerrainData::TouchHeightCacheEntry(int32 entryIndex)
{
	m_HeightCacheTick++;
	if (m_HeightCacheTick == 0xFFFFFFFF)
	{
		for (int32 i = 0; i < m_HeightCacheLastUsed.Count(); i++)
		{
			m_HeightCacheLastUsed[i] = 0;
		}

		m_HeightCacheTick = 1;
	}

	if (entryIndex >= 0 &&
		entryIndex < m_HeightCacheLastUsed.Count())
	{
		m_HeightCacheLastUsed[entryIndex] = m_HeightCacheTick;
	}
}

bool CTerrainData::AcquireExactHeights(
	int32 nodeIndex,
	const uint16*& outHeights,
	CUtlVector<uint16>& outScratch)
{
	outHeights = CF_NULL;
	if (nodeIndex < 0 || nodeIndex >= m_Nodes.Count())
	{
		return false;
	}

	int32 entryIndex = FindHeightCacheEntry(nodeIndex);
	if (entryIndex >= 0)
	{
		const uint32 heightSampleCount =
			s_TerrainNodeSamples * s_TerrainNodeSamples;
		const uint32 base = uint32(entryIndex) * heightSampleCount;
		if (base + heightSampleCount >
			uint32(m_HeightCacheHeights.Count()))
		{
			return false;
		}

		TouchHeightCacheEntry(entryIndex);
		outHeights = m_HeightCacheHeights.Base() + int32(base);

		return outHeights != CF_NULL;
	}

	const uint32 heightSampleCount =
		s_TerrainNodeSamples * s_TerrainNodeSamples;
	const uint16* pSource = CF_NULL;
	int32 slot = -1;
	if (nodeIndex < m_NodeSlotIndices.Count())
	{
		slot = m_NodeSlotIndices[nodeIndex];
	}

	if (slot >= 0 &&
		slot < m_SlotOwners.Count() &&
		m_SlotOwners[slot] == nodeIndex)
	{
		const uint32 base = uint32(slot) * heightSampleCount;
		if (base + heightSampleCount <= uint32(m_CpuHeights.Count()))
		{
			pSource = m_CpuHeights.Base() + int32(base);
		}
	}

	if (!pSource)
	{
		const TerrainRuntimeNode_t& node = m_Nodes[nodeIndex];
		if (node.m_SourceIndex < 0 ||
			node.m_SourceIndex >= m_SourcePaths.Count())
		{
			return false;
		}

		const TerrainNodeRecord_t& record = node.m_Record;
		if (record.m_HeightsSize < heightSampleCount * 2)
		{
			return false;
		}

		CUtlVector<uint8> bytes;
		const CFixedString& path = m_SourcePaths[node.m_SourceIndex];
		if (!ReadHeightBlock(
				path.c_str(),
				record.m_HeightsOffset,
				record.m_HeightsSize,
				bytes))
		{
			WarnLoadFailed(path);

			return false;
		}

		if (!DecodeHeightBytes(
				bytes.Base(),
				uint32(bytes.Count()),
				outScratch))
		{
			WarnLoadFailed(path);

			return false;
		}

		pSource = outScratch.Base();
	}

	if (!pSource)
	{
		return false;
	}

	if (m_HeightCacheCapacity == 0 ||
		m_HeightCacheNodeIndices.Count() == 0)
	{
		outHeights = pSource;

		return true;
	}

	entryIndex = GetHeightCacheVictim();
	if (entryIndex < 0)
	{
		outHeights = pSource;

		return true;
	}

	const uint32 base = uint32(entryIndex) * heightSampleCount;
	if (base + heightSampleCount >
		uint32(m_HeightCacheHeights.Count()))
	{
		outHeights = pSource;

		return true;
	}

	memcpy(
		m_HeightCacheHeights.Base() + int32(base),
		pSource,
		size_t(heightSampleCount) * sizeof(uint16));
	m_HeightCacheNodeIndices[entryIndex] = nodeIndex;
	TouchHeightCacheEntry(entryIndex);
	outHeights = m_HeightCacheHeights.Base() + int32(base);

	return true;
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

		if (nodeIndex >= 0 &&
			nodeIndex < m_NodeWeightsSlots.Count() &&
			m_NodeWeightsSlots[nodeIndex] >= 0)
		{
			m_NodeWeightsLastUsed[nodeIndex] = m_FrameCounter;
		}

		const int32 tileNodeIndex = FindResidentBaseColorTile(nodeIndex);
		if (tileNodeIndex >= 0)
		{
			m_NodeBaseColorLastUsed[tileNodeIndex] = m_FrameCounter;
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
	uint32 weightsResidentCount = 0;
	uint32 baseColorResidentCount = 0;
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

		if (i < m_NodeWeightsSlots.Count() &&
			m_NodeWeightsSlots[i] >= 0)
		{
			weightsResidentCount++;
		}

		if (i < m_NodeBaseColorSlots.Count() &&
			m_NodeBaseColorSlots[i] >= 0)
		{
			baseColorResidentCount++;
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
		"Terrain weights pool %u resident %u loads %u evictions %u\n",
		m_WeightsPoolSize,
		weightsResidentCount,
		m_WeightsLoads,
		m_WeightsEvictions);
	Msg(
		"Terrain base color pool %u resident %u loads %u evictions %u\n",
		m_BaseColorPoolSize,
		baseColorResidentCount,
		m_BaseColorLoads,
		m_BaseColorEvictions);
	Msg(
		"Terrain metadata %llu bytes\n",
		static_cast<unsigned long long>(m_MetadataBytes));
	uint32 heightCacheResidentCount = 0;
	for (int32 i = 0; i < m_HeightCacheNodeIndices.Count(); i++)
	{
		if (m_HeightCacheNodeIndices[i] >= 0)
		{
			heightCacheResidentCount++;
		}
	}

	Msg(
		"Terrain height cache %u/%u cpu heights %llu bytes\n",
		heightCacheResidentCount,
		m_HeightCacheCapacity,
		static_cast<unsigned long long>(
			uint64(m_CpuHeights.Count()) * sizeof(uint16)));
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

	const int32 heightCacheValue = s_rTerrainHeightCache.GetInt();
	m_HeightCacheCapacity = heightCacheValue < 0
		? 0
		: uint32(heightCacheValue);
	if (m_HeightCacheCapacity > 0)
	{
		const uint32 heightSampleCount =
			s_TerrainNodeSamples * s_TerrainNodeSamples;
		m_HeightCacheNodeIndices.SetCount(int32(m_HeightCacheCapacity));
		m_HeightCacheLastUsed.SetCount(int32(m_HeightCacheCapacity));
		m_HeightCacheHeights.SetCount(
			int32(m_HeightCacheCapacity * heightSampleCount));
		for (uint32 entryIndex = 0; entryIndex < m_HeightCacheCapacity; entryIndex++)
		{
			m_HeightCacheNodeIndices[int32(entryIndex)] = -1;
			m_HeightCacheLastUsed[int32(entryIndex)] = 0;
		}

		if (m_HeightCacheHeights.Count() > 0)
		{
			memset(
				m_HeightCacheHeights.Base(),
				0,
				size_t(m_HeightCacheHeights.Count()) * sizeof(uint16));
		}
	}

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
	m_MaterialLevels = uint32(world.m_MaterialLevels) < m_LevelCount
		? uint32(world.m_MaterialLevels)
		: m_LevelCount;
	m_BaseColorMinLevel = uint32(world.m_BaseColorMinLevel);
	m_WeightsTextureSize = uint32(1) << uint32(world.m_WeightsSizeLog2);
	m_BaseColorTextureSize =
		uint32(1) << uint32(world.m_BaseColorTileSizeLog2);
	m_Palette = world.m_Palette;
	m_DetailBlendMode = world.m_DetailBlend;
	const int32 weightsPoolValue = s_rTerrainWeightsPool.GetInt();
	m_WeightsPoolSize = weightsPoolValue < 0
		? 0
		: uint32(weightsPoolValue);
	const int32 baseColorPoolValue = s_rTerrainBaseColorPool.GetInt();
	m_BaseColorPoolSize = baseColorPoolValue < 0
		? 0
		: uint32(baseColorPoolValue);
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
		uint32(world.m_NodeRecords.Count()),
		world.m_Version));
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

	m_NodeWeightsSlots.SetCount(m_Nodes.Count());
	m_NodeWeightsLastUsed.SetCount(m_Nodes.Count());
	m_NodeWeightsPinFlags.SetCount(m_Nodes.Count());
	m_NodeBaseColorSlots.SetCount(m_Nodes.Count());
	m_NodeBaseColorLastUsed.SetCount(m_Nodes.Count());
	for (int32 i = 0; i < m_Nodes.Count(); i++)
	{
		m_NodeWeightsSlots[i] = -1;
		m_NodeWeightsLastUsed[i] = 0;
		m_NodeWeightsPinFlags[i] = 0;
		m_NodeBaseColorSlots[i] = -1;
		m_NodeBaseColorLastUsed[i] = 0;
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

	if (m_BaseColorMinLevel != 0xFF)
	{
		uint32 pinnedBaseColorCount = 0;
		for (int32 i = 0; i < m_Nodes.Count(); i++)
		{
			if (m_NodePinFlags[i] != 0 &&
				m_Nodes[i].m_Record.m_BaseColorSize > 0)
			{
				pinnedBaseColorCount++;
			}
		}

		if (pinnedBaseColorCount > m_BaseColorPoolSize)
		{
			Warning(
				"[CTerrainData] Terrain %s needs %u pinned base color "
				"tiles, over the %u base color pool\n",
				pPath,
				pinnedBaseColorCount,
				m_BaseColorPoolSize);

			return false;
		}
	}

	if (!CreatePool(m_PoolSize))
	{
		Warning(
			"[CTerrainData] Failed to create node pool for %s\n",
			pPath);
		ReleaseBuffers();

		return false;
	}

	if (!CreateTexturePools())
	{
		Warning(
			"[CTerrainData] Failed to create texture pools for %s\n",
			pPath);
		ReleaseBuffers();

		return false;
	}

	ResolvePaletteMaterials();

	const uint32 worldPayloadStart = CTerrainSerializer::GetWorldPayloadOffset(
		uint32(world.m_Palette.Count()),
		world.m_RegionsPerSide,
		uint32(world.m_NodeRecords.Count()),
		world.m_Version);
	if (!LoadPinnedNodes(world.m_Payload, worldPayloadStart))
	{
		ReleaseBuffers();

		return false;
	}

	if (!LoadPinnedBaseColorTiles(world.m_Payload, worldPayloadStart))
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
	m_CpuHeights.SetCount(int32(
		poolSize * s_TerrainNodeSamples * s_TerrainNodeSamples));
	if (m_CpuHeights.Count() > 0)
	{
		memset(
			m_CpuHeights.Base(),
			0,
			size_t(m_CpuHeights.Count()) * sizeof(uint16));
	}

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

bool CTerrainData::CreateTexturePools()
{
	const bool hasWeights = m_MaterialLevels > 0 && !m_Palette.IsEmpty();
	if (hasWeights && m_WeightsPoolSize > 0 &&
		!CreatePoolTextures(
			m_WeightsPoolSize,
			TextureFormat_t::ARGB8,
			m_WeightsTextureSize,
			s_TerrainWeightsMipCount,
			m_WeightsPoolTextures))
	{
		return false;
	}

	if (hasWeights && m_WeightsPoolSize > 0)
	{
		m_WeightsSlotOwners.SetCount(int32(m_WeightsPoolSize));
		for (uint32 i = 0; i < m_WeightsPoolSize; i++)
		{
			m_WeightsSlotOwners[int32(i)] = -1;
		}
	}

	if (m_BaseColorMinLevel != 0xFF && m_BaseColorPoolSize > 0 &&
		!CreatePoolTextures(
			m_BaseColorPoolSize,
			TextureFormat_t::SBC1,
			m_BaseColorTextureSize,
			CTextureLayout::GetFullMipCount(
				m_BaseColorTextureSize,
				m_BaseColorTextureSize),
			m_BaseColorPoolTextures))
	{
		return false;
	}

	if (m_BaseColorMinLevel != 0xFF && m_BaseColorPoolSize > 0)
	{
		m_BaseColorSlotOwners.SetCount(int32(m_BaseColorPoolSize));
		for (uint32 i = 0; i < m_BaseColorPoolSize; i++)
		{
			m_BaseColorSlotOwners[int32(i)] = -1;
		}
	}

	const uint32 whitePixel = 0xFFFFFFFF;
	m_hWhiteTexture = m_pRenderer->CreateTexture2D(
		1,
		1,
		TextureFormat_t::RGBA8,
		&whitePixel,
		false);
	if (!m_hWhiteTexture)
	{
		Warning("[CTerrainData] Failed to create white texture\n");

		return false;
	}

	static const uint8 flatNormalPixel[4] = { 128, 128, 255, 128 };
	m_hFlatNormalTexture = m_pRenderer->CreateTexture2D(
		1,
		1,
		TextureFormat_t::RGBA8,
		flatNormalPixel,
		false);
	if (!m_hFlatNormalTexture)
	{
		Warning("[CTerrainData] Failed to create flat normal texture\n");

		return false;
	}

	return CreateTerrainNodeBuffer();
}

bool CTerrainData::CreatePoolTextures(
	uint32 poolSize,
	TextureFormat_t::Enum format,
	uint32 textureSize,
	uint32 mipCount,
	CUtlVector<TextureHandle>& outTextures)
{
	TextureDesc_t desc;
	desc.m_Kind = TextureKind_t::Texture2D;
	desc.m_Format = format;
	desc.m_Width = textureSize;
	desc.m_Height = textureSize;
	desc.m_MipCount = mipCount;
	const uint32 payloadSize = CTextureLayout::GetTexturePayloadByteSize(desc);
	CUtlVector<uint8> zeroPayload;
	zeroPayload.SetCount(int32(payloadSize));
	memset(zeroPayload.Base(), 0, size_t(payloadSize));
	outTextures.RemoveAll();
	for (uint32 i = 0; i < poolSize; i++)
	{
		const TextureHandle hTexture = m_pRenderer->CreateTexture(
			desc,
			zeroPayload.Base(),
			payloadSize);
		if (!hTexture)
		{
			Warning("[CTerrainData] Failed to create texture pool\n");
			DestroyPoolTextures(outTextures);

			return false;
		}

		outTextures.AddToTail(hTexture);
	}

	return true;
}

void CTerrainData::DestroyPoolTextures(CUtlVector<TextureHandle>& textures)
{
	if (m_pRenderer)
	{
		for (int32 i = 0; i < textures.Count(); i++)
		{
			if (textures[i] != 0)
			{
				m_pRenderer->DestroyTexture(textures[i]);
			}
		}
	}

	textures.RemoveAll();
}

bool CTerrainData::CreateTerrainNodeBuffer()
{
	UniformBlockLayout_t layout = CShaderLayouts::GetTerrainNodeLayout();
	m_hTerrainNodeLayout = m_pRenderer->CreateUniformBlockLayout(layout);
	if (!m_hTerrainNodeLayout)
	{
		Warning("[CTerrainData] Failed to create terrain node layout\n");

		return false;
	}

	m_hTerrainNodeBuffer = m_pRenderer->CreateConstantBuffer(
		layout.m_Size,
		BufferUsage_t::Dynamic);
	if (!m_hTerrainNodeBuffer)
	{
		Warning("[CTerrainData] Failed to create terrain node buffer\n");
		m_pRenderer->DestroyUniformBlockLayout(m_hTerrainNodeLayout);
		m_hTerrainNodeLayout = 0;

		return false;
	}

	return true;
}

void CTerrainData::ResolvePaletteMaterials()
{
	m_PaletteMaterials.RemoveAll();
	m_PaletteTextures.RemoveAll();
	m_PaletteNormalTextures.RemoveAll();
	m_PaletteNormalRefs.RemoveAll();
	for (int32 i = 0; i < m_Palette.Count(); i++)
	{
		CTexture* pTexture = CF_NULL;
		const AssetGUID_t& guid = m_Palette[i].m_GUID;
		const AssetEntry_t* pEntry = CAssetDatabase::FindByGUID(guid);
		if (!pEntry)
		{
			char guidBuffer[33];
			guid.WriteHex(guidBuffer);
			Warning(
				"[CTerrainData] Failed to resolve terrain palette "
				"material %s\n",
				guidBuffer);
		}
		else if (pEntry->m_Type != AssetType_t::Material)
		{
			Warning(
				"[CTerrainData] Failed to resolve terrain palette "
				"material %s\n",
				pEntry->m_Path.c_str());
		}
		else
		{
			CRef<CMaterial> material = CMaterialCache::LoadFromFile(
				m_pRenderer,
				pEntry->m_Path.c_str());
			if (material.IsValid())
			{
				m_PaletteMaterials.Add(material.Get());
				const CRef<CTexture>& texture =
					material->GetTexture(MaterialTextureSlot_t::BaseColor);
				if (texture.IsValid())
				{
					pTexture = texture.Get();
				}
			}

			if (!pTexture)
			{
				Warning(
					"[CTerrainData] Terrain palette material %s has no "
					"base color texture\n",
					pEntry->m_Path.c_str());
			}
		}

		CTexture* pNormalTexture = CF_NULL;
		if (m_Palette[i].m_DetailNormalGUID.IsValid())
		{
			const AssetEntry_t* pNormalEntry =
				CAssetDatabase::FindByGUID(
					m_Palette[i].m_DetailNormalGUID);
			if (!pNormalEntry)
			{
				char guidBuffer[33];
				m_Palette[i].m_DetailNormalGUID.WriteHex(guidBuffer);
				Warning(
					"[CTerrainData] Failed to resolve terrain palette "
					"detail normal %s\n",
					guidBuffer);
			}
			else if (pNormalEntry->m_Type != AssetType_t::Texture)
			{
				Warning(
					"[CTerrainData] Failed to resolve terrain palette "
					"detail normal %s\n",
					pNormalEntry->m_Path.c_str());
			}
			else
			{
				CRef<CTexture> normalTexture =
					CTextureCache::LoadFromFile(
						m_pRenderer,
						pNormalEntry->m_Path.c_str());
				if (normalTexture.IsValid())
				{
					pNormalTexture = normalTexture.Get();
					m_PaletteNormalRefs.Add(normalTexture.Get());
				}
				else
				{
					Warning(
						"[CTerrainData] Failed to load terrain palette "
						"detail normal %s\n",
						pNormalEntry->m_Path.c_str());
				}
			}
		}

		m_PaletteNormalTextures.AddToTail(pNormalTexture);
		m_PaletteTextures.AddToTail(pTexture);
	}
}

int32 CTerrainData::GetBaseColorTileNode(int32 nodeIndex) const
{
	if (nodeIndex < 0 || nodeIndex >= m_Nodes.Count() ||
		m_BaseColorMinLevel == 0xFF)
	{
		return -1;
	}

	const TerrainNodeInfo_t& node = m_Nodes[nodeIndex].m_Info;
	if (node.m_Level >= m_BaseColorMinLevel)
	{
		return nodeIndex;
	}

	const uint32 diff = m_BaseColorMinLevel - node.m_Level;
	int32 tileNodeIndex = -1;
	if (!CTerrainGeometry::FindNode(
			m_NodeGrid,
			m_LevelOffsets,
			m_NodesPerSide,
			m_BaseColorMinLevel,
			node.m_IX >> diff,
			node.m_IZ >> diff,
			tileNodeIndex))
	{
		return -1;
	}

	return tileNodeIndex;
}

int32 CTerrainData::FindResidentBaseColorTile(int32 nodeIndex) const
{
	int32 tileNodeIndex = GetBaseColorTileNode(nodeIndex);
	while (tileNodeIndex >= 0 &&
		tileNodeIndex < m_NodeBaseColorSlots.Count())
	{
		if (m_NodeBaseColorSlots[tileNodeIndex] >= 0)
		{
			return tileNodeIndex;
		}

		const TerrainNodeInfo_t& tile = m_Nodes[tileNodeIndex].m_Info;
		if (tile.m_Level + 1 >= m_LevelCount ||
			!CTerrainGeometry::FindNode(
				m_NodeGrid,
				m_LevelOffsets,
				m_NodesPerSide,
				tile.m_Level + 1,
				tile.m_IX >> 1,
				tile.m_IZ >> 1,
				tileNodeIndex))
		{
			return -1;
		}
	}

	return -1;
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
		CUtlVector<uint16> cpuHeights;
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
						vertices,
						cpuHeights);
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
					vertices,
					cpuHeights);
		}

		if (!isBuilt)
		{
			Warning(
				"[CTerrainData] Failed to load pinned terrain node "
				"from %s\n",
				m_SourcePaths[node.m_SourceIndex].c_str());

			return false;
		}

		if (!UploadNode(i, vertices, cpuHeights, false))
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

bool CTerrainData::LoadPinnedBaseColorTiles(
	const CUtlVector<uint8>& worldPayload,
	uint32 worldPayloadStart)
{
	for (int32 i = 0; i < m_Nodes.Count(); i++)
	{
		if (m_NodePinFlags[i] == 0 ||
			m_Nodes[i].m_Record.m_BaseColorSize == 0)
		{
			continue;
		}

		const TerrainRuntimeNode_t& node = m_Nodes[i];
		const TerrainNodeRecord_t& record = node.m_Record;
		CUtlVector<uint8> payload;
		bool isLoaded = false;
		if (node.m_SourceIndex == 0)
		{
			if (record.m_BaseColorOffset >= worldPayloadStart)
			{
				const uint32 payloadOffset =
					record.m_BaseColorOffset - worldPayloadStart;
				if (payloadOffset <= uint32(worldPayload.Count()) &&
					record.m_BaseColorSize <=
						uint32(worldPayload.Count()) - payloadOffset)
				{
					isLoaded = ParseTextureBlock(
						worldPayload.Base() + payloadOffset,
						record.m_BaseColorSize,
						TextureFileFormat_t::BC1,
						m_BaseColorTextureSize,
						CTextureLayout::GetFullMipCount(
							m_BaseColorTextureSize,
							m_BaseColorTextureSize),
						true,
						payload);
				}
			}
		}
		else
		{
			CUtlVector<uint8> bytes;
			isLoaded = ReadHeightBlock(
					m_SourcePaths[node.m_SourceIndex].c_str(),
					record.m_BaseColorOffset,
					record.m_BaseColorSize,
					bytes) &&
				ParseTextureBlock(
					bytes.Base(),
					uint32(bytes.Count()),
					TextureFileFormat_t::BC1,
					m_BaseColorTextureSize,
					CTextureLayout::GetFullMipCount(
						m_BaseColorTextureSize,
						m_BaseColorTextureSize),
					true,
					payload);
		}

		if (!isLoaded)
		{
			Warning(
				"[CTerrainData] Failed to load pinned terrain base "
				"color tile from %s\n",
				m_SourcePaths[node.m_SourceIndex].c_str());

			return false;
		}

		if (!UploadBaseColor(i, payload, false))
		{
			Warning(
				"[CTerrainData] Failed to upload pinned terrain base "
				"color tile from %s\n",
				m_SourcePaths[node.m_SourceIndex].c_str());

			return false;
		}
	}

	return true;
}

int32 CTerrainData::FindFreeWeightsSlot() const
{
	for (int32 i = 0; i < m_WeightsSlotOwners.Count(); i++)
	{
		if (m_WeightsSlotOwners[i] < 0)
		{
			return i;
		}
	}

	return -1;
}

int32 CTerrainData::AssignWeightsSlot(int32 nodeIndex)
{
	int32 slot = FindFreeWeightsSlot();
	if (slot < 0)
	{
		const int32 victim = CTerrainGeometry::FindLruVictim(
			m_NodeWeightsSlots,
			m_NodeWeightsLastUsed,
			m_NodeWeightsPinFlags,
			m_FrameCounter,
			m_pRenderer->GetMaxFrameLatency() + 1);
		if (victim < 0)
		{
			return -1;
		}

		slot = m_NodeWeightsSlots[victim];
		m_NodeWeightsSlots[victim] = -1;
		m_WeightsEvictions++;
	}

	m_WeightsSlotOwners[slot] = nodeIndex;
	m_NodeWeightsSlots[nodeIndex] = slot;

	return slot;
}

int32 CTerrainData::FindFreeBaseColorSlot() const
{
	for (int32 i = 0; i < m_BaseColorSlotOwners.Count(); i++)
	{
		if (m_BaseColorSlotOwners[i] < 0)
		{
			return i;
		}
	}

	return -1;
}

int32 CTerrainData::AssignBaseColorSlot(int32 nodeIndex)
{
	int32 slot = FindFreeBaseColorSlot();
	if (slot < 0)
	{
		const int32 victim = CTerrainGeometry::FindLruVictim(
			m_NodeBaseColorSlots,
			m_NodeBaseColorLastUsed,
			m_NodePinFlags,
			m_FrameCounter,
			m_pRenderer->GetMaxFrameLatency() + 1);
		if (victim < 0)
		{
			return -1;
		}

		slot = m_NodeBaseColorSlots[victim];
		m_NodeBaseColorSlots[victim] = -1;
		m_BaseColorEvictions++;
	}

	m_BaseColorSlotOwners[slot] = nodeIndex;
	m_NodeBaseColorSlots[nodeIndex] = slot;

	return slot;
}

bool CTerrainData::UploadPoolTexture(
	TextureHandle hTexture,
	const CUtlVector<uint8>& payload,
	TextureFormat_t::Enum format,
	uint32 textureSize,
	uint32 mipCount)
{
	TextureDesc_t desc;
	desc.m_Kind = TextureKind_t::Texture2D;
	desc.m_Format = format;
	desc.m_Width = textureSize;
	desc.m_Height = textureSize;
	desc.m_MipCount = mipCount;
	if (uint32(payload.Count()) !=
		CTextureLayout::GetTexturePayloadByteSize(desc))
	{
		return false;
	}

	uint32 offset = 0;
	for (uint32 mip = 0; mip < desc.m_MipCount; mip++)
	{
		const uint32 levelSize = CTextureLayout::GetTextureLevelByteSize(
			format,
			textureSize,
			textureSize,
			mip);
		m_pRenderer->UpdateTexture(
			hTexture,
			payload.Base() + int32(offset),
			mip);
		offset += levelSize;
	}

	return true;
}

bool CTerrainData::UploadWeights(
	int32 nodeIndex,
	const CUtlVector<uint8>& payload,
	bool shouldEvict)
{
	if (m_WeightsPoolTextures.IsEmpty() ||
		nodeIndex < 0 || nodeIndex >= m_NodeWeightsSlots.Count())
	{
		return false;
	}

	int32 slot = FindFreeWeightsSlot();
	if (slot < 0 && shouldEvict)
	{
		slot = AssignWeightsSlot(nodeIndex);
	}

	if (slot < 0 ||
		!UploadPoolTexture(
			m_WeightsPoolTextures[slot],
			payload,
			TextureFormat_t::ARGB8,
			m_WeightsTextureSize,
			s_TerrainWeightsMipCount))
	{
		return false;
	}

	m_WeightsSlotOwners[slot] = nodeIndex;
	m_NodeWeightsSlots[nodeIndex] = slot;
	m_NodeWeightsLastUsed[nodeIndex] = m_FrameCounter;
	m_WeightsLoads++;

	return true;
}

bool CTerrainData::UploadBaseColor(
	int32 nodeIndex,
	const CUtlVector<uint8>& payload,
	bool shouldEvict)
{
	if (m_BaseColorPoolTextures.IsEmpty() ||
		nodeIndex < 0 || nodeIndex >= m_NodeBaseColorSlots.Count())
	{
		return false;
	}

	int32 slot = FindFreeBaseColorSlot();
	if (slot < 0 && shouldEvict)
	{
		slot = AssignBaseColorSlot(nodeIndex);
	}

	if (slot < 0 ||
		!UploadPoolTexture(
			m_BaseColorPoolTextures[slot],
			payload,
			TextureFormat_t::SBC1,
			m_BaseColorTextureSize,
			CTextureLayout::GetFullMipCount(
				m_BaseColorTextureSize,
				m_BaseColorTextureSize)))
	{
		return false;
	}

	m_BaseColorSlotOwners[slot] = nodeIndex;
	m_NodeBaseColorSlots[nodeIndex] = slot;
	m_NodeBaseColorLastUsed[nodeIndex] = m_FrameCounter;
	m_BaseColorLoads++;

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
		ClearSlotHeights(slot);
		m_Evictions++;
	}

	m_SlotOwners[slot] = nodeIndex;
	m_NodeSlotIndices[nodeIndex] = slot;

	return slot;
}

void CTerrainData::ClearSlotHeights(int32 slot)
{
	const uint32 heightSampleCount =
		s_TerrainNodeSamples * s_TerrainNodeSamples;
	if (slot < 0)
	{
		return;
	}

	const uint32 base = uint32(slot) * heightSampleCount;
	if (base + heightSampleCount > uint32(m_CpuHeights.Count()))
	{
		return;
	}

	memset(
		m_CpuHeights.Base() + int32(base),
		0,
		size_t(heightSampleCount) * sizeof(uint16));
}

bool CTerrainData::UploadNode(
	int32 nodeIndex,
	const CUtlVector<TerrainVertex_t>& vertices,
	const CUtlVector<uint16>& cpuHeights,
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
	ClearSlotHeights(slot);
	if (cpuHeights.Count() >=
		int32(s_TerrainNodeSamples * s_TerrainNodeSamples))
	{
		memcpy(
			m_CpuHeights.Base() +
				int32(uint32(slot) *
					s_TerrainNodeSamples * s_TerrainNodeSamples),
			cpuHeights.Base(),
			size_t(s_TerrainNodeSamples * s_TerrainNodeSamples) *
				sizeof(uint16));
	}

	return true;
}

void CTerrainData::WarnLoadFailed(const CFixedString& path)
{
	for (int32 w = 0; w < m_WarnedFailedFiles.Count(); w++)
	{
		if (m_WarnedFailedFiles[w] == path)
		{
			return;
		}
	}

	Warning(
		"[CTerrainData] Failed to load terrain node from %s\n",
		path.c_str());
	m_WarnedFailedFiles.AddToTail(path);
}

uint32 CTerrainData::GetJobUploadCost(
	const TerrainNodeLoadJob_t* pJob) const
{
	if (!pJob || pJob->m_Generation != m_Generation ||
		pJob->m_NodeIndex < 0 || pJob->m_NodeIndex >= m_Nodes.Count())
	{
		return 0;
	}

	uint32 cost = 0;
	if (pJob->m_LoadVertices && pJob->m_AreVerticesLoaded)
	{
		cost++;
	}

	if (pJob->m_LoadWeights && pJob->m_AreWeightsLoaded)
	{
		cost++;
	}

	if (pJob->m_LoadBaseColor && pJob->m_AreBaseColorLoaded)
	{
		cost++;
	}

	return cost;
}

void CTerrainData::ProcessJob(TerrainNodeLoadJob_t* pJob)
{
	if (!pJob || pJob->m_Generation != m_Generation ||
		pJob->m_NodeIndex < 0 || pJob->m_NodeIndex >= m_Nodes.Count())
	{
		return;
	}

	TerrainRuntimeNode_t& node = m_Nodes[pJob->m_NodeIndex];
	if (pJob->m_LoadVertices)
	{
		node.m_IsPending = false;
		if (!pJob->m_AreVerticesLoaded)
		{
			node.m_IsFailed = true;
			WarnLoadFailed(pJob->m_Path);
		}
		else if (m_NodeSlotIndices[pJob->m_NodeIndex] < 0 &&
			UploadNode(
				pJob->m_NodeIndex,
				pJob->m_Vertices,
				pJob->m_CpuHeights,
				true))
		{
			m_LoadsCompleted++;
		}
	}

	if (pJob->m_LoadWeights)
	{
		node.m_IsWeightsPending = false;
		if (!pJob->m_AreWeightsLoaded)
		{
			node.m_IsWeightsFailed = true;
			WarnLoadFailed(pJob->m_Path);
		}
		else if (m_NodeWeightsSlots[pJob->m_NodeIndex] < 0)
		{
			UploadWeights(
				pJob->m_NodeIndex,
				pJob->m_WeightsPayload,
				true);
		}
	}

	if (pJob->m_LoadBaseColor)
	{
		node.m_IsBaseColorPending = false;
		if (!pJob->m_AreBaseColorLoaded)
		{
			node.m_IsBaseColorFailed = true;
			WarnLoadFailed(pJob->m_Path);
		}
		else if (m_NodeBaseColorSlots[pJob->m_NodeIndex] < 0)
		{
			UploadBaseColor(
				pJob->m_NodeIndex,
				pJob->m_BaseColorPayload,
				true);
		}
	}
}

void CTerrainData::ProcessCompletions()
{
	PROFILE_SCOPE("Terrain Stream");

	CUtlVector<TerrainNodeLoadJob_t*> completedJobs;
	m_LoadQueue.CollectCompletions(completedJobs);
	for (int32 i = 0; i < completedJobs.Count(); i++)
	{
		m_DeferredJobs.AddToTail(completedJobs[i]);
	}

	int32 budget = s_rTerrainUploadsPerFrame.GetInt();
	if (budget < 1)
	{
		budget = 1;
	}

	uint32 used = 0;
	while (m_DeferredJobs.Count() > 0)
	{
		TerrainNodeLoadJob_t* pJob = m_DeferredJobs[0];
		const uint32 cost = GetJobUploadCost(pJob);
		if (used > 0 && used + cost > uint32(budget))
		{
			break;
		}

		m_DeferredJobs.RemoveAt(0);
		ProcessJob(pJob);
		used += cost;
		CAsyncLoadQueue<TerrainNodeLoadJob_t>::DeleteJob(pJob);
	}
}

void CTerrainData::PushRequests()
{
	PROFILE_SCOPE("Terrain Stream");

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
		const bool shouldLoadWeights = record.m_WeightsSize > 0 &&
			!m_WeightsPoolTextures.IsEmpty() &&
			nodeIndex < m_NodeWeightsSlots.Count() &&
			m_NodeWeightsSlots[nodeIndex] < 0 &&
			!node.m_IsWeightsPending && !node.m_IsWeightsFailed &&
			node.m_Info.m_Level < m_MaterialLevels;
		const bool shouldLoadBaseColor = record.m_BaseColorSize > 0 &&
			!m_BaseColorPoolTextures.IsEmpty() &&
			nodeIndex < m_NodeBaseColorSlots.Count() &&
			m_NodeBaseColorSlots[nodeIndex] < 0 &&
			!node.m_IsBaseColorPending && !node.m_IsBaseColorFailed &&
			node.m_Info.m_Level >= m_BaseColorMinLevel;
		pJob->m_Path =
			m_SourcePaths[node.m_SourceIndex];
		pJob->m_Offset = record.m_HeightsOffset;
		pJob->m_Size = record.m_HeightsSize;
		pJob->m_WeightsOffset = record.m_WeightsOffset;
		pJob->m_WeightsSize = record.m_WeightsSize;
		pJob->m_BaseColorOffset = record.m_BaseColorOffset;
		pJob->m_BaseColorSize = record.m_BaseColorSize;
		pJob->m_ExpectedWeightsSize = m_WeightsTextureSize;
		pJob->m_ExpectedBaseColorSize = m_BaseColorTextureSize;
		pJob->m_NodeIndex = nodeIndex;
		pJob->m_Generation = m_Generation;
		pJob->m_Level = node.m_Info.m_Level;
		pJob->m_MinH = record.m_MinH;
		pJob->m_MaxH = record.m_MaxH;
		pJob->m_Spacing = float32(
			CTerrainGeometry::GetLevelSampleSpacing(
				node.m_Info.m_Level,
				m_SampleSpacing));
		pJob->m_LoadVertices = true;
		pJob->m_LoadWeights = shouldLoadWeights;
		pJob->m_LoadBaseColor = shouldLoadBaseColor;
		if (!m_LoadQueue.Push(pJob))
		{
			CAsyncLoadQueue<TerrainNodeLoadJob_t>::DeleteJob(pJob);

			break;
		}

		node.m_IsPending = true;
		if (shouldLoadWeights)
		{
			node.m_IsWeightsPending = true;
		}

		if (shouldLoadBaseColor)
		{
			node.m_IsBaseColorPending = true;
		}
	}

	PushTextureRequests();
}

static bool TextureRequestComesFirst(
	const TerrainTextureRequest_t& first,
	const TerrainTextureRequest_t& second)
{
	if (first.m_Level != second.m_Level)
	{
		return first.m_Level > second.m_Level;
	}

	if (first.m_DistanceSq != second.m_DistanceSq)
	{
		return first.m_DistanceSq < second.m_DistanceSq;
	}

	return first.m_Kind < second.m_Kind;
}

static void SortTextureRequests(
	CUtlVector<TerrainTextureRequest_t>& requests)
{
	for (int32 i = 1; i < requests.Count(); i++)
	{
		const TerrainTextureRequest_t request = requests[i];
		int32 j = i - 1;
		while (j >= 0 && TextureRequestComesFirst(request, requests[j]))
		{
			requests[j + 1] = requests[j];
			j--;
		}

		requests[j + 1] = request;
	}
}

void CTerrainData::PushTextureRequests()
{
	m_TextureRequests.RemoveAll();
	for (int32 i = 0; i < m_Selections.Count(); i++)
	{
		const int32 nodeIndex = m_Selections[i].m_NodeIndex;
		if (nodeIndex < 0 || nodeIndex >= m_Nodes.Count())
		{
			continue;
		}

		TerrainRuntimeNode_t& node = m_Nodes[nodeIndex];
		const float32 distanceSq = m_Selections[i].m_SortKey;
		if (!m_WeightsPoolTextures.IsEmpty() &&
			node.m_Info.m_Level < m_MaterialLevels &&
			node.m_Record.m_WeightsSize > 0 &&
			nodeIndex < m_NodeWeightsSlots.Count() &&
			m_NodeWeightsSlots[nodeIndex] < 0 &&
			!node.m_IsPending && !node.m_IsWeightsPending &&
			!node.m_IsWeightsFailed)
		{
			bool isDuplicate = false;
			for (int32 r = 0; r < m_TextureRequests.Count(); r++)
			{
				if (m_TextureRequests[r].m_NodeIndex == nodeIndex &&
					m_TextureRequests[r].m_Kind ==
						uint32(TerrainTextureRequestKind_t::Weights))
				{
					isDuplicate = true;

					break;
				}
			}

			if (!isDuplicate)
			{
				m_TextureRequests.AddToTail(TerrainTextureRequest_t(
					nodeIndex,
					node.m_Info.m_Level,
					uint32(TerrainTextureRequestKind_t::Weights),
					distanceSq));
			}
		}

		const int32 tileNodeIndex = GetBaseColorTileNode(nodeIndex);
		if (tileNodeIndex >= 0 &&
			!m_BaseColorPoolTextures.IsEmpty())
		{
			TerrainRuntimeNode_t& tileNode = m_Nodes[tileNodeIndex];
			if (tileNode.m_Record.m_BaseColorSize > 0 &&
				tileNodeIndex < m_NodeBaseColorSlots.Count() &&
				m_NodeBaseColorSlots[tileNodeIndex] < 0 &&
				!tileNode.m_IsPending &&
				!tileNode.m_IsBaseColorPending &&
				!tileNode.m_IsBaseColorFailed)
			{
				bool isDuplicate = false;
				for (int32 r = 0; r < m_TextureRequests.Count(); r++)
				{
					if (m_TextureRequests[r].m_NodeIndex == tileNodeIndex &&
						m_TextureRequests[r].m_Kind ==
							uint32(
								TerrainTextureRequestKind_t::BaseColor))
					{
						isDuplicate = true;

						break;
					}
				}

				if (!isDuplicate)
				{
					m_TextureRequests.AddToTail(TerrainTextureRequest_t(
						tileNodeIndex,
						tileNode.m_Info.m_Level,
						uint32(TerrainTextureRequestKind_t::BaseColor),
						distanceSq));
				}
			}
		}
	}

	SortTextureRequests(m_TextureRequests);
	for (int32 i = 0; i < m_TextureRequests.Count(); i++)
	{
		const TerrainTextureRequest_t& request = m_TextureRequests[i];
		const int32 nodeIndex = request.m_NodeIndex;
		if (nodeIndex < 0 || nodeIndex >= m_Nodes.Count())
		{
			continue;
		}

		TerrainRuntimeNode_t& node = m_Nodes[nodeIndex];
		const bool isWeights =
			request.m_Kind == uint32(TerrainTextureRequestKind_t::Weights);
		if (isWeights &&
			(node.m_IsWeightsPending || node.m_IsWeightsFailed ||
				m_NodeWeightsSlots[nodeIndex] >= 0))
		{
			continue;
		}

		if (!isWeights &&
			(node.m_IsBaseColorPending || node.m_IsBaseColorFailed ||
				m_NodeBaseColorSlots[nodeIndex] >= 0))
		{
			continue;
		}

		TerrainNodeLoadJob_t* pJob = m_LoadQueue.CreateJob();
		if (!pJob)
		{
			break;
		}

		const TerrainNodeRecord_t& record = node.m_Record;
		pJob->m_Path = m_SourcePaths[node.m_SourceIndex];
		pJob->m_WeightsOffset = record.m_WeightsOffset;
		pJob->m_WeightsSize = record.m_WeightsSize;
		pJob->m_BaseColorOffset = record.m_BaseColorOffset;
		pJob->m_BaseColorSize = record.m_BaseColorSize;
		pJob->m_ExpectedWeightsSize = m_WeightsTextureSize;
		pJob->m_ExpectedBaseColorSize = m_BaseColorTextureSize;
		pJob->m_NodeIndex = nodeIndex;
		pJob->m_Generation = m_Generation;
		pJob->m_Level = node.m_Info.m_Level;
		pJob->m_LoadWeights = isWeights;
		pJob->m_LoadBaseColor = !isWeights;
		if (!m_LoadQueue.Push(pJob))
		{
			CAsyncLoadQueue<TerrainNodeLoadJob_t>::DeleteJob(pJob);

			break;
		}

		if (isWeights)
		{
			node.m_IsWeightsPending = true;
		}
		else
		{
			node.m_IsBaseColorPending = true;
		}
	}
}

bool CTerrainData::CreateLevelMaterials()
{
	const float32 terrainSpecular = 0.25f;
	m_Materials.RemoveAll();
	m_NearMaterials.RemoveAll();
	m_MorphStarts.SetCount(int32(m_LevelCount));
	m_MorphEnds.SetCount(int32(m_LevelCount));
	m_NearMorphStarts.SetCount(int32(m_LevelCount));
	m_NearMorphEnds.SetCount(int32(m_LevelCount));
	for (uint32 i = 0; i < m_LevelCount; i++)
	{
		m_MorphStarts[int32(i)] = -1.0f;
		m_MorphEnds[int32(i)] = -1.0f;
		m_NearMorphStarts[int32(i)] = -1.0f;
		m_NearMorphEnds[int32(i)] = -1.0f;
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
			material->SetFloat("Specular", terrainSpecular);
			material->SetFloat("MorphStart", 0.0f);
			material->SetFloat("MorphEnd", 0.0f);
			material->SetVector(
				"Color",
				CVector4(0.5f, 0.5f, 0.5f, 1.0f));
		}

		m_Materials.Add(material.Get());
	}

	if (!m_WeightsPoolTextures.IsEmpty())
	{
		for (uint32 level = 0; level < m_MaterialLevels; level++)
		{
			CRef<CMaterial> material = CRef<CMaterial>::Create(m_pRenderer);
			if (!material.IsValid())
			{
				return false;
			}

			material->SetShader("lighting/TerrainNear");
			if (material->GetShader().IsValid())
			{
				material->SetFloat("Smoothness", 0.0f);
				material->SetFloat("Metallic", 0.0f);
				material->SetFloat("Specular", terrainSpecular);
				material->SetFloat("MorphStart", 0.0f);
				material->SetFloat("MorphEnd", 0.0f);
				material->SetFloat("DetailFadeStart", 0.0f);
				material->SetFloat("DetailFadeEnd", 0.0f);
				material->SetFloat(
					"DetailBlend",
					float32(m_DetailBlendMode));
				material->SetVector(
					"Color",
					CVector4(0.5f, 0.5f, 0.5f, 1.0f));
			}

			m_NearMaterials.Add(material.Get());
		}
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
	float32 detailFadeStart = 0.0f;
	float32 detailFadeEnd = 0.0f;
	CTerrainGeometry::GetDetailFadeRange(
		baseRange,
		m_MaterialLevels,
		detailFadeStart,
		detailFadeEnd);
	const bool isFadeChanged = !m_HasRefreshedMaterials ||
		detailFadeStart != m_DetailFadeStart ||
		detailFadeEnd != m_DetailFadeEnd;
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

	for (uint32 level = 0; level < m_MaterialLevels; level++)
	{
		CMaterial* pMaterial = GetNearLevelMaterial(level);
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
			morphStart != m_NearMorphStarts[int32(level)] ||
			morphEnd != m_NearMorphEnds[int32(level)] ||
			isFadeChanged)
		{
			pMaterial->SetFloat("MorphStart", morphStart);
			pMaterial->SetFloat("MorphEnd", morphEnd);
			pMaterial->SetFloat("DetailFadeStart", detailFadeStart);
			pMaterial->SetFloat("DetailFadeEnd", detailFadeEnd);
			pMaterial->SetFloat(
				"DetailBlend",
				float32(m_DetailBlendMode));
			m_NearMorphStarts[int32(level)] = morphStart;
			m_NearMorphEnds[int32(level)] = morphEnd;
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

	m_DetailFadeStart = detailFadeStart;
	m_DetailFadeEnd = detailFadeEnd;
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

	DestroyPoolTextures(m_WeightsPoolTextures);
	DestroyPoolTextures(m_BaseColorPoolTextures);
	if (m_hWhiteTexture)
	{
		m_pRenderer->DestroyTexture(m_hWhiteTexture);
		m_hWhiteTexture = 0;
	}

	if (m_hFlatNormalTexture)
	{
		m_pRenderer->DestroyTexture(m_hFlatNormalTexture);
		m_hFlatNormalTexture = 0;
	}

	if (m_hTerrainNodeBuffer)
	{
		m_pRenderer->DestroyBuffer(m_hTerrainNodeBuffer);
		m_hTerrainNodeBuffer = 0;
	}

	if (m_hTerrainNodeLayout)
	{
		m_pRenderer->DestroyUniformBlockLayout(m_hTerrainNodeLayout);
		m_hTerrainNodeLayout = 0;
	}

	m_PaletteMaterials.RemoveAll();
	m_PaletteTextures.RemoveAll();
	m_PaletteNormalTextures.RemoveAll();
	m_PaletteNormalRefs.RemoveAll();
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

	for (int32 i = 0; i < m_DeferredJobs.Count(); i++)
	{
		CAsyncLoadQueue<TerrainNodeLoadJob_t>::DeleteJob(
			m_DeferredJobs[i]);
	}

	m_DeferredJobs.RemoveAll();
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

	const uint32 level = m_pData->m_Nodes[m_NodeIndex].m_Info.m_Level;
	if (level < m_pData->m_MaterialLevels &&
		m_NodeIndex < m_pData->m_NodeWeightsSlots.Count() &&
		m_pData->m_NodeWeightsSlots[m_NodeIndex] >= 0)
	{
		CMaterial* pNearMaterial = m_pData->GetNearLevelMaterial(level);
		if (pNearMaterial)
		{
			return pNearMaterial;
		}
	}

	return m_pData->GetLevelMaterial(level);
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

	const TerrainRuntimeNode_t& node = m_pData->m_Nodes[m_NodeIndex];
	const uint32 level = node.m_Info.m_Level;
	const float64 extent = CTerrainGeometry::GetNodeExtent(
		level,
		m_pData->m_SampleSpacing);
	const int32 tileNodeIndex =
		m_pData->FindResidentBaseColorTile(m_NodeIndex);
	float32 baseOffsetX = 0.0f;
	float32 baseOffsetZ = 0.0f;
	float32 baseScale = 1.0f;
	if (tileNodeIndex >= 0)
	{
		CTerrainGeometry::GetBaseUvTransform(
			level,
			node.m_Info.m_IX,
			node.m_Info.m_IZ,
			m_pData->m_Nodes[tileNodeIndex].m_Info.m_Level,
			baseOffsetX,
			baseOffsetZ,
			baseScale);
	}
	float32 tilings[4];
	float32 layerScales[4];
	float32 layerOffsetX[4];
	float32 layerOffsetZ[4];
	for (uint32 layerSlot = 0; layerSlot < 4; layerSlot++)
	{
		tilings[layerSlot] = 0.0f;
		const uint8 paletteIndex = node.m_Record.m_Palette[layerSlot];
		if (paletteIndex != 0xFF &&
			paletteIndex < m_pData->m_Palette.Count())
		{
			tilings[layerSlot] =
				m_pData->m_Palette[int32(paletteIndex)].m_Tiling;
		}
	}

	CTerrainGeometry::GetLayerUvParams(
		float64(node.m_Info.m_IX) * extent,
		float64(node.m_Info.m_IZ) * extent,
		extent,
		tilings,
		layerScales,
		layerOffsetX,
		layerOffsetZ);
	CfTerrainNode_t nodeParams;
	nodeParams.m_BaseUV = CVector4(baseOffsetX, baseOffsetZ, baseScale, 0.0f);
	nodeParams.m_LayerScale = CVector4(
		layerScales[0],
		layerScales[1],
		layerScales[2],
		layerScales[3]);
	nodeParams.m_LayerOffsetX = CVector4(
		layerOffsetX[0],
		layerOffsetX[1],
		layerOffsetX[2],
		layerOffsetX[3]);
	nodeParams.m_LayerOffsetZ = CVector4(
		layerOffsetZ[0],
		layerOffsetZ[1],
		layerOffsetZ[2],
		layerOffsetZ[3]);
	if (m_pData->m_hTerrainNodeBuffer && m_pData->m_hTerrainNodeLayout)
	{
		renderer.UpdateBuffer(
			m_pData->m_hTerrainNodeBuffer,
			&nodeParams,
			sizeof(CfTerrainNode_t),
			0);
		renderer.SetConstantBuffer(
			m_pData->m_hTerrainNodeBuffer,
			m_pData->m_hTerrainNodeLayout,
			CF_BINDING_TERRAIN_NODE,
			ShaderStageVertex);
	}

	const int32 weightsSlot = m_NodeIndex <
		m_pData->m_NodeWeightsSlots.Count()
		? m_pData->m_NodeWeightsSlots[m_NodeIndex]
		: -1;
	const bool isNear = level < m_pData->m_MaterialLevels &&
		weightsSlot >= 0 &&
		weightsSlot < m_pData->m_WeightsPoolTextures.Count() &&
		m_pData->GetNearLevelMaterial(level) != CF_NULL;
	if (isNear)
	{
		for (uint32 layerSlot = 0; layerSlot < 4; layerSlot++)
		{
			const uint8 paletteIndex = node.m_Record.m_Palette[layerSlot];
			CTexture* pLayerTexture = CF_NULL;
			if (paletteIndex != 0xFF &&
				paletteIndex < m_pData->m_PaletteTextures.Count())
			{
				pLayerTexture = m_pData->m_PaletteTextures[
					int32(paletteIndex)];
			}

			if (pLayerTexture && pLayerTexture->GetHandle() != 0)
			{
				renderer.SetTexture(
					pLayerTexture->GetHandle(),
					layerSlot,
					ShaderStageFragment,
					TextureWrapMode_t::Repeat);
			}
			else if (m_pData->m_hWhiteTexture)
			{
				renderer.SetTexture(
					m_pData->m_hWhiteTexture,
					layerSlot,
					ShaderStageFragment,
					TextureWrapMode_t::ClampToEdge);
			}
		}

		renderer.SetTexture(
			m_pData->m_WeightsPoolTextures[weightsSlot],
			4,
			ShaderStageFragment,
			TextureWrapMode_t::ClampToEdge);

		for (uint32 layerSlot = 0; layerSlot < 4; layerSlot++)
		{
			const uint8 paletteIndex = node.m_Record.m_Palette[layerSlot];
			CTexture* pNormalTexture = CF_NULL;
			if (paletteIndex != 0xFF &&
				paletteIndex < m_pData->m_PaletteNormalTextures.Count())
			{
				pNormalTexture = m_pData->m_PaletteNormalTextures[
					int32(paletteIndex)];
			}

			if (pNormalTexture && pNormalTexture->GetHandle() != 0)
			{
				renderer.SetTexture(
					pNormalTexture->GetHandle(),
					9 + layerSlot,
					ShaderStageFragment,
					TextureWrapMode_t::Repeat);
			}
			else if (m_pData->m_hFlatNormalTexture)
			{
				renderer.SetTexture(
					m_pData->m_hFlatNormalTexture,
					9 + layerSlot,
					ShaderStageFragment,
					TextureWrapMode_t::ClampToEdge);
			}
		}
	}

	TextureHandle hBaseColor = m_pData->m_hWhiteTexture;
	if (tileNodeIndex >= 0)
	{
		const int32 baseSlot = m_pData->m_NodeBaseColorSlots[tileNodeIndex];
		if (baseSlot < m_pData->m_BaseColorPoolTextures.Count())
		{
			hBaseColor = m_pData->m_BaseColorPoolTextures[baseSlot];
		}
	}

	if (hBaseColor)
	{
		renderer.SetTexture(
			hBaseColor,
			5,
			ShaderStageFragment,
			TextureWrapMode_t::ClampToEdge);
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