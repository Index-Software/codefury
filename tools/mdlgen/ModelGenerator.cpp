//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ModelGenerator.h"
#include "renderer/model/ModelData.h"
#include "renderer/model/ModelSerializer.h"
#include "tools/common/FileIO.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CGLTF_IMPLEMENTATION
#include "cgltf/cgltf.h"
#include "meshoptimizer/src/meshoptimizer.h"

static const uint32 s_InvalidVertex = 0xffffffff;
static const uint32 s_MaxChunkVertices = 65535;
static const float32 s_MaxHalfFloat = 65504.0f;
static const uint32 s_MaxCardTriangles = 8;
static const float32 s_MaxCardScale = 2.2f;

struct GeneratedVertex_t
{
	float32 m_Position[3];
	int16 m_Normal[4];
	uint16 m_UV[2];
	uint8 m_Color[4];
	int16 m_Tangent[4];
};

static_assert(
	sizeof(GeneratedVertex_t) == s_ModelStaticTangentStride,
	"Vertex stride");
static_assert(offsetof(GeneratedVertex_t, m_Normal) == 12, "Normal offset");
static_assert(offsetof(GeneratedVertex_t, m_UV) == 20, "UV offset");
static_assert(offsetof(GeneratedVertex_t, m_Color) == 24, "Color offset");
static_assert(offsetof(GeneratedVertex_t, m_Tangent) == 28, "Tangent offset");

struct StoredPrimitive_t
{
	CUtlVector<GeneratedVertex_t> m_Vertices;
	CUtlVector<uint32> m_Indices;
	uint16 m_MaterialSlot;

	StoredPrimitive_t() :
		m_MaterialSlot(0)
	{
	}
};

struct GenerateContext_t
{
	ModelData_t m_Model;
	CFixedString m_Error;
	CUtlVector<StoredPrimitive_t> m_Primitives;
	bool m_StorePrimitives;
	bool m_GenerateTangents;
	bool m_GenerateWindWeights;
	bool m_MergeMaterialPrimitives;
	bool m_StripSkinning;
	bool m_StripMorphs;

	GenerateContext_t() :
		m_StorePrimitives(false),
		m_GenerateTangents(false),
		m_GenerateWindWeights(false),
		m_MergeMaterialPrimitives(false),
		m_StripSkinning(false),
		m_StripMorphs(false)
	{
	}
};

struct Chunk_t
{
	CUtlVector<uint32> m_Remap;
	CUtlVector<uint32> m_OldVertices;
	CUtlVector<uint16> m_Indices;
};

struct CgltfDataGuard_t
{
	cgltf_data* m_pData;

	CgltfDataGuard_t() :
		m_pData(CF_NULL)
	{
	}

	~CgltfDataGuard_t()
	{
		if (m_pData)
		{
			cgltf_free(m_pData);
		}
	}
};

static bool Fail(GenerateContext_t& context, const char* pReason)
{
	context.m_Error = pReason;

	return false;
}

static bool FailNode(
	GenerateContext_t& context,
	const cgltf_node* pNode,
	const char* pReason)
{
	char buffer[384];
	snprintf(
		buffer,
		sizeof(buffer),
		"node %s: %s",
		pNode && pNode->name && pNode->name[0] ? pNode->name : "<unnamed>",
		pReason);
	context.m_Error = buffer;

	return false;
}

static bool FailResult(
	GenerateContext_t& context,
	const char* pOperation,
	cgltf_result result)
{
	char buffer[128];
	snprintf(buffer, sizeof(buffer), "%s (%d)", pOperation, int(result));
	context.m_Error = buffer;

	return false;
}

static bool ReturnError(GenerateContext_t& context, CFixedString& outError)
{
	outError = context.m_Error;

	return false;
}

static bool ReadFloats(
	const cgltf_accessor* pAccessor,
	int32 components,
	CUtlVector<float32>& outValues)
{
	if (!pAccessor ||
		cgltf_num_components(pAccessor->type) != size_t(components) ||
		pAccessor->count > size_t(0x7fffffff / components))
	{
		return false;
	}

	outValues.SetCount(int32(pAccessor->count) * components);

	return cgltf_accessor_unpack_floats(
		pAccessor,
		outValues.Base(),
		size_t(outValues.Count())) == size_t(outValues.Count());
}

static bool BuildNormalMatrix(
	const float32* pMatrix,
	float32* pOutNormalMatrix,
	bool& outIsMirrored)
{
	const float32 a00 = pMatrix[0];
	const float32 a01 = pMatrix[4];
	const float32 a02 = pMatrix[8];
	const float32 a10 = pMatrix[1];
	const float32 a11 = pMatrix[5];
	const float32 a12 = pMatrix[9];
	const float32 a20 = pMatrix[2];
	const float32 a21 = pMatrix[6];
	const float32 a22 = pMatrix[10];

	const float32 c00 = a11 * a22 - a12 * a21;
	const float32 c01 = a02 * a21 - a01 * a22;
	const float32 c02 = a01 * a12 - a02 * a11;
	const float32 determinant = a00 * c00 + a10 * c01 + a20 * c02;
	if (!IsFinite(determinant) || fabsf(determinant) <= 1e-20f)
	{
		return false;
	}

	outIsMirrored = determinant < 0.0f;

	const float32 inverseDeterminant = 1.0f / determinant;
	pOutNormalMatrix[0] = c00 * inverseDeterminant;
	pOutNormalMatrix[1] = c01 * inverseDeterminant;
	pOutNormalMatrix[2] = c02 * inverseDeterminant;
	pOutNormalMatrix[3] = (a12 * a20 - a10 * a22) * inverseDeterminant;
	pOutNormalMatrix[4] = (a00 * a22 - a02 * a20) * inverseDeterminant;
	pOutNormalMatrix[5] = (a02 * a10 - a00 * a12) * inverseDeterminant;
	pOutNormalMatrix[6] = (a10 * a21 - a11 * a20) * inverseDeterminant;
	pOutNormalMatrix[7] = (a01 * a20 - a00 * a21) * inverseDeterminant;
	pOutNormalMatrix[8] = (a00 * a11 - a01 * a10) * inverseDeterminant;

	return true;
}

static void TransformPosition(
	const float32* pMatrix,
	const float32* pPosition,
	float32* pOutPosition)
{
	pOutPosition[0] = pMatrix[0] * pPosition[0] +
		pMatrix[4] * pPosition[1] + pMatrix[8] * pPosition[2] + pMatrix[12];
	pOutPosition[1] = pMatrix[1] * pPosition[0] +
		pMatrix[5] * pPosition[1] + pMatrix[9] * pPosition[2] + pMatrix[13];
	pOutPosition[2] = pMatrix[2] * pPosition[0] +
		pMatrix[6] * pPosition[1] + pMatrix[10] * pPosition[2] + pMatrix[14];
}

static void TransformNormal(
	const float32* pMatrix,
	const float32* pNormal,
	float32* pOutNormal)
{
	const float32 x = pMatrix[0] * pNormal[0] +
		pMatrix[3] * pNormal[1] + pMatrix[6] * pNormal[2];
	const float32 y = pMatrix[1] * pNormal[0] +
		pMatrix[4] * pNormal[1] + pMatrix[7] * pNormal[2];
	const float32 z = pMatrix[2] * pNormal[0] +
		pMatrix[5] * pNormal[1] + pMatrix[8] * pNormal[2];
	const float32 lengthSq = x * x + y * y + z * z;
	if (lengthSq > 0.0f && IsFinite(lengthSq))
	{
		const float32 inverseLength = 1.0f / sqrtf(lengthSq);
		pOutNormal[0] = x * inverseLength;
		pOutNormal[1] = y * inverseLength;
		pOutNormal[2] = z * inverseLength;
	}
	else
	{
		pOutNormal[0] = 0.0f;
		pOutNormal[1] = 1.0f;
		pOutNormal[2] = 0.0f;
	}
}

static uint8 PackColor(float32 value)
{
	value = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);

	return uint8(value * 255.0f + 0.5f);
}

static uint8 PackColorSRGB(float32 value)
{
	value = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
	value = value <= 0.0031308f
		? value * 12.92f
		: 1.055f * powf(value, 1.0f / 2.4f) - 0.055f;

	return PackColor(value);
}

static int16 PackNormal(float32 value)
{
	value = value < -1.0f ? -1.0f : (value > 1.0f ? 1.0f : value);

	return int16(meshopt_quantizeSnorm(value, 16));
}

static float32 LengthSquared3(const float32* pValue)
{
	return pValue[0] * pValue[0] +
		pValue[1] * pValue[1] +
		pValue[2] * pValue[2];
}

static void Normalize3(float32* pValue)
{
	const float32 lengthSq = LengthSquared3(pValue);
	if (lengthSq > 0.0f && IsFinite(lengthSq))
	{
		const float32 inverseLength = 1.0f / sqrtf(lengthSq);
		pValue[0] *= inverseLength;
		pValue[1] *= inverseLength;
		pValue[2] *= inverseLength;
	}
}

