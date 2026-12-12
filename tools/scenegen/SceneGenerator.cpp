//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "SceneGenerator.h"
#include "scene/SceneSerializer.h"
#include "tools/common/FileIO.h"
#include "tools/common/JSONUtils.h"
#include "yyjson/yyjson.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static const size_t s_MaxStringLength = 65535;
static const size_t s_GUIDHexLength = 32;

static bool FailProperty(
	CFixedString& outError,
	const char* pMessage,
	int32 entityIndex,
	const std::string& typeName,
	const std::string& propertyName)
{
	char buffer[s_ErrorBufferSize];
	snprintf(
		buffer,
		sizeof(buffer),
		"%s (entity %d, component '%s', property '%s')",
		pMessage,
		entityIndex,
		typeName.c_str(),
		propertyName.c_str());
	outError = buffer;

	return false;
}

static bool ConvertSkyboxGUID(
	yyjson_val* pValue,
	AssetGUID_t& outGUID,
	CFixedString& outError)
{
	outGUID = AssetGUID_t();
	if (yyjson_is_null(pValue))
	{
		return true;
	}

	if (!yyjson_is_str(pValue))
	{
		return Fail(outError, "expected a guid string or null");
	}

	const std::string text(yyjson_get_str(pValue), yyjson_get_len(pValue));
	if (text.size() != s_GUIDHexLength ||
		!outGUID.ReadHex(text.c_str()) ||
		!outGUID.IsValid())
	{
		outGUID = AssetGUID_t();

		return FailValue(outError, "invalid guid", text);
	}

	return true;
}

static bool ConvertScalarElement(
	yyjson_val* pValue,
	int32 entityIndex,
	const std::string& typeName,
	const std::string& propertyName,
	SceneValueElement_t& outElement,
	CFixedString& outError)
{
	outElement = SceneValueElement_t();
	if (yyjson_is_null(pValue))
	{
		return true;
	}

	if (yyjson_is_bool(pValue))
	{
		outElement.m_Type = SceneValueType_t::Bool;
		outElement.m_Bool = yyjson_get_bool(pValue);

		return true;
	}

	if (yyjson_is_int(pValue))
	{
		int64 value;
		if (yyjson_is_uint(pValue))
		{
			const uint64 unsignedValue = yyjson_get_uint(pValue);
			if (unsignedValue > uint64(INT_MAX))
			{
				return FailProperty(
					outError,
					"integer out of range",
					entityIndex,
					typeName,
					propertyName);
			}

			value = int64(unsignedValue);
		}
		else
		{
			value = yyjson_get_sint(pValue);
			if (value < int64(INT_MIN) ||
				value > int64(INT_MAX))
			{
				return FailProperty(
					outError,
					"integer out of range",
					entityIndex,
					typeName,
					propertyName);
			}
		}

		outElement.m_Type = SceneValueType_t::Int;
		outElement.m_Int = int32(value);

		return true;
	}

	if (yyjson_is_real(pValue))
	{
		const double floatValue = yyjson_get_real(pValue);
		if (floatValue != floatValue ||
			floatValue > DBL_MAX ||
			floatValue < -DBL_MAX)
		{
			return FailProperty(
				outError,
				"floating point value out of range",
				entityIndex,
				typeName,
				propertyName);
		}

		outElement.m_Type = SceneValueType_t::Float;
		outElement.m_Float = floatValue;

		return true;
	}

	if (yyjson_is_str(pValue))
	{
		const std::string text(
			yyjson_get_str(pValue),
			yyjson_get_len(pValue));
		if (text.size() > s_MaxStringLength ||
			text.find('\0') != std::string::npos)
		{
			return FailProperty(
				outError,
				"invalid string value",
				entityIndex,
				typeName,
				propertyName);
		}

		outElement.m_Type = SceneValueType_t::String;
		outElement.m_String = CFixedString(text);

		return true;
	}

	return FailProperty(
		outError,
		"expected a scalar value",
		entityIndex,
		typeName,
		propertyName);
}

