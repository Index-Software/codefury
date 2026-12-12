//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/model/Model.h"
#include "renderer/model/ModelCache.h"
#include "renderer/model/ModelData.h"
#include "application/Application.h"
#include "config/ConfigVar.h"
#include "mathsfury/Maths.h"

static CConfigVar s_rModelLod(
	"r_modelLod",
	CApplication::GetPlatform() == Platform_t::PS3 ? 1 : 0,
	ConfigVarArchive,
	0,
	16,
	"Model LOD: 0 full detail, 1-16 first LOD loaded");

static CConfigVar s_rLodBias(
	"r_lodBias",
	1.0f,
	ConfigVarArchive,
	0.25f,
	4.0f,
	"Model LOD bias: higher values keep detail longer");

static CVertexLayout BuildStaticModelLayout()
{
	CVertexLayout layout;
	layout.AddAttribute(
		"position",
		uint32(VertexFormat_t::Float3),
		0,
		VertexSemantic_t::Position);
	layout.AddAttribute(
		"texCoord",
		uint32(VertexFormat_t::Half2),
		20,
		VertexSemantic_t::TexCoord0);
	layout.AddAttribute(
		"normal",
		uint32(VertexFormat_t::Short4_Norm),
		12,
		VertexSemantic_t::Normal);
	layout.AddAttribute(
		"color",
		uint32(VertexFormat_t::UByte4_Norm),
		24,
		VertexSemantic_t::Color0);
	layout.SetStride(s_ModelStaticStride);

	return layout;
}

static CVertexLayout BuildStaticTangentModelLayout()
{
	CVertexLayout layout = BuildStaticModelLayout();
	layout.AddAttribute(
		"tangent",
		uint32(VertexFormat_t::Short4_Norm),
		28,
		VertexSemantic_t::TexCoord1);
	layout.SetStride(s_ModelStaticTangentStride);

	return layout;
}

CModel::CModel() :
	m_pRenderer(CF_NULL),
	m_hVertexBuffer(0),
	m_hIndexBuffer(0),
	m_LoadState(AssetLoadState_t::Unloaded),
	m_HasBoundsOverride(false),
	m_FirstLoadedLod(0)
{
}

CModel::CModel(const CVertexLayout& layout) :
	m_Layout(layout),
	m_pRenderer(CF_NULL),
	m_hVertexBuffer(0),
	m_hIndexBuffer(0),
	m_LoadState(AssetLoadState_t::Unloaded),
	m_HasBoundsOverride(false),
	m_FirstLoadedLod(0)
{
}

CModel::~CModel()
{
	ReleaseBuffers();
}

CRef<CModel> CModel::LoadFromFile(
	IRenderer* pRenderer,
	const char* pPath)
{
	return CModelCache::LoadFromFile(pRenderer, pPath);
}

CRef<CModel> CModel::LoadFromFileAsync(
	IRenderer* pRenderer,
	const char* pPath)
{
	return CModelCache::LoadFromFileAsync(pRenderer, pPath);
}

void CModel::SetVertices(const CUtlVector<float32>& verts)
{
	m_Vertices = verts;
}

void CModel::SetIndices(const CUtlVector<uint32>& indices)
{
	m_Indices = indices;
}

void CModel::AddSubMesh(
	uint32 vertexOffset,
	uint32 vertexCount,
	uint32 indexOffset,
	uint32 indexCount,
	uint32 materialSlot)
{
	m_SubMeshes.AddToTail(
		SubMesh_t(
			vertexOffset,
			vertexCount,
			indexOffset,
			indexCount,
			materialSlot));
}

int32 CModel::GetLodCount() const
{
	return m_Lods.Count() > 0 ? m_Lods.Count() : 1;
}

int32 CModel::GetFirstLoadedLod() const
{
	return m_FirstLoadedLod;
}

float32 CModel::GetLodBias()
{
	return s_rLodBias.GetFloat();
}