static void FallbackTangent(
	const float32* pNormal,
	float32* pOutTangent)
{
	float32 axis[3] = { 1.0f, 0.0f, 0.0f };
	const float32 ax = fabsf(pNormal[0]);
	const float32 ay = fabsf(pNormal[1]);
	const float32 az = fabsf(pNormal[2]);
	if (ay <= ax && ay <= az)
	{
		axis[0] = 0.0f;
		axis[1] = 1.0f;
	}
	else if (az <= ax && az <= ay)
	{
		axis[2] = 1.0f;
	}

	pOutTangent[0] = pNormal[1] * axis[2] - pNormal[2] * axis[1];
	pOutTangent[1] = pNormal[2] * axis[0] - pNormal[0] * axis[2];
	pOutTangent[2] = pNormal[0] * axis[1] - pNormal[1] * axis[0];
	Normalize3(pOutTangent);
}

static void OrthogonalizeTangent(
	const float32* pNormal,
	const float32* pTangent,
	float32* pOutTangent)
{
	const float32 dot = pNormal[0] * pTangent[0] +
		pNormal[1] * pTangent[1] +
		pNormal[2] * pTangent[2];
	pOutTangent[0] = pTangent[0] - pNormal[0] * dot;
	pOutTangent[1] = pTangent[1] - pNormal[1] * dot;
	pOutTangent[2] = pTangent[2] - pNormal[2] * dot;
	if (LengthSquared3(pOutTangent) <= 1e-12f)
	{
		FallbackTangent(pNormal, pOutTangent);

		return;
	}

	Normalize3(pOutTangent);
}

static void GetBaseColor(
	const cgltf_material* pMaterial,
	float32* pOutColor)
{
	for (int32 i = 0; i < 4; i++)
	{
		pOutColor[i] = 1.0f;
	}

	if (!pMaterial)
	{
		return;
	}

	if (pMaterial->has_pbr_metallic_roughness)
	{
		for (int32 i = 0; i < 4; i++)
		{
			pOutColor[i] =
				pMaterial->pbr_metallic_roughness.base_color_factor[i];
		}
	}
	else if (pMaterial->has_pbr_specular_glossiness)
	{
		for (int32 i = 0; i < 4; i++)
		{
			pOutColor[i] = pMaterial->pbr_specular_glossiness.diffuse_factor[i];
		}
	}
}

static bool GetMaterialSlot(
	GenerateContext_t& context,
	const cgltf_material* pMaterial,
	uint16& outSlot)
{
	const char* pName = pMaterial && pMaterial->name ? pMaterial->name : "";
	for (int32 i = 0; i < context.m_Model.m_Materials.Count(); i++)
	{
		if (context.m_Model.m_Materials[i] == pName)
		{
			outSlot = uint16(i);

			return true;
		}
	}

	if (context.m_Model.m_Materials.Count() >= 65535)
	{
		return Fail(context, "too many materials");
	}

	outSlot = uint16(context.m_Model.m_Materials.Count());
	context.m_Model.m_Materials.AddToTail(CFixedString(pName));

	return true;
}

static void OptimizePrimitive(
	CUtlVector<GeneratedVertex_t>& vertices,
	CUtlVector<uint32>& indices)
{
	CUtlVector<uint32> remap;
	remap.SetCount(vertices.Count());
	const size_t uniqueCount = meshopt_generateVertexRemap(
		remap.Base(),
		indices.Base(),
		size_t(indices.Count()),
		vertices.Base(),
		size_t(vertices.Count()),
		sizeof(GeneratedVertex_t));

	CUtlVector<GeneratedVertex_t> welded;
	welded.SetCount(int32(uniqueCount));
	meshopt_remapVertexBuffer(
		welded.Base(),
		vertices.Base(),
		size_t(vertices.Count()),
		sizeof(GeneratedVertex_t),
		remap.Base());

	CUtlVector<uint32> remappedIndices;
	remappedIndices.SetCount(indices.Count());
	meshopt_remapIndexBuffer(
		remappedIndices.Base(),
		indices.Base(),
		size_t(indices.Count()),
		remap.Base());

	CUtlVector<uint32> cacheIndices;
	cacheIndices.SetCount(indices.Count());
	meshopt_optimizeVertexCache(
		cacheIndices.Base(),
		remappedIndices.Base(),
		size_t(remappedIndices.Count()),
		uniqueCount);

	CUtlVector<uint32> overdrawIndices;
	overdrawIndices.SetCount(indices.Count());
	meshopt_optimizeOverdraw(
		overdrawIndices.Base(),
		cacheIndices.Base(),
		size_t(cacheIndices.Count()),
		&welded[0].m_Position[0],
		uniqueCount,
		sizeof(GeneratedVertex_t),
		1.05f);

	CUtlVector<GeneratedVertex_t> fetched;
	fetched.SetCount(int32(uniqueCount));
	const size_t fetchedCount = meshopt_optimizeVertexFetch(
		fetched.Base(),
		overdrawIndices.Base(),
		size_t(overdrawIndices.Count()),
		welded.Base(),
		uniqueCount,
		sizeof(GeneratedVertex_t));
	fetched.SetCount(int32(fetchedCount));

	vertices = fetched;
	indices = overdrawIndices;
}

static float32 DequantizeSnorm16(int16 value)
{
	const float32 result = float32(value) / 32767.0f;

	return result < -1.0f ? -1.0f : (result > 1.0f ? 1.0f : result);
}

static uint32 FindIslandRoot(CUtlVector<uint32>& parents, uint32 vertex)
{
	while (parents[int32(vertex)] != vertex)
	{
		const uint32 parent = parents[int32(vertex)];
		parents[int32(vertex)] = parents[int32(parent)];
		vertex = parents[int32(vertex)];
	}

	return vertex;
}

static uint32 HashIsland(uint32 value)
{
	value ^= value >> 16;
	value *= 0x7feb352d;
	value ^= value >> 15;
	value *= 0x846ca68b;

	return value ^ (value >> 16);
}

static bool PruneCards(
	const StoredPrimitive_t& primitive,
	float32 ratio,
	CUtlVector<GeneratedVertex_t>& outVertices,
	CUtlVector<uint32>& outIndices)
{
	const int32 vertexCount = primitive.m_Vertices.Count();
	const int32 indexCount = primitive.m_Indices.Count();
	CUtlVector<uint32> parents;
	parents.SetCount(vertexCount);
	for (int32 i = 0; i < vertexCount; i++)
	{
		parents[i] = uint32(i);
	}

	for (int32 i = 0; i + 2 < indexCount; i += 3)
	{
		const uint32 root = FindIslandRoot(parents, primitive.m_Indices[i]);
		parents[int32(FindIslandRoot(parents, primitive.m_Indices[i + 1]))] = root;
		parents[int32(FindIslandRoot(parents, primitive.m_Indices[i + 2]))] = root;
	}

	CUtlVector<uint32> islands;
	islands.SetCount(vertexCount);
	CUtlVector<uint32> sizes;
	CUtlVector<float32> centers;
	for (int32 i = 0; i < vertexCount; i++)
	{
		islands[i] = s_InvalidVertex;
	}

	for (int32 i = 0; i < vertexCount; i++)
	{
		const int32 root = int32(FindIslandRoot(parents, uint32(i)));
		if (islands[root] == s_InvalidVertex)
		{
			islands[root] = uint32(sizes.Count());
			sizes.AddToTail(0);
			for (int32 axis = 0; axis < 3; axis++)
			{
				centers.AddToTail(0.0f);
			}
		}

		const int32 island = int32(islands[root]);
		islands[i] = uint32(island);
		sizes[island]++;
		for (int32 axis = 0; axis < 3; axis++)
		{
			centers[island * 3 + axis] +=
				primitive.m_Vertices[i].m_Position[axis];
		}
	}

	const int32 islandCount = sizes.Count();
	if (islandCount == 0 ||
		uint32(indexCount / 3) > uint32(islandCount) * s_MaxCardTriangles)
	{
		return false;
	}

	const uint32 threshold = uint32(float64(ratio) * 4294967295.0);
	const float32 wantedScale = sqrtf(1.0f / ratio);
	const float32 scale =
		wantedScale < s_MaxCardScale ? wantedScale : s_MaxCardScale;
	outVertices = primitive.m_Vertices;
	for (int32 i = 0; i < vertexCount; i++)
	{
		const int32 island = int32(islands[i]);
		for (int32 axis = 0; axis < 3; axis++)
		{
			const float32 center =
				centers[island * 3 + axis] / float32(sizes[island]);
			float32& position = outVertices[i].m_Position[axis];
			position = center + (position - center) * scale;
		}
	}

	outIndices.RemoveAll();
	for (int32 i = 0; i + 2 < indexCount; i += 3)
	{
		const uint32 island = islands[int32(primitive.m_Indices[i])];
		if (HashIsland(island + 1) > threshold)
		{
			continue;
		}

		outIndices.AddToTail(primitive.m_Indices[i]);
		outIndices.AddToTail(primitive.m_Indices[i + 1]);
		outIndices.AddToTail(primitive.m_Indices[i + 2]);
	}

	return true;
}

