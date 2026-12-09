//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "MaterialGenerator.h"
#include "renderer/material/MaterialData.h"
#include "renderer/material/MaterialSerializer.h"
#include "tools/common/FileIO.h"
#include "yyjson/yyjson.h"
#include <float.h>
#include <filesystem>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

struct GenerateContext_t
{
	std::filesystem::path m_ContentRoot;
};

static bool Fail(CFixedString& outError, const char* pMessage)
{
	outError = pMessage;

	return false;
}

static bool FailValue(
	CFixedString& outError,
	const char* pMessage,
	const std::string& value)
{
	char buffer[512];
	snprintf(buffer, sizeof(buffer), "%s '%s'", pMessage, value.c_str());
	outError = buffer;

	return false;
}

static bool HasDuplicateKeys(yyjson_val* pObject)
{
	std::vector<std::string> keys;
	yyjson_obj_iter iter = yyjson_obj_iter_with(pObject);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		for (size_t i = 0; i < keys.size(); i++)
		{
			if (keys[i] == key)
			{
				return true;
			}
		}

		keys.push_back(key);
	}

	return false;
}

static bool ConvertString(
	yyjson_val* pValue,
	const char* pDescription,
	std::string& outText,
	CFixedString& outError)
{
	if (!yyjson_is_str(pValue))
	{
		return FailValue(outError, "expected a string for", pDescription);
	}

	outText.assign(yyjson_get_str(pValue), yyjson_get_len(pValue));
	if (outText.empty())
	{
		return FailValue(outError, "empty string for", pDescription);
	}
	if (outText.size() > size_t(s_MaterialMaxStringLength))
	{
		return FailValue(outError, "string too long for", pDescription);
	}
	if (outText.find('\0') != std::string::npos)
	{
		return FailValue(outError, "embedded NUL in", pDescription);
	}

	return true;
}

static bool ConvertNumber(yyjson_val* pValue, float32& outValue)
{
	if (!yyjson_is_num(pValue))
	{
		return false;
	}

	double value;
	if (yyjson_is_real(pValue))
	{
		value = yyjson_get_real(pValue);
	}
	else if (yyjson_is_uint(pValue))
	{
		value = double(yyjson_get_uint(pValue));
	}
	else
	{
		value = double(yyjson_get_sint(pValue));
	}

	if (value != value || value > double(FLT_MAX) || value < -double(FLT_MAX))
	{
		return false;
	}

	outValue = float32(value);

	return true;
}

static bool AddProperty(
	MaterialData_t& outData,
	const std::string& name,
	uint8 type,
	const float32* pValues,
	CFixedString& outError)
{
	if (outData.m_Properties.Count() >= s_MaterialMaxProperties)
	{
		return Fail(outError, "too many properties");
	}

	for (int32 i = 0; i < outData.m_Properties.Count(); i++)
	{
		if (outData.m_Properties[i].m_Name == CFixedString(name))
		{
			return FailValue(outError, "duplicate property", name);
		}
	}

	MaterialPropertyData_t property;
	property.m_Name = CFixedString(name);
	property.m_Type = type;
	for (int32 i = 0; i < 4; i++)
	{
		property.m_Value[i] = pValues[i];
	}
	outData.m_Properties.AddToTail(property);

	return true;
}

static bool AddTexture(
	MaterialData_t& outData,
	uint8 slot,
	const std::string& path,
	CFixedString& outError)
{
	if (outData.m_Textures.Count() >= s_MaterialMaxTextures)
	{
		return Fail(outError, "too many textures");
	}

	for (int32 i = 0; i < outData.m_Textures.Count(); i++)
	{
		if (outData.m_Textures[i].m_Slot == slot)
		{
			return Fail(outError, "duplicate texture slot");
		}
	}

	MaterialTextureData_t texture;
	texture.m_Path = CFixedString(path);
	texture.m_Slot = slot;
	outData.m_Textures.AddToTail(texture);

	return true;
}