static bool ConvertPropertyValue(
	yyjson_val* pValue,
	int32 entityIndex,
	const std::string& typeName,
	const std::string& propertyName,
	SceneValue_t& outValue,
	CFixedString& outError)
{
	outValue = SceneValue_t();
	if (yyjson_is_arr(pValue))
	{
		const size_t count = yyjson_arr_size(pValue);
		if (count > size_t(s_MaxSceneArrayCount))
		{
			return FailProperty(
				outError,
				"array too large",
				entityIndex,
				typeName,
				propertyName);
		}

		outValue.m_Type = SceneValueType_t::Array;
		outValue.m_Elements.SetCount(int32(count));
		for (size_t i = 0; i < count; i++)
		{
			if (!ConvertScalarElement(
					yyjson_arr_get(pValue, i),
					entityIndex,
					typeName,
					propertyName,
					outValue.m_Elements[int32(i)],
					outError))
			{
				return false;
			}
		}

		return true;
	}

	if (yyjson_is_obj(pValue))
	{
		return FailProperty(
			outError,
			"expected a scalar or array value",
			entityIndex,
			typeName,
			propertyName);
	}

	SceneValueElement_t element;
	if (!ConvertScalarElement(
			pValue,
			entityIndex,
			typeName,
			propertyName,
			element,
			outError))
	{
		return false;
	}

	static_cast<SceneValueElement_t&>(outValue) = element;

	return true;
}

static bool ParseComponent(
	const std::string& typeName,
	yyjson_val* pProperties,
	int32 entityIndex,
	SceneComponentData_t& outComponent,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pProperties))
	{
		return FailValue(
			outError,
			"expected an object for component",
			typeName);
	}

	if (HasDuplicateKeys(pProperties))
	{
		return FailValue(
			outError,
			"duplicate property in component",
			typeName);
	}

	outComponent.m_TypeName = CFixedString(typeName);
	yyjson_obj_iter iter = yyjson_obj_iter_with(pProperties);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string name(
			yyjson_get_str(pKey),
			yyjson_get_len(pKey));
		if (name.empty() ||
			name.size() > s_MaxStringLength ||
			name.find('\0') != std::string::npos)
		{
			return FailProperty(
				outError,
				"invalid property name",
				entityIndex,
				typeName,
				name);
		}

		ScenePropertyData_t property;
		property.m_Name = CFixedString(name);
		if (!ConvertPropertyValue(
				yyjson_obj_iter_get_val(pKey),
				entityIndex,
				typeName,
				name,
				property.m_Value,
				outError))
		{
			return false;
		}

		outComponent.m_Properties.AddToTail(property);
	}

	return true;
}

static bool ParseParent(
	yyjson_val* pValue,
	int32 index,
	int32 entityCount,
	int32& outParent,
	CFixedString& outError)
{
	outParent = -1;
	if (yyjson_is_null(pValue))
	{
		return true;
	}

	if (!yyjson_is_int(pValue))
	{
		return Fail(outError, "entity parent must be an integer or null");
	}

	int64 value;
	if (yyjson_is_uint(pValue))
	{
		const uint64 unsignedValue = yyjson_get_uint(pValue);
		if (unsignedValue > uint64(INT_MAX))
		{
			return Fail(outError, "entity parent is out of range");
		}

		value = int64(unsignedValue);
	}
	else
	{
		value = yyjson_get_sint(pValue);
	}

	if (value < 0 || value >= entityCount || value == index)
	{
		return Fail(outError, "entity parent is out of range");
	}

	outParent = int32(value);

	return true;
}

static bool ParseEntity(
	yyjson_val* pEntity,
	int32 index,
	int32 entityCount,
	SceneEntityData_t& outEntity,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pEntity))
	{
		return Fail(outError, "scene entity must be an object");
	}

	if (HasDuplicateKeys(pEntity))
	{
		return Fail(outError, "duplicate entity key");
	}

	yyjson_obj_iter iter = yyjson_obj_iter_with(pEntity);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pValue = yyjson_obj_iter_get_val(pKey);
		if (key == "name")
		{
			std::string name;
			if (!ConvertString(
				pValue,
				"entity name",
				s_MaxStringLength,
				true,
				name,
				outError))
			{
				return false;
			}

			outEntity.m_Name = CFixedString(name);
		}
		else if (key == "parent")
		{
			if (!ParseParent(
					pValue,
					index,
					entityCount,
					outEntity.m_ParentIndex,
					outError))
			{
				return false;
			}
		}
		else if (key == "components")
		{
			if (!yyjson_is_obj(pValue))
			{
				return Fail(
					outError,
					"entity components must be an object");
			}

			if (HasDuplicateKeys(pValue))
			{
				return Fail(
					outError,
					"duplicate component type");
			}

			yyjson_obj_iter componentIter =
				yyjson_obj_iter_with(pValue);
			yyjson_val* pComponentKey;
			while ((pComponentKey =
					yyjson_obj_iter_next(&componentIter)))
			{
				const std::string typeName(
					yyjson_get_str(pComponentKey),
					yyjson_get_len(pComponentKey));
				if (typeName.empty() || typeName.size() > s_MaxStringLength ||
					typeName.find('\0') != std::string::npos)
				{
					return Fail(
						outError,
						"invalid component type name");
				}

				SceneComponentData_t component;
				if (!ParseComponent(
						typeName,
						yyjson_obj_iter_get_val(pComponentKey),
						index,
						component,
						outError))
				{
					return false;
				}

				outEntity.m_Components.AddToTail(component);
			}
		}
		else
		{
			return FailValue(outError, "unknown entity key", key);
		}
	}

	return true;
}