static bool SimplifyPrimitive(
	const StoredPrimitive_t& primitive,
	float32 ratio,
	ModelLodMode_t::Enum mode,
	CUtlVector<GeneratedVertex_t>& outVertices,
	CUtlVector<uint32>& outIndices)
{
	outVertices.RemoveAll();
	outIndices.RemoveAll();
	if (primitive.m_Indices.IsEmpty() ||
		primitive.m_Vertices.IsEmpty())
	{
		return true;
	}

	const float32 targetTriangles = floorf(
		ratio * float32(primitive.m_Indices.Count()) / 3.0f + 0.5f);
	const size_t targetIndexCount = size_t(targetTriangles) * 3;
	if (targetIndexCount == 0)
	{
		return true;
	}

	if (mode == ModelLodMode_t::Foliage &&
		PruneCards(primitive, ratio, outVertices, outIndices))
	{
		return true;
	}

	CUtlVector<uint32> destination;
	destination.SetCount(primitive.m_Indices.Count());
	const float32* pPositions = &primitive.m_Vertices[0].m_Position[0];
	size_t resultCount = 0;
	if (mode == ModelLodMode_t::Sloppy)
	{
		resultCount = meshopt_simplifySloppy(
			destination.Base(),
			primitive.m_Indices.Base(),
			size_t(primitive.m_Indices.Count()),
			pPositions,
			size_t(primitive.m_Vertices.Count()),
			sizeof(GeneratedVertex_t),
			CF_NULL,
			targetIndexCount,
			1.0f,
			CF_NULL);
	}
	else
	{
		CUtlVector<float32> attributes;
		attributes.SetCount(primitive.m_Vertices.Count() * 5);
		for (int32 i = 0; i < primitive.m_Vertices.Count(); i++)
		{
			const GeneratedVertex_t& vertex = primitive.m_Vertices[i];
			float32* pAttribute = &attributes[i * 5];
			pAttribute[0] = DequantizeSnorm16(vertex.m_Normal[0]);
			pAttribute[1] = DequantizeSnorm16(vertex.m_Normal[1]);
			pAttribute[2] = DequantizeSnorm16(vertex.m_Normal[2]);
			pAttribute[3] = meshopt_dequantizeHalf(vertex.m_UV[0]);
			pAttribute[4] = meshopt_dequantizeHalf(vertex.m_UV[1]);
		}

		const float32 weights[5] = { 0.5f, 0.5f, 0.5f, 1.0f, 1.0f };
		const bool canPrune = mode == ModelLodMode_t::Prune ||
			mode == ModelLodMode_t::Foliage;
		const unsigned int simplifyOptions =
			canPrune ? meshopt_SimplifyPrune : 0;
		resultCount = meshopt_simplifyWithAttributes(
			destination.Base(),
			primitive.m_Indices.Base(),
			size_t(primitive.m_Indices.Count()),
			pPositions,
			size_t(primitive.m_Vertices.Count()),
			sizeof(GeneratedVertex_t),
			attributes.Base(),
			sizeof(float32) * 5,
			weights,
			5,
			CF_NULL,
			targetIndexCount,
			1.0f,
			simplifyOptions,
			CF_NULL);
	}

	resultCount -= resultCount % 3;
	destination.SetCount(int32(resultCount));
	outVertices = primitive.m_Vertices;
	outIndices = destination;

	return true;
}

static void WriteUint16(uint8* pData, uint16 value)
{
	pData[0] = uint8(value);
	pData[1] = uint8(value >> 8);
}

static void WriteUint32(uint8* pData, uint32 value)
{
	pData[0] = uint8(value);
	pData[1] = uint8(value >> 8);
	pData[2] = uint8(value >> 16);
	pData[3] = uint8(value >> 24);
}

static uint32 ReadUint32(const uint8* pData)
{
	return uint32(pData[0]) |
		(uint32(pData[1]) << 8) |
		(uint32(pData[2]) << 16) |
		(uint32(pData[3]) << 24);
}

static void AppendVertex(ModelData_t& model, const GeneratedVertex_t& vertex)
{
	const int32 offset = model.m_Vertices.Count();
	model.m_Vertices.SetCount(offset + model.m_VertexStride);
	uint8* pData = model.m_Vertices.Base() + offset;
	for (int32 i = 0; i < 3; i++)
	{
		uint32 bits;
		memcpy(&bits, &vertex.m_Position[i], sizeof(bits));
		WriteUint32(pData + i * 4, bits);
	}

	for (int32 i = 0; i < 4; i++)
	{
		WriteUint16(pData + 12 + i * 2, uint16(vertex.m_Normal[i]));
	}

	WriteUint16(pData + 20, vertex.m_UV[0]);
	WriteUint16(pData + 22, vertex.m_UV[1]);

	for (int32 i = 0; i < 4; i++)
	{
		pData[24 + i] = vertex.m_Color[i];
	}

	if (model.m_VertexLayout == ModelVertexLayout_t::StaticTangent)
	{
		for (int32 i = 0; i < 4; i++)
		{
			WriteUint16(pData + 28 + i * 2, uint16(vertex.m_Tangent[i]));
		}
	}
}

static void AppendIndex(ModelData_t& model, uint16 index)
{
	const int32 offset = model.m_Indices.Count();
	model.m_Indices.SetCount(offset + 2);
	WriteUint16(model.m_Indices.Base() + offset, index);
}

static void ReadPosition(
	const ModelData_t& model,
	uint32 vertex,
	float32* pOutPosition)
{
	const uint8* pData = model.m_Vertices.Base() + vertex * model.m_VertexStride;
	for (int32 i = 0; i < 3; i++)
	{
		const uint32 bits = ReadUint32(pData + i * 4);
		memcpy(&pOutPosition[i], &bits, sizeof(bits));
	}
}

static void UpdateBounds(
	const GeneratedVertex_t& vertex,
	CVector3& outMinPosition,
	CVector3& outMaxPosition)
{
	const float32* pPosition = vertex.m_Position;
	for (int32 i = 0; i < 3; i++)
	{
		float32& minComponent = outMinPosition[i];
		float32& maxComponent = outMaxPosition[i];
		if (pPosition[i] < minComponent)
		{
			minComponent = pPosition[i];
		}
		if (pPosition[i] > maxComponent)
		{
			maxComponent = pPosition[i];
		}
	}
}

static void ResetChunk(Chunk_t& chunk)
{
	chunk.m_OldVertices.RemoveAll();
	chunk.m_Indices.RemoveAll();
	for (int32 i = 0; i < chunk.m_Remap.Count(); i++)
	{
		chunk.m_Remap[i] = s_InvalidVertex;
	}
}

static bool EmitChunk(
	GenerateContext_t& context,
	const CUtlVector<GeneratedVertex_t>& vertices,
	Chunk_t& chunk,
	uint16 materialSlot)
{
	if (chunk.m_Indices.IsEmpty())
	{
		return true;
	}

	ModelData_t& model = context.m_Model;
	if (model.m_SubMeshes.Count() >= 65535)
	{
		return Fail(context, "too many submeshes");
	}
	if (model.m_Vertices.Count() >
		0x7fffffff - chunk.m_OldVertices.Count() * model.m_VertexStride)
	{
		return Fail(context, "vertex data is too large");
	}
	if (model.m_Indices.Count() > 0x7fffffff - chunk.m_Indices.Count() * 2)
	{
		return Fail(context, "index data is too large");
	}

	ModelSubMeshData_t subMesh;
	subMesh.m_FirstIndex = model.GetIndexCount();
	subMesh.m_IndexCount = uint32(chunk.m_Indices.Count());
	subMesh.m_BaseVertex = model.GetVertexCount();
	subMesh.m_VertexCount = uint32(chunk.m_OldVertices.Count());
	subMesh.m_Material = materialSlot;

	const GeneratedVertex_t& first = vertices[chunk.m_OldVertices[0]];
	for (int32 i = 0; i < 3; i++)
	{
		subMesh.m_Center[i] = first.m_Position[i];
		subMesh.m_Extent[i] = first.m_Position[i];
	}

	for (int32 i = 0; i < chunk.m_OldVertices.Count(); i++)
	{
		const GeneratedVertex_t& vertex = vertices[chunk.m_OldVertices[i]];
		UpdateBounds(vertex, subMesh.m_Center, subMesh.m_Extent);
		AppendVertex(model, vertex);
	}

	for (int32 i = 0; i < chunk.m_Indices.Count(); i++)
	{
		AppendIndex(model, chunk.m_Indices[i]);
	}

	for (int32 i = 0; i < 3; i++)
	{
		const float32 minPosition = subMesh.m_Center[i];
		const float32 maxPosition = subMesh.m_Extent[i];
		subMesh.m_Center[i] = (minPosition + maxPosition) * 0.5f;
		subMesh.m_Extent[i] = (maxPosition - minPosition) * 0.5f;
	}

	model.m_SubMeshes.AddToTail(subMesh);
	ResetChunk(chunk);

	return true;
}