static bool IsPathUnder(
	const std::filesystem::path& root,
	const std::filesystem::path& path)
{
	std::filesystem::path::const_iterator rootIt = root.begin();
	std::filesystem::path::const_iterator pathIt = path.begin();
	for (; rootIt != root.end(); rootIt++, pathIt++)
	{
		if (pathIt == path.end() || *pathIt != *rootIt)
		{
			return false;
		}
	}

	return pathIt != path.end();
}

static bool ValidateTexturePath(
	const std::string& path,
	const GenerateContext_t& context,
	CFixedString& outError)
{
	if (path.find('\\') != std::string::npos)
	{
		return FailValue(outError, "texture path uses a backslash", path);
	}

	const std::filesystem::path relativePath(path);
	if (relativePath.is_absolute() || path[0] == '/')
	{
		return FailValue(outError, "texture path is absolute", path);
	}

	const char* pComponent = path.c_str();
	while (true)
	{
		const char* pSlash = strchr(pComponent, '/');
		const size_t length = pSlash
			? size_t(pSlash - pComponent)
			: strlen(pComponent);
		if (length == 0 ||
			(length == 1 && pComponent[0] == '.') ||
			(length == 2 && pComponent[0] == '.' && pComponent[1] == '.'))
		{
			return FailValue(outError, "texture path is not canonical", path);
		}
		if (!pSlash)
		{
			break;
		}

		pComponent = pSlash + 1;
	}

	std::error_code error;
	const std::filesystem::path resolved = std::filesystem::canonical(
		context.m_ContentRoot / relativePath,
		error);
	const bool isRegularFile = !error &&
		std::filesystem::is_regular_file(resolved, error);
	if (error || !isRegularFile)
	{
		return FailValue(outError, "texture file not found", path);
	}
	if (!IsPathUnder(context.m_ContentRoot, resolved))
	{
		return FailValue(outError, "texture path is outside the content root", path);
	}

	return true;
}

static bool ParsePropertyMap(
	yyjson_val* pObject,
	const char* pMapName,
	uint8 type,
	MaterialData_t& outData,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pObject))
	{
		return FailValue(outError, "expected an object for", pMapName);
	}
	if (HasDuplicateKeys(pObject))
	{
		return FailValue(outError, "duplicate key in", pMapName);
	}

	yyjson_obj_iter iter = yyjson_obj_iter_with(pObject);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string name(yyjson_get_str(pKey), yyjson_get_len(pKey));
		if (name.empty() || name.size() > size_t(s_MaterialMaxStringLength) ||
			name.find('\0') != std::string::npos)
		{
			return FailValue(outError, "invalid property name in", pMapName);
		}

		yyjson_val* pValue = yyjson_obj_iter_get_val(pKey);
		float32 values[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		if (type == MaterialPropertyType_t::Float)
		{
			if (!yyjson_is_num(pValue))
			{
				return FailValue(outError, "property is not a number", name);
			}
			if (!ConvertNumber(pValue, values[0]))
			{
				return FailValue(outError, "property is out of float range", name);
			}
		}
		else
		{
			if (!yyjson_is_arr(pValue) || yyjson_arr_size(pValue) != 4)
			{
				return FailValue(outError, "property is not four numbers", name);
			}
			for (int32 i = 0; i < 4; i++)
			{
				yyjson_val* pElement = yyjson_arr_get(pValue, size_t(i));
				if (!yyjson_is_num(pElement))
				{
					return FailValue(outError, "property is not four numbers", name);
				}
				if (!ConvertNumber(pElement, values[i]))
				{
					return FailValue(outError, "property is out of float range", name);
				}
			}
		}

		if (!AddProperty(outData, name, type, values, outError))
		{
			return false;
		}
	}

	return true;
}