int32 CModel::GetModelLod()
{
	return s_rModelLod.GetInt();
}

ModelLod_t CModel::GetLod(int32 lod) const
{
	if (m_Lods.Count() == 0)
	{
		ModelLod_t syntheticLod;
		syntheticLod.m_FirstSubMesh = 0;
		syntheticLod.m_SubMeshCount = uint32(m_SubMeshes.Count());
		syntheticLod.m_ScreenSize = 1.0f;

		return syntheticLod;
	}

	int32 index = lod;
	if (index < 0)
	{
		index = 0;
	}
	if (index >= m_Lods.Count())
	{
		index = m_Lods.Count() - 1;
	}

	return m_Lods[index];
}

int32 CModel::SelectLod(float32 screenSize, int32 currentLod) const
{
	const int32 lodCount = GetLodCount();
	if (lodCount <= 1)
	{
		return 0;
	}

	int32 candidate = 0;
	for (int32 i = 0; i < lodCount; i++)
	{
		if (GetLod(i).m_ScreenSize > screenSize)
		{
			candidate = i;
		}
	}

	if (currentLod < 0 || currentLod >= lodCount ||
		candidate >= currentLod)
	{
		return candidate;
	}

	int32 selected = currentLod;
	for (int32 i = currentLod - 1; i >= candidate; i--)
	{
		if (screenSize < GetLod(i + 1).m_ScreenSize * 1.1f)
		{
			break;
		}

		selected = i;
	}

	return selected;
}

const char* CModel::GetMaterialName(int32 index) const
{
	if (index < 0 || index >= m_MaterialNames.Count())
	{
		return "";
	}

	return m_MaterialNames[index].c_str();
}

void CModel::SetBounds(const CVector3& center, const CVector3& extent)
{
	m_HasBoundsOverride = true;
	m_AABBCenter = center;
	m_AABBExtent = CVector3(
		CMaths::Max(extent.m_X, 0.0f),
		CMaths::Max(extent.m_Y, 0.0f),
		CMaths::Max(extent.m_Z, 0.0f));
}

bool CModel::Upload(IRenderer& renderer)
{
	ReleaseBuffers();

	m_pRenderer = &renderer;
	m_Lods.RemoveAll();
	m_FirstLoadedLod = 0;

	if (m_Vertices.Count() > 0)
	{
		uint32 bytes = m_Vertices.Count() * sizeof(float32);
		m_hVertexBuffer = renderer.CreateVertexBuffer(
			m_Vertices.Base(),
			bytes,
			BufferUsage_t::Static);
		if (!m_hVertexBuffer)
		{
			return false;
		}
	}

	if (m_Indices.Count() > 0)
	{
		uint32 bytes = m_Indices.Count() * sizeof(uint32);
		m_hIndexBuffer = renderer.CreateIndexBuffer(
			m_Indices.Base(),
			bytes,
			IndexFormat_t::UInt32,
			BufferUsage_t::Static);
		if (!m_hIndexBuffer)
		{
			return false;
		}
	}

	CalculateBounds();

	return true;
}