static bool EmitPrimitive(
	GenerateContext_t& context,
	const CUtlVector<GeneratedVertex_t>& vertices,
	const CUtlVector<uint32>& indices,
	uint16 materialSlot)
{
	Chunk_t chunk;
	chunk.m_Remap.SetCount(vertices.Count());
	ResetChunk(chunk);

	for (int32 i = 0; i < indices.Count(); i += 3)
	{
		int32 newCount = 0;
		for (int32 j = 0; j < 3; j++)
		{
			const uint32 vertex = indices[i + j];
			if (chunk.m_Remap[vertex] != s_InvalidVertex)
			{
				continue;
			}

			bool isEarlier = false;
			for (int32 k = 0; k < j; k++)
			{
				isEarlier = isEarlier || indices[i + k] == vertex;
			}
			if (!isEarlier)
			{
				newCount++;
			}
		}

		const int32 maxVertices = int32(s_MaxChunkVertices);
		if (chunk.m_OldVertices.Count() + newCount > maxVertices &&
			!EmitChunk(context, vertices, chunk, materialSlot))
		{
			return false;
		}

		for (int32 j = 0; j < 3; j++)
		{
			const uint32 oldVertex = indices[i + j];
			if (chunk.m_Remap[oldVertex] == s_InvalidVertex)
			{
				chunk.m_Remap[oldVertex] = uint32(chunk.m_OldVertices.Count());
				chunk.m_OldVertices.AddToTail(oldVertex);
			}
			chunk.m_Indices.AddToTail(uint16(chunk.m_Remap[oldVertex]));
		}
	}

	return EmitChunk(context, vertices, chunk, materialSlot);
}

static bool MergeMaterialPrimitives(GenerateContext_t& context)
{
	CUtlVector<StoredPrimitive_t> merged;
	for (int32 i = 0; i < context.m_Primitives.Count(); i++)
	{
		const StoredPrimitive_t& primitive = context.m_Primitives[i];
		int32 target = -1;
		for (int32 j = 0; j < merged.Count(); j++)
		{
			if (merged[j].m_MaterialSlot == primitive.m_MaterialSlot)
			{
				target = j;

				break;
			}
		}
		if (target < 0)
		{
			merged.AddToTail(primitive);

			continue;
		}

		StoredPrimitive_t& destination = merged[target];
		const uint32 vertexOffset = uint32(destination.m_Vertices.Count());
		for (int32 j = 0; j < primitive.m_Vertices.Count(); j++)
		{
			destination.m_Vertices.AddToTail(primitive.m_Vertices[j]);
		}
		for (int32 j = 0; j < primitive.m_Indices.Count(); j++)
		{
			destination.m_Indices.AddToTail(
				primitive.m_Indices[j] + vertexOffset);
		}
	}

	context.m_Primitives = merged;
	for (int32 i = 0; i < context.m_Primitives.Count(); i++)
	{
		const StoredPrimitive_t& primitive = context.m_Primitives[i];
		if (!EmitPrimitive(
			context,
			primitive.m_Vertices,
			primitive.m_Indices,
			primitive.m_MaterialSlot))
		{
			return false;
		}
	}

	return true;
}

static bool GenerateLod(
	const GenerateContext_t& baseContext,
	float32 ratio,
	ModelLodMode_t::Enum mode,
	ModelData_t& outModel,
	CFixedString& outError)
{
	GenerateContext_t context;
	context.m_StorePrimitives = false;
	context.m_GenerateTangents = baseContext.m_GenerateTangents;
	context.m_Model.m_VertexLayout = baseContext.m_Model.m_VertexLayout;
	context.m_Model.m_VertexStride = baseContext.m_Model.m_VertexStride;
	context.m_Model.m_Materials = baseContext.m_Model.m_Materials;
	for (int32 i = 0; i < baseContext.m_Primitives.Count(); i++)
	{
		const StoredPrimitive_t& primitive = baseContext.m_Primitives[i];
		CUtlVector<GeneratedVertex_t> vertices;
		CUtlVector<uint32> indices;
		if (!SimplifyPrimitive(primitive, ratio, mode, vertices, indices) ||
			indices.IsEmpty())
		{
			continue;
		}

		OptimizePrimitive(vertices, indices);
		if (indices.IsEmpty() ||
			!EmitPrimitive(context, vertices, indices, primitive.m_MaterialSlot))
		{
			outError = context.m_Error;

			return false;
		}
	}

	outModel = context.m_Model;

	return true;
}

static void ComputeTangents(
	CUtlVector<GeneratedVertex_t>& vertices,
	CUtlVector<uint32>& indices)
{
	const int32 vertexCount = vertices.Count();
	const int32 triangleCount = indices.Count() / 3;

	CUtlVector<float32> triangleTangents;
	triangleTangents.SetCount(triangleCount * 3);
	CUtlVector<float32> triangleSigns;
	triangleSigns.SetCount(triangleCount);
	CUtlVector<uint8> triangleValid;
	triangleValid.SetCount(triangleCount);
	CUtlVector<uint8> hasPositive;
	hasPositive.SetCount(vertexCount);
	CUtlVector<uint8> hasNegative;
	hasNegative.SetCount(vertexCount);
	for (int32 i = 0; i < vertexCount; i++)
	{
		hasPositive[i] = 0;
		hasNegative[i] = 0;
	}

	for (int32 t = 0; t < triangleCount; t++)
	{
		const uint32 index0 = indices[t * 3];
		const uint32 index1 = indices[t * 3 + 1];
		const uint32 index2 = indices[t * 3 + 2];
		const float32* p0 = vertices[int32(index0)].m_Position;
		const float32* p1 = vertices[int32(index1)].m_Position;
		const float32* p2 = vertices[int32(index2)].m_Position;
		float32 edge1[3];
		float32 edge2[3];
		float32 uvDelta1[2];
		float32 uvDelta2[2];
		const uint16* pUV0 = vertices[int32(index0)].m_UV;
		const uint16* pUV1 = vertices[int32(index1)].m_UV;
		const uint16* pUV2 = vertices[int32(index2)].m_UV;
		for (int32 i = 0; i < 3; i++)
		{
			edge1[i] = p1[i] - p0[i];
			edge2[i] = p2[i] - p0[i];
		}
		uvDelta1[0] = meshopt_dequantizeHalf(pUV1[0]) -
			meshopt_dequantizeHalf(pUV0[0]);
		uvDelta1[1] = meshopt_dequantizeHalf(pUV1[1]) -
			meshopt_dequantizeHalf(pUV0[1]);
		uvDelta2[0] = meshopt_dequantizeHalf(pUV2[0]) -
			meshopt_dequantizeHalf(pUV0[0]);
		uvDelta2[1] = meshopt_dequantizeHalf(pUV2[1]) -
			meshopt_dequantizeHalf(pUV0[1]);

		const float32 determinant =
			uvDelta1[0] * uvDelta2[1] - uvDelta2[0] * uvDelta1[1];
		float32 tangent[3] = { 0.0f, 0.0f, 0.0f };
		float32 bitangent[3] = { 0.0f, 0.0f, 0.0f };
		bool isValid = fabsf(determinant) > 1e-12f;
		if (isValid)
		{
			const float32 inverseDeterminant = 1.0f / determinant;
			for (int32 i = 0; i < 3; i++)
			{
				tangent[i] = (edge1[i] * uvDelta2[1] -
					edge2[i] * uvDelta1[1]) * inverseDeterminant;
				bitangent[i] = (edge2[i] * uvDelta1[0] -
					edge1[i] * uvDelta2[0]) * inverseDeterminant;
			}
			isValid = LengthSquared3(tangent) > 1e-20f &&
				LengthSquared3(bitangent) > 1e-20f &&
				IsFinite(tangent[0]) && IsFinite(tangent[1]) &&
				IsFinite(tangent[2]) && IsFinite(bitangent[0]) &&
				IsFinite(bitangent[1]) && IsFinite(bitangent[2]);
		}

		float32 sign = 0.0f;
		if (isValid)
		{
			Normalize3(tangent);
			Normalize3(bitangent);
			float32 geometric[3];
			geometric[0] = edge1[1] * edge2[2] - edge1[2] * edge2[1];
			geometric[1] = edge1[2] * edge2[0] - edge1[0] * edge2[2];
			geometric[2] = edge1[0] * edge2[1] - edge1[1] * edge2[0];
			if (LengthSquared3(geometric) <= 1e-20f)
			{
				isValid = false;
			}
			else
			{
				const float32 crossX =
					tangent[1] * bitangent[2] - tangent[2] * bitangent[1];
				const float32 crossY =
					tangent[2] * bitangent[0] - tangent[0] * bitangent[2];
				const float32 crossZ =
					tangent[0] * bitangent[1] - tangent[1] * bitangent[0];
				const float32 handedness =
					crossX * geometric[0] +
					crossY * geometric[1] +
					crossZ * geometric[2];
				// glTF v grows down the image, normal map +Y points up it
				sign = handedness >= 0.0f ? -1.0f : 1.0f;
			}
		}

		triangleValid[t] = isValid ? 1 : 0;
		triangleSigns[t] = sign;
		for (int32 i = 0; i < 3; i++)
		{
			triangleTangents[t * 3 + i] = isValid ? tangent[i] : 0.0f;
		}

		const uint32 cornerIndices[3] = { index0, index1, index2 };
		for (int32 i = 0; i < 3; i++)
		{
			if (isValid && sign < 0.0f)
			{
				hasNegative[int32(cornerIndices[i])] = 1;
			}
			else
			{
				hasPositive[int32(cornerIndices[i])] = 1;
			}
		}
	}

	CUtlVector<int32> positiveMap;
	positiveMap.SetCount(vertexCount);
	CUtlVector<int32> negativeMap;
	negativeMap.SetCount(vertexCount);
	for (int32 i = 0; i < vertexCount; i++)
	{
		positiveMap[i] = -1;
		negativeMap[i] = -1;
	}

	CUtlVector<GeneratedVertex_t> expanded;
	CUtlVector<uint8> expandedIsNegative;
	for (int32 i = 0; i < vertexCount; i++)
	{
		if (hasPositive[i])
		{
			positiveMap[i] = expanded.Count();
			expanded.AddToTail(vertices[i]);
			expandedIsNegative.AddToTail(0);
		}
		if (hasNegative[i])
		{
			negativeMap[i] = expanded.Count();
			expanded.AddToTail(vertices[i]);
			expandedIsNegative.AddToTail(1);
		}
	}

	CUtlVector<uint32> remapped;
	remapped.SetCount(indices.Count());
	for (int32 t = 0; t < triangleCount; t++)
	{
		const bool isNegative = triangleValid[t] &&
			triangleSigns[t] < 0.0f;
		for (int32 i = 0; i < 3; i++)
		{
			const uint32 original = indices[t * 3 + i];
			const int32 mapped = isNegative
				? negativeMap[int32(original)]
				: positiveMap[int32(original)];
			remapped[t * 3 + i] = uint32(mapped);
		}
	}

	CUtlVector<float32> accumulated;
	accumulated.SetCount(expanded.Count() * 3);
	for (int32 i = 0; i < accumulated.Count(); i++)
	{
		accumulated[i] = 0.0f;
	}

	for (int32 t = 0; t < triangleCount; t++)
	{
		if (!triangleValid[t])
		{
			continue;
		}

		for (int32 i = 0; i < 3; i++)
		{
			const int32 expandedIndex = int32(remapped[t * 3 + i]);
			for (int32 axis = 0; axis < 3; axis++)
			{
				accumulated[expandedIndex * 3 + axis] +=
					triangleTangents[t * 3 + axis];
			}
		}
	}

	for (int32 i = 0; i < expanded.Count(); i++)
	{
		GeneratedVertex_t& vertex = expanded[i];
		float32 normal[3];
		normal[0] = DequantizeSnorm16(vertex.m_Normal[0]);
		normal[1] = DequantizeSnorm16(vertex.m_Normal[1]);
		normal[2] = DequantizeSnorm16(vertex.m_Normal[2]);
		float32 accumulatedTangent[3];
		accumulatedTangent[0] = accumulated[i * 3];
		accumulatedTangent[1] = accumulated[i * 3 + 1];
		accumulatedTangent[2] = accumulated[i * 3 + 2];
		float32 tangent[3];
		OrthogonalizeTangent(normal, accumulatedTangent, tangent);
		vertex.m_Tangent[0] = PackNormal(tangent[0]);
		vertex.m_Tangent[1] = PackNormal(tangent[1]);
		vertex.m_Tangent[2] = PackNormal(tangent[2]);
		vertex.m_Tangent[3] = PackNormal(
			expandedIsNegative[i] ? -1.0f : 1.0f);
	}

	vertices = expanded;
	indices = remapped;
}