static bool ParseTextureMap(
	yyjson_val* pObject,
	const GenerateContext_t& context,
	MaterialData_t& outData,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pObject))
	{
		return Fail(outError, "expected an object for textures");
	}
	if (HasDuplicateKeys(pObject))
	{
		return Fail(outError, "duplicate key in textures");
	}

	yyjson_obj_iter iter = yyjson_obj_iter_with(pObject);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string name(yyjson_get_str(pKey), yyjson_get_len(pKey));
		uint8 slot;
		if (name == "BaseColor")
		{
			slot = MaterialTextureSlot_t::BaseColor;
		}
		else if (name == "Normal")
		{
			slot = MaterialTextureSlot_t::Normal;
		}
		else if (name == "MetalRough")
		{
			slot = MaterialTextureSlot_t::MetalRough;
		}
		else if (name == "Emission")
		{
			slot = MaterialTextureSlot_t::Emission;
		}
		else
		{
			return FailValue(outError, "unknown texture slot", name);
		}

		std::string path;
		if (!ConvertString(
				yyjson_obj_iter_get_val(pKey),
				"texture path",
				path,
				outError))
		{
			return false;
		}
		if (!ValidateTexturePath(path, context, outError))
		{
			return false;
		}
		if (!AddTexture(outData, slot, path, outError))
		{
			return false;
		}
	}

	return true;
}

static bool ParseRoot(
	yyjson_val* pRoot,
	const GenerateContext_t& context,
	MaterialData_t& outData,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pRoot))
	{
		return Fail(outError, "root must be an object");
	}
	if (HasDuplicateKeys(pRoot))
	{
		return Fail(outError, "duplicate key in root");
	}

	bool hasShader = false;
	yyjson_obj_iter iter = yyjson_obj_iter_with(pRoot);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pValue = yyjson_obj_iter_get_val(pKey);
		if (key == "shader")
		{
			std::string shader;
			if (!ConvertString(pValue, "shader", shader, outError))
			{
				return false;
			}

			outData.m_Shader = CFixedString(shader);
			hasShader = true;
		}
		else if (key == "queue")
		{
			std::string queue;
			if (!ConvertString(pValue, "queue", queue, outError))
			{
				return false;
			}
			if (queue == "Background")
			{
				outData.m_Queue = RenderQueue_t::Background;
			}
			else if (queue == "Opaque")
			{
				outData.m_Queue = RenderQueue_t::Opaque;
			}
			else if (queue == "Cutoff")
			{
				outData.m_Queue = RenderQueue_t::Cutoff;
			}
			else if (queue == "Transparent")
			{
				outData.m_Queue = RenderQueue_t::Transparent;
			}
			else if (queue == "Overlay")
			{
				outData.m_Queue = RenderQueue_t::Overlay;
			}
			else
			{
				return FailValue(outError, "unknown queue", queue);
			}
		}
		else if (key == "additive")
		{
			if (!yyjson_is_bool(pValue))
			{
				return Fail(outError, "additive must be a boolean");
			}

			outData.m_Flags = yyjson_get_bool(pValue)
				? uint8(MaterialFlags_t::Additive)
				: 0;
		}
		else if (key == "floats")
		{
			if (!ParsePropertyMap(
					pValue,
					"floats",
					MaterialPropertyType_t::Float,
					outData,
					outError))
			{
				return false;
			}
		}
		else if (key == "vectors")
		{
			if (!ParsePropertyMap(
					pValue,
					"vectors",
					MaterialPropertyType_t::Vector,
					outData,
					outError))
			{
				return false;
			}
		}
		else if (key == "textures")
		{
			if (!ParseTextureMap(pValue, context, outData, outError))
			{
				return false;
			}
		}
		else
		{
			return FailValue(outError, "unknown root key", key);
		}
	}

	if (!hasShader)
	{
		return Fail(outError, "missing shader");
	}

	return true;
}