static bool ParseFog(
	yyjson_val* pValue,
	SceneData_t& outData,
	CFixedString& outError)
{
	outData.m_HasFog = false;
	if (yyjson_is_null(pValue))
	{
		return true;
	}

	if (!yyjson_is_obj(pValue))
	{
		return Fail(outError, "scene fog must be an object");
	}

	if (HasDuplicateKeys(pValue))
	{
		return Fail(outError, "duplicate fog key");
	}

	SceneFog_t fog;
	yyjson_obj_iter iter = yyjson_obj_iter_with(pValue);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pField = yyjson_obj_iter_get_val(pKey);
		if (key == "color")
		{
			if (!yyjson_is_arr(pField) || yyjson_arr_size(pField) != 3)
			{
				return Fail(outError, "fog color must be an array of 3 numbers");
			}

			float32 channels[3];
			for (size_t i = 0; i < 3; i++)
			{
				if (!ConvertNumber(yyjson_arr_get(pField, i), channels[i]))
				{
					return Fail(
						outError,
						"fog color must be an array of 3 numbers");
				}
			}

			fog.m_R = channels[0];
			fog.m_G = channels[1];
			fog.m_B = channels[2];
		}
		else if (key == "density")
		{
			if (!ConvertNumber(pField, fog.m_Density))
			{
				return Fail(outError, "fog density must be a number");
			}
		}
		else if (key == "heightFalloff")
		{
			if (!ConvertNumber(pField, fog.m_HeightFalloff))
			{
				return Fail(
					outError,
					"fog heightFalloff must be a number");
			}
		}
		else if (key == "height")
		{
			if (!ConvertNumber(pField, fog.m_Height))
			{
				return Fail(outError, "fog height must be a number");
			}
		}
		else if (key == "startDistance")
		{
			if (!ConvertNumber(pField, fog.m_StartDistance))
			{
				return Fail(
					outError,
					"fog startDistance must be a number");
			}
		}
		else if (key == "maxOpacity")
		{
			if (!ConvertNumber(pField, fog.m_MaxOpacity))
			{
				return Fail(
					outError,
					"fog maxOpacity must be a number");
			}
		}
		else
		{
			return FailValue(outError, "unknown fog key", key);
		}
	}

	if (fog.m_Density < 0.0f ||
		fog.m_HeightFalloff < 0.0f ||
		fog.m_StartDistance < 0.0f ||
		fog.m_MaxOpacity < 0.0f ||
		fog.m_MaxOpacity > 1.0f)
	{
		return Fail(outError, "fog value is out of range");
	}

	outData.m_Fog = fog;
	outData.m_HasFog = true;

	return true;
}

static bool ParseWind(
	yyjson_val* pValue,
	SceneData_t& outData,
	CFixedString& outError)
{
	outData.m_HasWind = false;
	if (yyjson_is_null(pValue))
	{
		return true;
	}

	if (!yyjson_is_obj(pValue))
	{
		return Fail(outError, "scene wind must be an object");
	}

	if (HasDuplicateKeys(pValue))
	{
		return Fail(outError, "duplicate wind key");
	}

	SceneWind_t wind;
	yyjson_obj_iter iter = yyjson_obj_iter_with(pValue);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pField = yyjson_obj_iter_get_val(pKey);
		if (key == "direction")
		{
			if (!yyjson_is_arr(pField) || yyjson_arr_size(pField) != 2)
			{
				return Fail(
					outError,
					"wind direction must be an array of 2 numbers");
			}

			float32 channels[2];
			for (size_t i = 0; i < 2; i++)
			{
				if (!ConvertNumber(yyjson_arr_get(pField, i), channels[i]))
				{
					return Fail(
						outError,
						"wind direction must be an array of 2 numbers");
				}
			}

			wind.m_DirectionX = channels[0];
			wind.m_DirectionZ = channels[1];
		}
		else if (key == "strength")
		{
			if (!ConvertNumber(pField, wind.m_Strength))
			{
				return Fail(outError, "wind strength must be a number");
			}
		}
		else if (key == "speed")
		{
			if (!ConvertNumber(pField, wind.m_Speed))
			{
				return Fail(outError, "wind speed must be a number");
			}
		}
		else
		{
			return FailValue(outError, "unknown wind key", key);
		}
	}

	const double directionLengthSq =
		double(wind.m_DirectionX) * double(wind.m_DirectionX) +
		double(wind.m_DirectionZ) * double(wind.m_DirectionZ);
	if (directionLengthSq <= 0.0 ||
		wind.m_Strength < 0.0f ||
		wind.m_Speed < 0.0f)
	{
		return Fail(outError, "wind value is out of range");
	}

	const double inverseLength = 1.0 / sqrt(directionLengthSq);
	wind.m_DirectionX = float32(wind.m_DirectionX * inverseLength);
	wind.m_DirectionZ = float32(wind.m_DirectionZ * inverseLength);
	outData.m_Wind = wind;
	outData.m_HasWind = true;

	return true;
}