static bool GeneratePrimitive(
	GenerateContext_t& context,
	const cgltf_node* pNode,
	const cgltf_primitive& primitive,
	const float32* pWorldMatrix,
	const float32* pNormalMatrix,
	bool isMirrored)
{
	if (primitive.type != cgltf_primitive_type_triangles)
	{
		return FailNode(
			context,
			pNode,
			"only triangle primitives are supported");
	}
	if (primitive.targets_count != 0 && !context.m_StripMorphs)
	{
		return FailNode(context, pNode, "morph targets are not supported");
	}
	if (primitive.has_draco_mesh_compression)
	{
		return FailNode(context, pNode, "Draco compression is not supported");
	}

	const cgltf_accessor* pPositions = cgltf_find_accessor(
		&primitive,
		cgltf_attribute_type_position,
		0);
	if (!pPositions || pPositions->count == 0)
	{
		return FailNode(context, pNode, "primitive has no positions");
	}

	CUtlVector<float32> positions;
	if (!ReadFloats(pPositions, 3, positions))
	{
		return FailNode(context, pNode, "positions must be VEC3");
	}

	const cgltf_accessor* pNormals = cgltf_find_accessor(
		&primitive,
		cgltf_attribute_type_normal,
		0);
	CUtlVector<float32> normals;
	if (pNormals &&
		(!ReadFloats(pNormals, 3, normals) ||
			normals.Count() != positions.Count()))
	{
		return FailNode(context, pNode, "normals must match position count");
	}

	const cgltf_accessor* pUVs = cgltf_find_accessor(
		&primitive,
		cgltf_attribute_type_texcoord,
		0);
	CUtlVector<float32> uvs;
	if (pUVs &&
		(!ReadFloats(pUVs, 2, uvs) ||
		uvs.Count() != int32(pPositions->count) * 2))
	{
		return FailNode(context, pNode, "UVs must be VEC2 and match positions");
	}

	const cgltf_accessor* pColors = cgltf_find_accessor(
		&primitive,
		cgltf_attribute_type_color,
		0);
	CUtlVector<float32> colors;
	int32 colorComponents = 4;
	if (pColors)
	{
		colorComponents = int32(cgltf_num_components(pColors->type));
		if ((colorComponents != 3 && colorComponents != 4) ||
			!ReadFloats(pColors, colorComponents, colors) ||
			colors.Count() != int32(pPositions->count) * colorComponents)
		{
			return FailNode(context, pNode, "colors must be VEC3 or VEC4");
		}
	}

	const cgltf_accessor* pTangents = context.m_GenerateTangents
		? cgltf_find_accessor(
			&primitive,
			cgltf_attribute_type_tangent,
			0)
		: CF_NULL;
	CUtlVector<float32> tangents;
	if (pTangents &&
		(!ReadFloats(pTangents, 4, tangents) ||
			tangents.Count() != int32(pPositions->count) * 4))
	{
		return FailNode(
			context,
			pNode,
			"tangents must be VEC4 and match position count");
	}
	float32 baseColor[4];
	GetBaseColor(primitive.material, baseColor);
	for (int32 i = 0; i < 4; i++)
	{
		if (!IsFinite(baseColor[i]))
		{
			return FailNode(context, pNode, "material color is not finite");
		}
	}

	CUtlVector<GeneratedVertex_t> vertices;
	vertices.SetCount(int32(pPositions->count));
	for (int32 i = 0; i < vertices.Count(); i++)
	{
		GeneratedVertex_t& vertex = vertices[i];
		TransformPosition(pWorldMatrix, &positions[i * 3], vertex.m_Position);
		for (int32 j = 0; j < 3; j++)
		{
			if (!IsFinite(vertex.m_Position[j]))
			{
				return FailNode(context, pNode, "position is not finite");
			}
		}

		float32 sourceNormal[3] = { 0.0f, 1.0f, 0.0f };
		if (pNormals)
		{
			for (int32 j = 0; j < 3; j++)
			{
				sourceNormal[j] = normals[i * 3 + j];
				if (!IsFinite(sourceNormal[j]))
				{
					return FailNode(context, pNode, "normal is not finite");
				}
			}
		}

		float32 normal[3];
		TransformNormal(pNormalMatrix, sourceNormal, normal);
		for (int32 j = 0; j < 3; j++)
		{
			vertex.m_Normal[j] = PackNormal(normal[j]);
		}
		vertex.m_Normal[3] = 0;
		for (int32 j = 0; j < 4; j++)
		{
			vertex.m_Tangent[j] = 0;
		}
		if (pTangents)
		{
			float32 sourceTangent[4];
			for (int32 j = 0; j < 4; j++)
			{
				sourceTangent[j] = tangents[i * 4 + j];
				if (!IsFinite(sourceTangent[j]))
				{
					return FailNode(
						context,
						pNode,
						"tangent is not finite");
				}
			}

			float32 tangent[3];
			TransformNormal(pNormalMatrix, sourceTangent, tangent);
			float32 orthogonalTangent[3];
			OrthogonalizeTangent(normal, tangent, orthogonalTangent);
			for (int32 j = 0; j < 3; j++)
			{
				vertex.m_Tangent[j] = PackNormal(orthogonalTangent[j]);
			}
			float32 sign = sourceTangent[3] < 0.0f ? -1.0f : 1.0f;
			if (isMirrored)
			{
				sign = -sign;
			}
			vertex.m_Tangent[3] = PackNormal(sign);
		}
		for (int32 j = 0; j < 2; j++)
		{
			const float32 uv = pUVs ? uvs[i * 2 + j] : 0.0f;
			if (!IsFinite(uv) || fabsf(uv) > s_MaxHalfFloat)
			{
				return FailNode(
					context,
					pNode,
					"UV is outside half-float range");
			}
			vertex.m_UV[j] = meshopt_quantizeHalf(uv);
		}

		for (int32 j = 0; j < 4; j++)
		{
			const float32 vertexColor = pColors && j < colorComponents
				? colors[i * colorComponents + j]
				: 1.0f;
			const float32 color = vertexColor * baseColor[j];
			if (!IsFinite(vertexColor) || !IsFinite(color))
			{
				return FailNode(context, pNode, "vertex color is not finite");
			}
			vertex.m_Color[j] = j < 3
				? PackColorSRGB(color)
				: PackColor(color);
		}
	}

	CUtlVector<uint32> indices;
	if (primitive.indices)
	{
		const cgltf_size indexCount = primitive.indices->count;
		if (indexCount == 0 || indexCount % 3 != 0 || indexCount > 0x7fffffff)
		{
			return FailNode(context, pNode, "invalid index count");
		}
		indices.SetCount(int32(primitive.indices->count));
		if (cgltf_accessor_unpack_indices(
			primitive.indices,
			indices.Base(),
			sizeof(uint32),
			size_t(indices.Count())) != size_t(indices.Count()))
		{
			return FailNode(context, pNode, "failed to read indices");
		}
	}
	else
	{
		if (vertices.Count() % 3 != 0)
		{
			return FailNode(
				context,
				pNode,
				"non-indexed vertex count is not triangular");
		}
		indices.SetCount(vertices.Count());
		for (int32 i = 0; i < indices.Count(); i++)
		{
			indices[i] = uint32(i);
		}
	}

	CUtlVector<uint32> filtered;
	for (int32 i = 0; i < indices.Count(); i += 3)
	{
		const uint32 i0 = indices[i];
		const uint32 i1 = indices[i + 1];
		const uint32 i2 = indices[i + 2];
		if (i0 >= uint32(vertices.Count()) || i1 >= uint32(vertices.Count()) ||
			i2 >= uint32(vertices.Count()))
		{
			return FailNode(
				context,
				pNode,
				"index is outside the vertex buffer");
		}
		if (i0 == i1 || i0 == i2 || i1 == i2)
		{
			continue;
		}

		filtered.AddToTail(i0);
		filtered.AddToTail(isMirrored ? i2 : i1);
		filtered.AddToTail(isMirrored ? i1 : i2);
	}

	if (filtered.IsEmpty())
	{
		return true;
	}

	uint16 materialSlot;
	if (!GetMaterialSlot(context, primitive.material, materialSlot))
	{
		return false;
	}

	if (context.m_GenerateTangents && !pTangents)
	{
		ComputeTangents(vertices, filtered);
	}

	OptimizePrimitive(vertices, filtered);

	if (context.m_StorePrimitives || context.m_MergeMaterialPrimitives)
	{
		StoredPrimitive_t stored;
		stored.m_Vertices = vertices;
		stored.m_Indices = filtered;
		stored.m_MaterialSlot = materialSlot;
		context.m_Primitives.AddToTail(stored);
	}

	if (context.m_MergeMaterialPrimitives)
	{
		return true;
	}

	return EmitPrimitive(context, vertices, filtered, materialSlot);
}