bool CModel::UploadModel(IRenderer& renderer, const ModelData_t& model)
{
	ReleaseBuffers();

	m_pRenderer = &renderer;
	m_Lods.RemoveAll();
	m_FirstLoadedLod = 0;

	uint32 firstSubMesh = 0;
	uint32 firstVertex = 0;
	uint32 firstIndex = 0;
	if (model.m_Lods.Count() > 0)
	{
		m_FirstLoadedLod = int32(model.m_FirstLod);
		firstSubMesh = model.m_Lods[0].m_FirstSubMesh;
		firstVertex = model.m_Lods[0].m_FirstVertex;
		firstIndex = model.m_Lods[0].m_FirstIndex;
	}

	const uint32 vertexOffset = firstVertex * model.m_VertexStride;
	const uint32 indexOffset = firstIndex * 2;
	if (vertexOffset > uint32(model.m_Vertices.Count()) ||
		indexOffset > uint32(model.m_Indices.Count()))
	{
		return false;
	}

	m_hVertexBuffer = renderer.CreateVertexBuffer(
		model.m_Vertices.Base() + vertexOffset,
		uint32(model.m_Vertices.Count()) - vertexOffset,
		BufferUsage_t::Static);
	if (!m_hVertexBuffer)
	{
		return false;
	}

	m_hIndexBuffer = renderer.CreateIndexBuffer(
		model.m_Indices.Base() + indexOffset,
		uint32(model.m_Indices.Count()) - indexOffset,
		IndexFormat_t::UInt16,
		BufferUsage_t::Static);
	if (!m_hIndexBuffer)
	{
		ReleaseBuffers();

		return false;
	}

	m_Layout = model.m_VertexLayout == ModelVertexLayout_t::StaticTangent
		? BuildStaticTangentModelLayout()
		: BuildStaticModelLayout();
	if (!m_HasBoundsOverride)
	{
		m_AABBCenter = model.m_Center;
		m_AABBExtent = model.m_Extent;
	}
	m_MaterialNames = model.m_Materials;

	for (int32 i = 0; i < model.m_Lods.Count(); i++)
	{
		const ModelLodData_t& fileLod = model.m_Lods[i];
		ModelLod_t lod;
		lod.m_FirstSubMesh = fileLod.m_FirstSubMesh - firstSubMesh;
		lod.m_SubMeshCount = fileLod.m_SubMeshCount;
		lod.m_ScreenSize = fileLod.m_ScreenSize;
		m_Lods.AddToTail(lod);
	}

	m_SubMeshes.RemoveAll();
	for (uint32 i = firstSubMesh;
		i < uint32(model.m_SubMeshes.Count());
		i++)
	{
		const ModelSubMeshData_t& subMesh = model.m_SubMeshes[int32(i)];
		AddSubMesh(
			subMesh.m_BaseVertex - firstVertex,
			subMesh.m_VertexCount,
			subMesh.m_FirstIndex - firstIndex,
			subMesh.m_IndexCount,
			subMesh.m_Material);
	}

	return true;
}

void CModel::Draw(IRenderer& renderer) const
{
	if (!m_hVertexBuffer)
	{
		return;
	}

	uint32 stride = m_Layout.GetStride();
	if (stride == 0)
	{
		stride = 3 * sizeof(float32);
	}

	renderer.SetVertexBuffer(m_hVertexBuffer, 0, stride, 0, &m_Layout);

	if (HasSubMeshes())
	{
		const ModelLod_t lod = GetLod(0);
		int32 firstSubMesh = int32(lod.m_FirstSubMesh);
		int32 subMeshEnd = firstSubMesh + int32(lod.m_SubMeshCount);
		if (firstSubMesh > m_SubMeshes.Count())
		{
			firstSubMesh = m_SubMeshes.Count();
		}
		if (subMeshEnd > m_SubMeshes.Count())
		{
			subMeshEnd = m_SubMeshes.Count();
		}

		if (m_hIndexBuffer)
		{
			renderer.SetIndexBuffer(m_hIndexBuffer, 0);
			for (int32 i = firstSubMesh; i < subMeshEnd; i++)
			{
				const SubMesh_t& subMesh = m_SubMeshes[i];
				renderer.DrawIndexed(
					subMesh.m_IndexCount,
					subMesh.m_IndexOffset,
					subMesh.m_VertexOffset);
			}
		}
		else
		{
			for (int32 i = firstSubMesh; i < subMeshEnd; i++)
			{
				const SubMesh_t& subMesh = m_SubMeshes[i];
				renderer.Draw(subMesh.m_VertexCount, subMesh.m_VertexOffset);
			}
		}
	}
	else
	{
		if (m_hIndexBuffer)
		{
			renderer.SetIndexBuffer(m_hIndexBuffer, 0);
			renderer.DrawIndexed(m_Indices.Count(), 0, 0);
		}
		else
		{
			uint32 vertexCount = 0;
			if (stride > 0)
			{
				vertexCount = (m_Vertices.Count() * sizeof(float32)) / stride;
			}

			if (vertexCount == 0)
			{
				return;
			}

			renderer.Draw(vertexCount, 0);
		}
	}
}