static bool ParseRoot(
	yyjson_val* pRoot,
	SceneData_t& outData,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pRoot))
	{
		return Fail(outError, "scene root must be an object");
	}

	if (HasDuplicateKeys(pRoot))
	{
		return Fail(outError, "duplicate scene key");
	}

	bool hasEntities = false;
	yyjson_obj_iter iter = yyjson_obj_iter_with(pRoot);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pValue = yyjson_obj_iter_get_val(pKey);
		if (key == "skybox")
		{
			if (!ConvertSkyboxGUID(pValue, outData.m_SkyboxGUID, outError))
			{
				return false;
			}
		}
		else if (key == "fog")
		{
			if (!ParseFog(pValue, outData, outError))
			{
				return false;
			}
		}
		else if (key == "wind")
		{
			if (!ParseWind(pValue, outData, outError))
			{
				return false;
			}
		}
		else if (key == "entities")
		{
			if (!yyjson_is_arr(pValue))
			{
				return Fail(outError, "scene entities must be an array");
			}

			hasEntities = true;
			const size_t count = yyjson_arr_size(pValue);
			if (count > size_t(INT_MAX))
			{
				return Fail(outError, "too many scene entities");
			}

			for (size_t i = 0; i < count; i++)
			{
				SceneEntityData_t entity;
				if (!ParseEntity(
						yyjson_arr_get(pValue, i),
						int32(i),
						int32(count),
						entity,
						outError))
				{
					return false;
				}

				outData.m_Entities.AddToTail(entity);
			}
		}
		else
		{
			return FailValue(outError, "unknown scene key", key);
		}
	}

	if (!hasEntities)
	{
		return Fail(outError, "missing scene entities");
	}

	if (outData.HasParentCycle())
	{
		return Fail(outError, "scene entity parents form a cycle");
	}

	return true;
}

