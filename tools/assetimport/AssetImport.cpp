//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "ModelImporter.h"
#include "renderer/model/ModelData.h"
#include "renderer/model/ModelSerializer.h"
#include <filesystem>
#include <stdio.h>
#include <string.h>

static bool ReadFile(const char* pPath, CUtlVector<uint8>& outBytes)
{
	FILE* pFile = fopen(pPath, "rb");
	if (!pFile)
	{
		return false;
	}

	if (fseek(pFile, 0, SEEK_END) != 0)
	{
		fclose(pFile);

		return false;
	}

	const long size = ftell(pFile);
	if (size <= 0 || size > 0x7fffffff || fseek(pFile, 0, SEEK_SET) != 0)
	{
		fclose(pFile);

		return false;
	}

	outBytes.SetCount(int32(size));
	const bool isRead = fread(
		outBytes.Base(),
		1,
		size_t(size),
		pFile) == size_t(size);
	fclose(pFile);

	return isRead;
}

static bool WriteFile(const char* pPath, const CUtlVector<uint8>& bytes)
{
	std::filesystem::path outputPath(pPath);
	std::error_code error;
	if (outputPath.has_parent_path())
	{
		std::filesystem::create_directories(outputPath.parent_path(), error);
		if (error)
		{
			return false;
		}
	}

	FILE* pFile = fopen(pPath, "wb");
	if (!pFile)
	{
		return false;
	}

	const bool isWritten = fwrite(
		bytes.Base(),
		1,
		size_t(bytes.Count()),
		pFile) == size_t(bytes.Count());
	const bool isClosed = fclose(pFile) == 0;

	return isWritten && isClosed;
}

static int Fail(const char* pPath, const char* pReason)
{
	fprintf(stderr, "error: %s: %s\n", pPath, pReason);

	return 1;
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
		unsigned(model.m_LodCount));
	printf(
		"center %.6g %.6g %.6g, extent %.6g %.6g %.6g, radius %.6g\n",
		model.m_Center.m_X,
		model.m_Center.m_Y,
		model.m_Center.m_Z,
		model.m_Extent.m_X,
		model.m_Extent.m_Y,
		model.m_Extent.m_Z,
		model.m_Radius);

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

static int ImportModel(const char* pInputPath, const char* pOutputPath)
{
	ModelData_t model;
	CFixedString error;
	if (!CModelImporter::Import(pInputPath, model, error))
	{
		return Fail(
			pInputPath,
			error.IsEmpty() ? "import failed" : error.c_str());
	}

	CUtlVector<uint8> bytes;
	if (!CModelSerializer::Serialize(model, bytes))
	{
		return Fail(pOutputPath, "imported model validation failed");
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

	return 0;
}

static void PrintUsage()
{
	fprintf(
		stderr,
		"usage: assetimport model <input.glb|gltf> <output.mdl>\n"
		"       assetimport dump <file>\n"
		"       assetimport --version\n");
}

int main(int argc, char* argv[])
{
	if (argc == 2 && strcmp(argv[1], "--version") == 0)
	{
		printf("assetimport 1\nmodel %u\n", unsigned(s_ModelVersion));

		return 0;
	}

	if (argc == 4 && strcmp(argv[1], "model") == 0)
	{
		return ImportModel(argv[2], argv[3]);
	}
	if (argc == 3 && strcmp(argv[1], "dump") == 0)
	{
		return DumpModel(argv[2]);
	}

	PrintUsage();

	return 2;
}