void CModel::ReleaseBuffers()
{
	if (!m_pRenderer)
	{
		return;
	}

	if (m_hVertexBuffer)
	{
		m_pRenderer->DestroyBuffer(m_hVertexBuffer);
		m_hVertexBuffer = 0;
	}

	if (m_hIndexBuffer)
	{
		m_pRenderer->DestroyBuffer(m_hIndexBuffer);
		m_hIndexBuffer = 0;
	}
}

void CModel::CalculateBounds()
{
	if (m_HasBoundsOverride)
	{
		return;
	}

	uint32 stride = m_Layout.GetStride();
	uint32 floatsPerVertex = (stride > 0) ? (stride / sizeof(float32)) : 3;
	int32 vertexCount = (floatsPerVertex > 0)
		? (m_Vertices.Count() / static_cast<int32>(floatsPerVertex))
		: 0;

	uint32 positionOffset = 0;
	uint32 positionComponents = 3;
	const CUtlVector<VertexAttribute_t>& attributes = m_Layout.GetAttributes();
	for (int32 i = 0; i < attributes.Count(); i++)
	{
		const VertexAttribute_t& attribute = attributes[i];
		if (attribute.m_VertexSemantic != VertexSemantic_t::Position)
		{
			continue;
		}

		positionOffset = attribute.m_Offset / sizeof(float32);
		switch (attribute.m_Format)
		{
			case VertexFormat_t::Float:
				positionComponents = 1;

				break;
			case VertexFormat_t::Float2:
				positionComponents = 2;

				break;
			case VertexFormat_t::Float3:
				positionComponents = 3;

				break;
			case VertexFormat_t::Float4:
				positionComponents = 4;

				break;
			default:
				positionComponents = 0;

				break;
		}

		break;
	}

	if (vertexCount <= 0 || positionComponents == 0 ||
		positionOffset + positionComponents > floatsPerVertex)
	{
		return;
	}

	CVector3 minPos(
		m_Vertices[positionOffset],
		positionComponents > 1 ? m_Vertices[positionOffset + 1] : 0.0f,
		positionComponents > 2 ? m_Vertices[positionOffset + 2] : 0.0f);
	CVector3 maxPos = minPos;

	for (int32 i = 1; i < vertexCount; i++)
	{
		int32 base = i * static_cast<int32>(floatsPerVertex)
			+ static_cast<int32>(positionOffset);
		float32 x = m_Vertices[base];
		float32 y = positionComponents > 1 ? m_Vertices[base + 1] : 0.0f;
		float32 z = positionComponents > 2 ? m_Vertices[base + 2] : 0.0f;

		if (x < minPos.m_X)
		{
			minPos.m_X = x;
		}
		if (y < minPos.m_Y)
		{
			minPos.m_Y = y;
		}
		if (z < minPos.m_Z)
		{
			minPos.m_Z = z;
		}
		if (x > maxPos.m_X)
		{
			maxPos.m_X = x;
		}
		if (y > maxPos.m_Y)
		{
			maxPos.m_Y = y;
		}
		if (z > maxPos.m_Z)
		{
			maxPos.m_Z = z;
		}
	}

	m_AABBCenter = CVector3(
		(minPos.m_X + maxPos.m_X) * 0.5f,
		(minPos.m_Y + maxPos.m_Y) * 0.5f,
		(minPos.m_Z + maxPos.m_Z) * 0.5f);
	m_AABBExtent = CVector3(
		(maxPos.m_X - minPos.m_X) * 0.5f,
		(maxPos.m_Y - minPos.m_Y) * 0.5f,
		(maxPos.m_Z - minPos.m_Z) * 0.5f);
}