static bool GenerateNode(
	GenerateContext_t& context,
	const cgltf_node* pNode,
	int32 depth)
{
	if (!pNode)
	{
		return true;
	}
	if (depth > 256)
	{
		return Fail(context, "node hierarchy is too deep");
	}
	if ((pNode->skin && !context.m_StripSkinning) ||
		(pNode->weights_count != 0 && !context.m_StripMorphs))
	{
		return FailNode(
			context,
			pNode,
			"skinning and morph weights are not supported");
	}
	if (pNode->has_mesh_gpu_instancing)
	{
		return FailNode(context, pNode, "GPU instancing is not supported");
	}

	if (pNode->mesh)
	{
		float32 worldMatrix[16];
		cgltf_node_transform_world(pNode, worldMatrix);
		float32 normalMatrix[9];
		bool isMirrored;
		if (!BuildNormalMatrix(worldMatrix, normalMatrix, isMirrored))
		{
			return FailNode(context, pNode, "node transform is singular");
		}

		for (cgltf_size i = 0; i < pNode->mesh->primitives_count; i++)
		{
			if (!GeneratePrimitive(
				context,
				pNode,
				pNode->mesh->primitives[i],
				worldMatrix,
				normalMatrix,
				isMirrored))
			{
				return false;
			}
		}
	}

	for (cgltf_size i = 0; i < pNode->children_count; i++)
	{
		if (!GenerateNode(context, pNode->children[i], depth + 1))
		{
			return false;
		}
	}

	return true;
}

static bool FinalizeBounds(GenerateContext_t& context)
{
	ModelData_t& model = context.m_Model;
	const uint32 vertexCount = model.GetVertexCount();
	if (vertexCount == 0 || model.m_SubMeshes.IsEmpty())
	{
		return Fail(context, "no triangles were generated");
	}

	float32 position[3];
	ReadPosition(model, 0, position);
	CVector3 minPosition(position[0], position[1], position[2]);
	CVector3 maxPosition = minPosition;
	for (uint32 i = 1; i < vertexCount; i++)
	{
		ReadPosition(model, i, position);
		for (int32 j = 0; j < 3; j++)
		{
			if (position[j] < minPosition[j])
			{
				minPosition[j] = position[j];
			}
			if (position[j] > maxPosition[j])
			{
				maxPosition[j] = position[j];
			}
		}
	}

	model.m_Center = (minPosition + maxPosition) * 0.5f;
	model.m_Extent = (maxPosition - minPosition) * 0.5f;
	float32 radiusSq = 0.0f;
	for (uint32 i = 0; i < vertexCount; i++)
	{
		ReadPosition(model, i, position);
		const float32 x = position[0] - model.m_Center.m_X;
		const float32 y = position[1] - model.m_Center.m_Y;
		const float32 z = position[2] - model.m_Center.m_Z;
		const float32 distanceSq = x * x + y * y + z * z;
		if (distanceSq > radiusSq)
		{
			radiusSq = distanceSq;
		}
	}

	model.m_Radius = sqrtf(radiusSq);

	return true;
}

static float32 WindWeight(float32 y, float32 maxY)
{
	if (maxY <= 0.0f)
	{
		return 0.0f;
	}

	float32 weight = y / maxY;
	weight = weight < 0.0f ? 0.0f : (weight > 1.0f ? 1.0f : weight);

	return weight * weight;
}

static void ApplyWindWeights(GenerateContext_t& context)
{
	ModelData_t& model = context.m_Model;
	const uint32 vertexCount = model.GetVertexCount();
	if (vertexCount == 0)
	{
		return;
	}

	float32 position[3];
	ReadPosition(model, 0, position);
	float32 maxY = position[1];
	for (uint32 i = 1; i < vertexCount; i++)
	{
		ReadPosition(model, i, position);
		if (position[1] > maxY)
		{
			maxY = position[1];
		}
	}

	for (int32 p = 0; p < context.m_Primitives.Count(); p++)
	{
		CUtlVector<GeneratedVertex_t>& vertices =
			context.m_Primitives[p].m_Vertices;
		for (int32 i = 0; i < vertices.Count(); i++)
		{
			GeneratedVertex_t& vertex = vertices[i];
			vertex.m_Color[3] = PackColor(
				WindWeight(vertex.m_Position[1], maxY));
		}
	}

	for (uint32 i = 0; i < vertexCount; i++)
	{
		ReadPosition(model, i, position);
		uint8* pData =
			model.m_Vertices.Base() + i * model.m_VertexStride;
		pData[27] = PackColor(WindWeight(position[1], maxY));
	}
}