bool CSceneGenerator::Generate(
	const char* pPath,
	SceneData_t& outData,
	CFixedString& outError)
{
	CUtlVector<uint8> bytes;
	yyjson_doc* pDocument = CF_NULL;
	if (!ReadJsonFile(pPath, bytes, pDocument, outError))
	{
		return false;
	}

	SceneData_t data;
	const bool isParsed = ParseRoot(
		yyjson_doc_get_root(pDocument),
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

static void PrintSceneString(const char* pText)
{
	putchar('"');
	for (const char* pChar = pText; *pChar; pChar++)
	{
		const unsigned char character = static_cast<unsigned char>(*pChar);
		if (character == '"' || character == '\\')
		{
			putchar('\\');
			putchar(character);
		}
		else if (character == '\n')
		{
			printf("\\n");
		}
		else if (character == '\r')
		{
			printf("\\r");
		}
		else if (character == '\t')
		{
			printf("\\t");
		}
		else if (character < 0x20)
		{
			printf("\\u%04x", character);
		}
		else
		{
			putchar(character);
		}
	}
	putchar('"');
}

static void PrintSceneElement(const SceneValueElement_t& element)
{
	switch (element.m_Type)
	{
		case SceneValueType_t::Null:
			printf("null");

			break;
		case SceneValueType_t::Bool:
			printf(element.m_Bool ? "true" : "false");

			break;
		case SceneValueType_t::Int:
			printf("%d", element.m_Int);

			break;
		case SceneValueType_t::Float:
			printf("%g", element.m_Float);

			break;
		case SceneValueType_t::String:
			PrintSceneString(element.m_String.c_str());

			break;
		case SceneValueType_t::Array:
			printf("null");

			break;
	}
}

static void PrintSceneValue(const SceneValue_t& value)
{
	if (value.m_Type != SceneValueType_t::Array)
	{
		PrintSceneElement(value);

		return;
	}

	printf("[");
	for (int32 i = 0; i < value.m_Elements.Count(); i++)
	{
		if (i > 0)
		{
			printf(", ");
		}

		PrintSceneElement(value.m_Elements[i]);
	}
	printf("]");
}

static int DumpScene(const char* pPath)
{
	CUtlVector<uint8> bytes;
	if (!ReadFile(pPath, bytes))
	{
		return Fail(pPath, "failed to read file");
	}

	SceneData_t scene;
	if (!CSceneSerializer::Deserialize(bytes, scene))
	{
		return Fail(pPath, "invalid scene");
	}

	printf("magic SCNE\n");
	printf("version %u\n", unsigned(s_SceneVersion));
	printf("entity count %d\n", int(scene.m_Entities.Count()));
	if (scene.m_SkyboxGUID.IsValid())
	{
		char guidBuffer[33];
		scene.m_SkyboxGUID.WriteHex(guidBuffer);
		printf("skybox %s\n", guidBuffer);
	}
	else
	{
		printf("skybox null\n");
	}
	if (scene.m_HasFog)
	{
		const SceneFog_t& fog = scene.m_Fog;
		printf(
			"fog %g %g %g %g %g %g %g %g\n",
			double(fog.m_R),
			double(fog.m_G),
			double(fog.m_B),
			double(fog.m_Density),
			double(fog.m_HeightFalloff),
			double(fog.m_Height),
			double(fog.m_StartDistance),
			double(fog.m_MaxOpacity));
	}
	else
	{
		printf("fog none\n");
	}
	if (scene.m_HasWind)
	{
		const SceneWind_t& wind = scene.m_Wind;
		printf(
			"wind %g %g %g %g\n",
			double(wind.m_DirectionX),
			double(wind.m_DirectionZ),
			double(wind.m_Strength),
			double(wind.m_Speed));
	}
	else
	{
		printf("wind none\n");
	}
	printf("file size %d\n", int(bytes.Count()));

	for (int32 i = 0; i < scene.m_Entities.Count(); i++)
	{
		const SceneEntityData_t& entity = scene.m_Entities[i];
		printf("entity %d: ", i);
		PrintSceneString(entity.m_Name.c_str());
		if (entity.m_ParentIndex < 0)
		{
			printf(" parent null\n");
		}
		else
		{
			printf(" parent %d\n", entity.m_ParentIndex);
		}

		for (int32 c = 0; c < entity.m_Components.Count(); c++)
		{
			const SceneComponentData_t& component =
				entity.m_Components[c];
			printf("  component %s\n", component.m_TypeName.c_str());
			for (int32 propertyIndex = 0;
				propertyIndex < component.m_Properties.Count();
				propertyIndex++)
			{
				const ScenePropertyData_t& property =
					component.m_Properties[propertyIndex];
				printf("    %s: ", property.m_Name.c_str());
				PrintSceneValue(property.m_Value);
				printf("\n");
			}
		}
	}

	return 0;
}

static void PrintUsage()
{
	fprintf(
		stderr,
		"usage: scenegen <input.scene.json> <output.scene>\n"
		"       scenegen --dump <file.scene>\n"
		"       scenegen --version\n");
}

static int GenerateSceneFile(const char* pInputPath, const char* pOutputPath)
{
	SceneData_t scene;
	CFixedString error;
	if (!CSceneGenerator::Generate(pInputPath, scene, error))
	{
		return Fail(
			pInputPath,
			error.IsEmpty() ? "generation failed" : error.c_str());
	}

	CUtlVector<uint8> bytes;
	if (!CSceneSerializer::Serialize(scene, bytes))
	{
		return Fail(pOutputPath, "generated scene validation failed");
	}

	if (!WriteFile(pOutputPath, bytes))
	{
		remove(pOutputPath);

		return Fail(pOutputPath, "failed to write file");
	}

	printf(
		"%s: %d entities, %u bytes\n",
		pOutputPath,
		int(scene.m_Entities.Count()),
		unsigned(bytes.Count()));

	return 0;
}

int main(int argc, char* argv[])
{
	if (argc >= 2 && strcmp(argv[1], "--version") == 0)
	{
		if (argc == 2)
		{
			printf(
				"scenegen 1\nscene %u\n",
				unsigned(s_SceneVersion));

			return 0;
		}

		fprintf(stderr, "error: scenegen: --version takes no arguments\n");
		PrintUsage();

		return 2;
	}

	if (argc == 3 && strcmp(argv[1], "--dump") == 0)
	{
		return DumpScene(argv[2]);
	}

	if (argc == 3)
	{
		return GenerateSceneFile(argv[1], argv[2]);
	}

	PrintUsage();

	return 2;
}