bool CMaterialGenerator::Generate(
	const char* pPath,
	const char* pContentRoot,
	MaterialData_t& outData,
	CFixedString& outError)
{
	outData = MaterialData_t();

	if (!pPath || !pPath[0])
	{
		return Fail(outError, "missing input path");
	}
	if (!pContentRoot || !pContentRoot[0])
	{
		return Fail(outError, "missing content root");
	}

	GenerateContext_t context;
	std::error_code error;
	context.m_ContentRoot = std::filesystem::canonical(
		std::filesystem::path(pContentRoot),
		error);
	const bool isDirectory = !error &&
		std::filesystem::is_directory(context.m_ContentRoot, error);
	if (error || !isDirectory)
	{
		return Fail(outError, "content root is not a directory");
	}

	CUtlVector<uint8> bytes;
	if (!ReadFile(pPath, bytes))
	{
		return Fail(outError, "failed to read file");
	}

	yyjson_read_err readError;
	yyjson_doc* pDocument = yyjson_read_opts(
		reinterpret_cast<char*>(bytes.Base()),
		size_t(bytes.Count()),
		YYJSON_READ_NOFLAG,
		CF_NULL,
		&readError);
	if (!pDocument)
	{
		char buffer[512];
		snprintf(
			buffer,
			sizeof(buffer),
			"invalid JSON: %s",
			readError.msg ? readError.msg : "parse failed");
		outError = buffer;

		return false;
	}

	MaterialData_t data;
	const bool isParsed = ParseRoot(
		yyjson_doc_get_root(pDocument),
		context,
		data,
		outError);
	yyjson_doc_free(pDocument);
	if (!isParsed)
	{
		return false;
	}

	outData = data;

	return true;
}

static const char* GetQueueName(uint8 queue)
{
	if (queue == RenderQueue_t::Background)
	{
		return "Background";
	}
	if (queue == RenderQueue_t::Cutoff)
	{
		return "Cutoff";
	}
	if (queue == RenderQueue_t::Transparent)
	{
		return "Transparent";
	}
	if (queue == RenderQueue_t::Overlay)
	{
		return "Overlay";
	}

	return "Opaque";
}

static const char* GetPropertyTypeName(uint8 type)
{
	return type == MaterialPropertyType_t::Vector ? "vector" : "float";
}

static const char* GetSlotName(uint8 slot)
{
	if (slot == MaterialTextureSlot_t::BaseColor)
	{
		return "BaseColor";
	}
	if (slot == MaterialTextureSlot_t::Normal)
	{
		return "Normal";
	}
	if (slot == MaterialTextureSlot_t::MetalRough)
	{
		return "MetalRough";
	}
	if (slot == MaterialTextureSlot_t::Emission)
	{
		return "Emission";
	}

	return "Reserved";
}

static int DumpMaterial(const char* pPath)
{
	CUtlVector<uint8> bytes;
	if (!ReadFile(pPath, bytes))
	{
		return Fail(pPath, "failed to read file");
	}

	MaterialData_t material;
	if (!CMaterialSerializer::Deserialize(bytes, material))
	{
		return Fail(pPath, "invalid material");
	}

	printf("magic MATL\n");
	printf("version %u\n", unsigned(s_MaterialVersion));
	printf(
		"queue %s (%u)\n",
		GetQueueName(material.m_Queue),
		unsigned(material.m_Queue));
	printf(
		"flags %u (additive %s)\n",
		unsigned(material.m_Flags),
		(material.m_Flags & MaterialFlags_t::Additive) != 0 ? "on" : "off");
	printf("property count %d\n", int(material.m_Properties.Count()));
	printf("texture count %d\n", int(material.m_Textures.Count()));
	printf("file size %d\n", int(bytes.Count()));
	printf("shader %s\n", material.m_Shader.c_str());

	for (int32 i = 0; i < material.m_Properties.Count(); i++)
	{
		const MaterialPropertyData_t& property = material.m_Properties[i];
		printf(
			"property %s: %s %g %g %g %g\n",
			property.m_Name.c_str(),
			GetPropertyTypeName(property.m_Type),
			double(property.m_Value[0]),
			double(property.m_Value[1]),
			double(property.m_Value[2]),
			double(property.m_Value[3]));
	}

	for (int32 i = 0; i < material.m_Textures.Count(); i++)
	{
		const MaterialTextureData_t& texture = material.m_Textures[i];
		printf(
			"texture %s: %s\n",
			GetSlotName(texture.m_Slot),
			texture.m_Path.c_str());
	}

	return 0;
}