bool CModelGenerator::Generate(
	const char* pPath,
	const ModelGenerateOptions_t& generateOptions,
	ModelData_t& outData,
	CFixedString& outError)
{
	GenerateContext_t context;
	context.m_StorePrimitives = generateOptions.m_RatioCount > 0;
	context.m_GenerateTangents = generateOptions.m_HasTangents;
	context.m_GenerateWindWeights = generateOptions.m_HasWindWeights;
	context.m_MergeMaterialPrimitives =
		generateOptions.m_MergeMaterialPrimitives;
	context.m_StripSkinning = generateOptions.m_StripSkinning;
	context.m_StripMorphs = generateOptions.m_StripMorphs;
	if (generateOptions.m_HasTangents)
	{
		context.m_Model.m_VertexLayout =
			ModelVertexLayout_t::StaticTangent;
		context.m_Model.m_VertexStride = s_ModelStaticTangentStride;
	}
	if (!pPath || !pPath[0])
	{
		outError = "missing input path";

		return false;
	}

	if (generateOptions.m_RatioCount < 0 || generateOptions.m_RatioCount > 7 ||
		generateOptions.m_ScreenSizeCount < 0 || generateOptions.m_ScreenSizeCount > 7 ||
		(generateOptions.m_ScreenSizeCount > 0 &&
			generateOptions.m_ScreenSizeCount != generateOptions.m_RatioCount))
	{
		outError = "invalid LOD options";

		return false;
	}

	for (int32 i = 0; i < generateOptions.m_RatioCount; i++)
	{
		if (generateOptions.m_Ratios[i] <= 0.0f || generateOptions.m_Ratios[i] >= 1.0f ||
			(i > 0 && generateOptions.m_Ratios[i] >= generateOptions.m_Ratios[i - 1]))
		{
			outError = "invalid LOD ratios";

			return false;
		}
		if (generateOptions.m_ScreenSizeCount > 0 &&
			(generateOptions.m_ScreenSizes[i] <= 0.0f ||
				generateOptions.m_ScreenSizes[i] >= 1.0f ||
				(i > 0 &&
					generateOptions.m_ScreenSizes[i] >= generateOptions.m_ScreenSizes[i - 1])))
		{
			outError = "invalid LOD screen sizes";

			return false;
		}
	}


	cgltf_options options = {};
	CgltfDataGuard_t data;
	cgltf_result result = cgltf_parse_file(&options, pPath, &data.m_pData);
	if (result != cgltf_result_success)
	{
		FailResult(context, "glTF parse failed", result);

		return ReturnError(context, outError);
	}

	result = cgltf_load_buffers(&options, data.m_pData, pPath);
	if (result != cgltf_result_success)
	{
		FailResult(context, "glTF buffer load failed", result);

		return ReturnError(context, outError);
	}

	result = cgltf_validate(data.m_pData);
	if (result != cgltf_result_success)
	{
		FailResult(context, "glTF validation failed", result);

		return ReturnError(context, outError);
	}

	if (data.m_pData->skins_count != 0 && !context.m_StripSkinning)
	{
		Fail(context, "skinning is not supported");

		return ReturnError(context, outError);
	}

	const cgltf_scene* pScene = data.m_pData->scene;
	if (!pScene && data.m_pData->scenes_count > 0)
	{
		pScene = &data.m_pData->scenes[0];
	}
	if (pScene)
	{
		for (cgltf_size i = 0; i < pScene->nodes_count; i++)
		{
			if (!GenerateNode(context, pScene->nodes[i], 0))
			{
				outError = context.m_Error;

				return false;
			}
		}
	}
	else
	{
		for (cgltf_size i = 0; i < data.m_pData->nodes_count; i++)
		{
			const cgltf_node* pNode = &data.m_pData->nodes[i];
			if (!pNode->parent && !GenerateNode(context, pNode, 0))
			{
				outError = context.m_Error;

				return false;
			}
		}
	}

	if (context.m_MergeMaterialPrimitives &&
		!MergeMaterialPrimitives(context))
	{
		outError = context.m_Error;

		return false;
	}

	if (!FinalizeBounds(context))
	{
		outError = context.m_Error;

		return false;
	}

	if (context.m_GenerateWindWeights)
	{
		ApplyWindWeights(context);
	}

	CUtlVector<ModelData_t> accepted;
	accepted.AddToTail(context.m_Model);
	uint32 previousIndexCount = context.m_Model.GetIndexCount();
	for (int32 i = 0; i < generateOptions.m_RatioCount; i++)
	{
		ModelData_t lodModel;
		CFixedString lodError;
		if (!GenerateLod(
			context,
			generateOptions.m_Ratios[i],
			generateOptions.m_Mode,
			lodModel,
			lodError))
		{
			outError = lodError;

			return false;
		}

		const uint32 indexCount = lodModel.GetIndexCount();
		if (lodModel.m_SubMeshes.IsEmpty() ||
			uint64(indexCount) * 100 > uint64(previousIndexCount) * 95)
		{
			fprintf(
				stderr,
				"warning: mdlgen: LOD %d dropped (%s)\n",
				i + 1,
				lodModel.m_SubMeshes.IsEmpty()
					? "empty"
					: "insufficient triangle reduction");
			break;
		}

		accepted.AddToTail(lodModel);
		previousIndexCount = indexCount;
	}

	ModelData_t finalModel;
	finalModel.m_Materials = context.m_Model.m_Materials;
	finalModel.m_Center = context.m_Model.m_Center;
	finalModel.m_Extent = context.m_Model.m_Extent;
	finalModel.m_Radius = context.m_Model.m_Radius;
	finalModel.m_Flags = context.m_Model.m_Flags;
	finalModel.m_VertexLayout = context.m_Model.m_VertexLayout;
	finalModel.m_VertexStride = context.m_Model.m_VertexStride;
	for (int32 i = 0; i < accepted.Count(); i++)
	{
		ModelData_t& source = accepted[i];
		ModelLodData_t lod;
		lod.m_FirstSubMesh = uint32(finalModel.m_SubMeshes.Count());
		lod.m_SubMeshCount = uint32(source.m_SubMeshes.Count());
		lod.m_FirstVertex = finalModel.GetVertexCount();
		lod.m_VertexCount = source.GetVertexCount();
		lod.m_FirstIndex = finalModel.GetIndexCount();
		lod.m_IndexCount = source.GetIndexCount();
		if (i == 0)
		{
			lod.m_ScreenSize = 1.0f;
		}
		else if (generateOptions.m_ScreenSizeCount > i - 1)
		{
			lod.m_ScreenSize = generateOptions.m_ScreenSizes[i - 1];
		}
		else
		{
			lod.m_ScreenSize = 0.5f * sqrtf(generateOptions.m_Ratios[i - 1]);
		}

		const int32 vertexOffset = finalModel.m_Vertices.Count();
		finalModel.m_Vertices.SetCount(
			vertexOffset + source.m_Vertices.Count());
		if (source.m_Vertices.Count() > 0)
		{
			memcpy(
				finalModel.m_Vertices.Base() + vertexOffset,
				source.m_Vertices.Base(),
				size_t(source.m_Vertices.Count()));
		}

		const int32 indexOffset = finalModel.m_Indices.Count();
		finalModel.m_Indices.SetCount(
			indexOffset + source.m_Indices.Count());
		if (source.m_Indices.Count() > 0)
		{
			memcpy(
				finalModel.m_Indices.Base() + indexOffset,
				source.m_Indices.Base(),
				size_t(source.m_Indices.Count()));
		}

		for (int32 j = 0; j < source.m_SubMeshes.Count(); j++)
		{
			ModelSubMeshData_t subMesh = source.m_SubMeshes[j];
			subMesh.m_BaseVertex += lod.m_FirstVertex;
			subMesh.m_FirstIndex += lod.m_FirstIndex;
			finalModel.m_SubMeshes.AddToTail(subMesh);
		}

		finalModel.m_Lods.AddToTail(lod);
	}

	outData = finalModel;

	return true;
}

static int DumpModel(const char* pPath)
{
	CUtlVector<uint8> bytes;
	if (!ReadFile(pPath, bytes))
	{
		return Fail(pPath, "failed to read file");
	}
	if (bytes.Count() < 4 || memcmp(bytes.Base(), "MODL", 4) != 0)
	{
		return Fail(pPath, "unsupported asset format");
	}

	ModelData_t model;
	if (!CModelSerializer::Deserialize(bytes, model))
	{
		return Fail(pPath, "invalid model");
	}

	printf("MODL version %u\n", unsigned(s_ModelVersion));
	printf(
		"layout %u, stride %u, vertices %u, indices %u\n",
		unsigned(model.m_VertexLayout),
		unsigned(model.m_VertexStride),
		unsigned(model.GetVertexCount()),
		unsigned(model.GetIndexCount()));
	printf(
		"submeshes %d, materials %d, lod count %u\n",
		model.m_SubMeshes.Count(),
		model.m_Materials.Count(),
		unsigned(model.m_Lods.Count()));
	printf(
		"center %.6g %.6g %.6g, extent %.6g %.6g %.6g, radius %.6g\n",
		model.m_Center.m_X,
		model.m_Center.m_Y,
		model.m_Center.m_Z,
		model.m_Extent.m_X,
		model.m_Extent.m_Y,
		model.m_Extent.m_Z,
		model.m_Radius);

	for (int32 i = 0; i < model.m_Lods.Count(); i++)
	{
		const ModelLodData_t& lod = model.m_Lods[i];
		printf(
			"lod %d: first submesh %u, submeshes %u, first vertex %u, "
			"vertices %u, first index %u, indices %u, screen size %.6g\n",
			i,
			unsigned(lod.m_FirstSubMesh),
			unsigned(lod.m_SubMeshCount),
			unsigned(lod.m_FirstVertex),
			unsigned(lod.m_VertexCount),
			unsigned(lod.m_FirstIndex),
			unsigned(lod.m_IndexCount),
			lod.m_ScreenSize);
	}
	for (int32 i = 0; i < model.m_Materials.Count(); i++)
	{
		const char* pName = model.m_Materials[i].c_str();
		printf("material %d: %s\n", i, pName[0] ? pName : "<unnamed>");
	}

	for (int32 i = 0; i < model.m_SubMeshes.Count(); i++)
	{
		const ModelSubMeshData_t& subMesh = model.m_SubMeshes[i];
		printf(
			"submesh %d: first index %u, indices %u, base vertex %u, "
			"vertices %u, material %u\n",
			i,
			unsigned(subMesh.m_FirstIndex),
			unsigned(subMesh.m_IndexCount),
			unsigned(subMesh.m_BaseVertex),
			unsigned(subMesh.m_VertexCount),
			unsigned(subMesh.m_Material));
	}

	return 0;
}