static void PrintUsage()
{
	fprintf(
		stderr,
		"usage: matgen <input.mat.json> <output.mat>"
		" --content-root=<dir>\n"
		"       matgen --dump <file.mat>\n"
		"       matgen --version\n");
}

static int GenerateMaterial(
	const char* pInputPath,
	const char* pOutputPath,
	const char* pContentRoot)
{
	MaterialData_t material;
	CFixedString error;
	if (!CMaterialGenerator::Generate(
			pInputPath,
			pContentRoot,
			material,
			error))
	{
		return Fail(
			pInputPath,
			error.IsEmpty() ? "generation failed" : error.c_str());
	}

	CUtlVector<uint8> bytes;
	if (!CMaterialSerializer::Serialize(material, bytes))
	{
		return Fail(pOutputPath, "generated material validation failed");
	}
	if (!WriteFile(pOutputPath, bytes))
	{
		remove(pOutputPath);

		return Fail(pOutputPath, "failed to write file");
	}

	printf(
		"%s: %s, %s, %d properties, %d textures, %u bytes\n",
		pOutputPath,
		material.m_Shader.c_str(),
		GetQueueName(material.m_Queue),
		int(material.m_Properties.Count()),
		int(material.m_Textures.Count()),
		unsigned(bytes.Count()));

	return 0;
}

int main(int argc, char* argv[])
{
	if (argc >= 2 && strcmp(argv[1], "--dump") == 0)
	{
		if (argc == 3)
		{
			return DumpMaterial(argv[2]);
		}

		fprintf(stderr, "error: matgen: --dump takes one file\n");
		PrintUsage();

		return 2;
	}

	if (argc >= 2 && strcmp(argv[1], "--version") == 0)
	{
		if (argc == 2)
		{
			printf("matgen 1\nmaterial %u\n", unsigned(s_MaterialVersion));

			return 0;
		}

		fprintf(stderr, "error: matgen: --version takes no arguments\n");
		PrintUsage();

		return 2;
	}

	const char* pInputPath = CF_NULL;
	const char* pOutputPath = CF_NULL;
	const char* pContentRoot = CF_NULL;
	for (int32 i = 1; i < argc; i++)
	{
		const char* pArgument = argv[i];
		if (strncmp(pArgument, "--", 2) == 0)
		{
			if (strncmp(pArgument, "--content-root=", 15) != 0)
			{
				fprintf(
					stderr,
					"error: matgen: unknown option '%s'\n",
					pArgument);
				PrintUsage();

				return 2;
			}

			pContentRoot = pArgument + 15;
			if (!pContentRoot[0])
			{
				fprintf(stderr, "error: matgen: content root is empty\n");
				PrintUsage();

				return 2;
			}

			continue;
		}
		if (!pInputPath)
		{
			pInputPath = pArgument;

			continue;
		}
		if (!pOutputPath)
		{
			pOutputPath = pArgument;

			continue;
		}
		fprintf(
			stderr,
			"error: matgen: unexpected argument '%s'\n",
			pArgument);
		PrintUsage();

		return 2;
	}

	if (!pInputPath || !pOutputPath)
	{
		fprintf(
			stderr,
			"error: matgen: %s\n",
			pInputPath ? "missing output path" : "missing input path");
		PrintUsage();

		return 2;
	}
	if (!pContentRoot)
	{
		fprintf(stderr, "error: matgen: missing content root\n");
		PrintUsage();

		return 2;
	}

	return GenerateMaterial(pInputPath, pOutputPath, pContentRoot);
}