static int GenerateModel(
	const char* pInputPath,
	const char* pOutputPath,
	const ModelGenerateOptions_t& options)
{
	ModelData_t model;
	CFixedString error;
	if (!CModelGenerator::Generate(pInputPath, options, model, error))
	{
		return Fail(
			pInputPath,
			error.IsEmpty() ? "generation failed" : error.c_str());
	}

	CUtlVector<uint8> bytes;
	if (!CModelSerializer::Serialize(model, bytes))
	{
		return Fail(pOutputPath, "generated model validation failed");
	}
	if (!WriteFile(pOutputPath, bytes))
	{
		remove(pOutputPath);

		return Fail(pOutputPath, "failed to write file");
	}

	printf(
		"%s: %u vertices, %u indices, %d submeshes, %d materials\n",
		pOutputPath,
		unsigned(model.GetVertexCount()),
		unsigned(model.GetIndexCount()),
		model.m_SubMeshes.Count(),
		model.m_Materials.Count());

	const uint32 lod0Tris = model.m_Lods.Count() > 0
		? model.m_Lods[0].m_IndexCount / 3
		: 0;
	for (int32 i = 0; i < model.m_Lods.Count(); i++)
	{
		const ModelLodData_t& lod = model.m_Lods[i];
		const uint32 tris = lod.m_IndexCount / 3;
		const float32 percent = lod0Tris > 0
			? float32(tris) * 100.0f / float32(lod0Tris)
			: 0.0f;
		printf(
			"LOD %d: tris %u (%.1f%% of LOD0), vertices %u, screen size %.6g\n",
			i,
			unsigned(tris),
			percent,
			unsigned(lod.m_VertexCount),
			lod.m_ScreenSize);
	}
	return 0;
}

static void PrintUsage()
{
	fprintf(
		stderr,
		"usage: mdlgen <input.glb|gltf> <output.mdl> [--lods=r1,r2,...] "
		"[--lod-screen-sizes=s1,s2,...] [--lod-mode=MODE] [--tangents] "
		"[--wind-weights] [--merge-material-primitives] "
		"[--strip-skinning] [--strip-morphs]\n"
		"       mdlgen --dump <file.mdl>\n"
		"       mdlgen --version\n");
}

static bool ParseFloatList(
	const char* pValue,
	float32* pOutValues,
	int32& outCount)
{
	outCount = 0;
	if (!pValue || !pValue[0])
	{
		return false;
	}

	const char* pCursor = pValue;
	while (true)
	{
		if (outCount >= 7)
		{
			return false;
		}

		char* pEnd = CF_NULL;
		const float32 value = strtof(pCursor, &pEnd);
		if (pEnd == pCursor || !IsFinite(value))
		{
			return false;
		}

		pOutValues[outCount] = value;
		outCount++;
		if (*pEnd == 0)
		{
			break;
		}
		if (*pEnd != ',')
		{
			return false;
		}

		pCursor = pEnd + 1;
		if (!*pCursor)
		{
			return false;
		}
	}

	return outCount > 0;
}

static bool ParseLodOptions(
	int argc,
	char* argv[],
	ModelGenerateOptions_t& outOptions,
	CFixedString& outError)
{
	bool hasLods = false;
	bool hasScreenSizes = false;
	bool hasMode = false;
	bool hasTangents = false;
	bool hasWindWeights = false;
	bool hasMergeMaterialPrimitives = false;
	bool hasStripSkinning = false;
	bool hasStripMorphs = false;
	for (int32 i = 3; i < argc; i++)
	{
		const char* pArgument = argv[i];
		if (strcmp(pArgument, "--tangents") == 0)
		{
			if (hasTangents)
			{
				outError = "--tangents given more than once";

				return false;
			}

			hasTangents = true;
			outOptions.m_HasTangents = true;
		}
		else if (strcmp(pArgument, "--wind-weights") == 0)
		{
			if (hasWindWeights)
			{
				outError = "--wind-weights given more than once";

				return false;
			}

			hasWindWeights = true;
			outOptions.m_HasWindWeights = true;
		}
		else if (strcmp(pArgument, "--merge-material-primitives") == 0)
		{
			if (hasMergeMaterialPrimitives)
			{
				outError = "--merge-material-primitives given more than once";

				return false;
			}

			hasMergeMaterialPrimitives = true;
			outOptions.m_MergeMaterialPrimitives = true;
		}
		else if (strcmp(pArgument, "--strip-skinning") == 0)
		{
			if (hasStripSkinning)
			{
				outError = "--strip-skinning given more than once";

				return false;
			}

			hasStripSkinning = true;
			outOptions.m_StripSkinning = true;
		}
		else if (strcmp(pArgument, "--strip-morphs") == 0)
		{
			if (hasStripMorphs)
			{
				outError = "--strip-morphs given more than once";

				return false;
			}

			hasStripMorphs = true;
			outOptions.m_StripMorphs = true;
		}
		else if (strncmp(pArgument, "--lods=", 7) == 0)
		{
			if (hasLods)
			{
				outError = "--lods given more than once";

				return false;
			}

			hasLods = true;
			if (!ParseFloatList(
				pArgument + 7,
				outOptions.m_Ratios,
				outOptions.m_RatioCount))
			{
				outError = "invalid --lods value";

				return false;
			}
		}
		else if (strncmp(pArgument, "--lod-screen-sizes=", 19) == 0)
		{
			if (hasScreenSizes)
			{
				outError = "--lod-screen-sizes given more than once";

				return false;
			}

			hasScreenSizes = true;
			if (!ParseFloatList(
				pArgument + 19,
				outOptions.m_ScreenSizes,
				outOptions.m_ScreenSizeCount))
			{
				outError = "invalid --lod-screen-sizes value";

				return false;
			}
		}
		else if (strncmp(pArgument, "--lod-mode=", 11) == 0)
		{
			if (hasMode)
			{
				outError = "--lod-mode given more than once";

				return false;
			}

			hasMode = true;
			const char* pMode = pArgument + 11;
			if (strcmp(pMode, "attributes") == 0)
			{
				outOptions.m_Mode = ModelLodMode_t::Attributes;
			}
			else if (strcmp(pMode, "prune") == 0)
			{
				outOptions.m_Mode = ModelLodMode_t::Prune;
			}
			else if (strcmp(pMode, "sloppy") == 0)
			{
				outOptions.m_Mode = ModelLodMode_t::Sloppy;
			}
			else if (strcmp(pMode, "foliage") == 0)
			{
				outOptions.m_Mode = ModelLodMode_t::Foliage;
			}
			else
			{
				outError = "--lod-mode must be attributes, prune, sloppy or "
					"foliage";

				return false;
			}
		}
		else
		{
			char buffer[512];
			snprintf(buffer, sizeof(buffer), "unknown argument %s", pArgument);
			outError = buffer;

			return false;
		}
	}

	for (int32 i = 0; i < outOptions.m_RatioCount; i++)
	{
		if (outOptions.m_Ratios[i] <= 0.0f ||
			outOptions.m_Ratios[i] >= 1.0f)
		{
			outError = "--lods values must be in (0, 1)";

			return false;
		}
		if (i > 0 &&
			outOptions.m_Ratios[i] >= outOptions.m_Ratios[i - 1])
		{
			outError = "--lods values must be strictly decreasing";

			return false;
		}
	}

	if (hasScreenSizes &&
		(!hasLods ||
			outOptions.m_ScreenSizeCount != outOptions.m_RatioCount))
	{
		outError = "--lod-screen-sizes requires --lods with the same count";

		return false;
	}

	for (int32 i = 0; i < outOptions.m_ScreenSizeCount; i++)
	{
		if (outOptions.m_ScreenSizes[i] <= 0.0f ||
			outOptions.m_ScreenSizes[i] >= 1.0f)
		{
			outError = "--lod-screen-sizes values must be in (0, 1)";

			return false;
		}
		if (i > 0 &&
			outOptions.m_ScreenSizes[i] >= outOptions.m_ScreenSizes[i - 1])
		{
			outError = "--lod-screen-sizes values must be strictly decreasing";

			return false;
		}
	}

	return true;
}

int main(int argc, char* argv[])
{
	if (argc >= 2 && strcmp(argv[1], "--version") == 0)
	{
		if (argc == 2)
		{
			printf("mdlgen 1\nmodel %u\n", unsigned(s_ModelVersion));

			return 0;
		}

		fprintf(stderr, "error: mdlgen: --version takes no arguments\n");
		PrintUsage();

		return 2;
	}

	if (argc >= 2 && strcmp(argv[1], "--dump") == 0)
	{
		if (argc == 3)
		{
			return DumpModel(argv[2]);
		}

		PrintUsage();

		return 2;
	}

	if (argc >= 3)
	{
		ModelGenerateOptions_t options;
		CFixedString error;
		if (!ParseLodOptions(argc, argv, options, error))
		{
			fprintf(stderr, "error: mdlgen: %s\n", error.c_str());
			PrintUsage();

			return 2;
		}

		return GenerateModel(argv[1], argv[2], options);
	}

	PrintUsage();

	return 2;
}