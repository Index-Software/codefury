//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "TerrainGenerator.h"
#include "terrain/TerrainData.h"
#include "terrain/TerrainSerializer.h"
#include "renderer/texture/ColorSpace.h"
#include "renderer/texture/TextureData.h"
#include "renderer/texture/TextureSerializer.h"
#include "tools/common/FileIO.h"
#include "tools/common/JSONUtils.h"
#include "tools/common/TextureEncode.h"
#include "yyjson/yyjson.h"
#include <algorithm>
#include <ctype.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <set>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <filesystem>

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

static const size_t s_MaxPathLength = 2048;
static const int32 s_WorldFixedHeaderSize = 33;
static const int32 s_PaletteEntrySize = 36;
static const int32 s_RegionHeaderSize = 28;
static const int32 s_NodeRecordSize = 52;

struct SourceImage_t
{
	bool m_HasFile;
	bool m_HasTiles;
	bool m_HasGrid;
	bool m_HasSize;
	bool m_HasResolution;
	std::string m_File;
	std::string m_Tiles;
	int32 m_GridX;
	int32 m_GridY;
	int32 m_SizeX;
	int32 m_SizeY;
	double m_Resolution;

	SourceImage_t() :
		m_HasFile(false),
		m_HasTiles(false),
		m_HasGrid(false),
		m_HasSize(false),
		m_HasResolution(false),
		m_GridX(1),
		m_GridY(1),
		m_SizeX(0),
		m_SizeY(0),
		m_Resolution(0.0)
	{
	}
};

struct PaletteInput_t
{
	uint8 m_R;
	uint8 m_G;
	uint8 m_B;
	AssetGUID_t m_GUID;
	AssetGUID_t m_DetailNormalGUID;
	float32 m_Tiling;
	std::string m_ColorText;

	PaletteInput_t() :
		m_R(0),
		m_G(0),
		m_B(0),
		m_Tiling(0.0f)
	{
	}
};

struct TerrainConfig_t
{
	double m_SampleSpacing;
	bool m_HasSampleSpacing;
	float32 m_HeightMin;
	float32 m_HeightMax;
	bool m_HasHeightRange;
	double m_RegionSize;
	SourceImage_t m_Height;
	bool m_HasHeight;
	SourceImage_t m_BaseColor;
	bool m_HasBaseColor;
	SourceImage_t m_MaterialMask;
	bool m_HasMaterialMask;
	std::vector<PaletteInput_t> m_Palette;
	bool m_HasPalette;
	int64 m_MaterialLevels;
	bool m_HasMaterialLevels;
	int64 m_WeightsSize;
	int64 m_BaseColorTileSize;
	uint32 m_NodesPerSide;
	uint32 m_LevelCount;
	uint32 m_RegionLevel;
	uint32 m_RegionsPerSide;
	uint32 m_MaterialLevelsEffective;
	uint32 m_BaseColorMinLevel;
	uint8_t m_DetailBlend;

	TerrainConfig_t() :
		m_SampleSpacing(0.0),
		m_HasSampleSpacing(false),
		m_HeightMin(0.0f),
		m_HeightMax(0.0f),
		m_HasHeightRange(false),
		m_RegionSize(2048.0),
		m_HasHeight(false),
		m_HasBaseColor(false),
		m_HasMaterialMask(false),
		m_HasPalette(false),
		m_MaterialLevels(0),
		m_HasMaterialLevels(false),
		m_WeightsSize(32),
		m_BaseColorTileSize(256),
		m_NodesPerSide(0),
		m_LevelCount(0),
		m_RegionLevel(0),
		m_RegionsPerSide(1),
		m_MaterialLevelsEffective(0),
		m_BaseColorMinLevel(0xFF),
		m_DetailBlend(uint8_t(TerrainDetailBlend_t::Replace))
	{
	}
};

struct LoadedHeight_t
{
	uint32 m_SamplesPerSide;
	std::vector<uint16_t> m_RawSamples;
	std::vector<float32> m_Heights;

	LoadedHeight_t() :
		m_SamplesPerSide(0)
	{
	}
};

struct RgbImage_t
{
	uint32 m_Width;
	uint32 m_Height;
	std::vector<uint8_t> m_Pixels;
	std::vector<uint8_t> m_PaletteIndices;

	RgbImage_t() :
		m_Width(0),
		m_Height(0)
	{
	}
};

struct TerrainBuild_t
{
	TerrainConfig_t m_Config;
	LoadedHeight_t m_Height;
	RgbImage_t m_BaseColor;
	RgbImage_t m_MaterialMask;
};

struct SourceContext_t
{
	std::filesystem::path m_InputDirectory;
	std::filesystem::path m_TerrainDirectory;
	std::string m_Stem;
};

struct NodeCoord_t
{
	uint32 m_Level;
	uint32 m_IX;
	uint32 m_IZ;

	NodeCoord_t() :
		m_Level(0),
		m_IX(0),
		m_IZ(0)
	{
	}

	NodeCoord_t(uint32 level, uint32 ix, uint32 iz) :
		m_Level(level),
		m_IX(ix),
		m_IZ(iz)
	{
	}
};

struct RawHeightTile_t
{
	uint32 m_Width;
	uint32 m_Height;
	std::vector<uint16_t> m_Samples;

	RawHeightTile_t() :
		m_Width(0),
		m_Height(0)
	{
	}
};

struct PaletteRanking_t
{
	const float32* m_pSums;

	bool operator()(int32 left, int32 right) const
	{
		if (m_pSums[left] != m_pSums[right])
		{
			return m_pSums[left] > m_pSums[right];
		}

		return left < right;
	}
};

struct FnvHash_t
{
	uint64 m_Hash;

	FnvHash_t() :
		m_Hash(14695981039346656037ULL)
	{
	}

	void AddByte(uint8 value)
	{
		m_Hash ^= uint64(value);
		m_Hash *= 1099511628211ULL;
	}

	void AddBytes(const void* pData, size_t size)
	{
		const uint8* pBytes = reinterpret_cast<const uint8*>(pData);
		for (size_t i = 0; i < size; i++)
		{
			AddByte(pBytes[i]);
		}
	}

	void AddUint16(uint16 value)
	{
		AddByte(uint8(value));
		AddByte(uint8(value >> 8));
	}

	void AddUint32(uint32 value)
	{
		for (int32 i = 0; i < 4; i++)
		{
			AddByte(uint8(value >> (i * 8)));
		}
	}

	void AddUint64(uint64 value)
	{
		for (int32 i = 0; i < 8; i++)
		{
			AddByte(uint8(value >> (i * 8)));
		}
	}

	void AddFloat32(float32 value)
	{
		uint32 bits = 0;
		memcpy(&bits, &value, sizeof(bits));
		AddUint32(bits);
	}

	void AddFloat64(double value)
	{
		uint64 bits = 0;
		memcpy(&bits, &value, sizeof(bits));
		AddUint64(bits);
	}
};

static bool IsPowerOfTwo(uint32 value)
{
	return value != 0 && (value & (value - 1)) == 0;
}

static uint32 Log2(uint32 value)
{
	uint32 result = 0;
	while ((uint32(1) << result) < value)
	{
		result++;
	}

	return result;
}

static bool IsFiniteDouble(double value)
{
	return value == value && value <= double(DBL_MAX) &&
		value >= -double(DBL_MAX);
}

static int32 HexDigitValue(char character)
{
	if (character >= '0' && character <= '9')
	{
		return character - '0';
	}

	if (character >= 'a' && character <= 'f')
	{
		return character - 'a' + 10;
	}

	if (character >= 'A' && character <= 'F')
	{
		return character - 'A' + 10;
	}

	return -1;
}

static bool ParseHexColour(
	const std::string& text,
	uint8& outR,
	uint8& outG,
	uint8& outB)
{
	if (text.size() != 7 || text[0] != '#')
	{
		return false;
	}

	uint8 channels[3] = { 0, 0, 0 };
	for (int32 i = 0; i < 3; i++)
	{
		const int32 high = HexDigitValue(text[size_t(1 + i * 2)]);
		const int32 low = HexDigitValue(text[size_t(2 + i * 2)]);
		if (high < 0 || low < 0)
		{
			return false;
		}

		channels[i] = uint8((high << 4) | low);
	}

	outR = channels[0];
	outG = channels[1];
	outB = channels[2];

	return true;
}

static bool ParseGUIDHex(const std::string& text, AssetGUID_t& outGUID)
{
	outGUID = AssetGUID_t();
	if (text.size() != 32)
	{
		return false;
	}

	for (int32 i = 0; i < 16; i++)
	{
		const int32 high = HexDigitValue(text[size_t(i * 2)]);
		const int32 low = HexDigitValue(text[size_t(i * 2 + 1)]);
		if (high < 0 || low < 0)
		{
			return false;
		}

		outGUID.m_Data[i] = uint8((high << 4) | low);
	}

	return true;
}

static std::string ToLower(const std::string& text)
{
	std::string result = text;
	for (size_t i = 0; i < result.size(); i++)
	{
		result[i] = char(tolower((unsigned char)result[i]));
	}

	return result;
}

static std::string GetExtension(const std::string& text)
{
	const size_t position = text.rfind('.');
	if (position == std::string::npos)
	{
		return "";
	}

	return ToLower(text.substr(position));
}

static bool EndsWith(const std::string& text, const std::string& suffix)
{
	return text.size() >= suffix.size() &&
		text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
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

static bool IsCanonicalRelativePath(const std::string& text)
{
	size_t start = 0;
	while (start <= text.size())
	{
		const size_t slash = text.find('/', start);
		const size_t length = slash == std::string::npos
			? text.size() - start
			: slash - start;
		if (length == 0 ||
			(length == 1 && text[start] == '.') ||
			(length == 2 && text[start] == '.' &&
				text[start + 1] == '.'))
		{
			return false;
		}

		if (slash == std::string::npos)
		{
			break;
		}

		start = slash + 1;
	}

	return true;
}

static bool ResolveSourcePath(
	const SourceContext_t& context,
	const std::string& relativeText,
	std::filesystem::path& outPath,
	CFixedString& outError)
{
	if (relativeText.find('\\') != std::string::npos)
	{
		return FailValue(outError, "source path uses a backslash", relativeText);
	}

	const std::filesystem::path relativePath(relativeText);
	if (relativePath.is_absolute() ||
		(!relativeText.empty() && relativeText[0] == '/'))
	{
		return FailValue(outError, "source path is absolute", relativeText);
	}

	if (!IsCanonicalRelativePath(relativeText))
	{
		return FailValue(outError, "source path is not canonical", relativeText);
	}

	std::error_code error;
	const std::filesystem::path resolved = std::filesystem::canonical(
		context.m_InputDirectory / relativePath,
		error);
	const bool isRegularFile = !error &&
		std::filesystem::is_regular_file(resolved, error);
	if (error || !isRegularFile)
	{
		return FailValue(outError, "source file not found", relativeText);
	}

	if (!IsPathUnder(context.m_TerrainDirectory, resolved))
	{
		return FailValue(
			outError,
			"source path is outside the terrain folder",
			relativeText);
	}

	outPath = resolved;

	return true;
}

static bool ExpandTilePattern(
	const std::string& pattern,
	int32 tileX,
	int32 tileY,
	std::string& outText,
	CFixedString& outError)
{
	const size_t xPosition = pattern.find("{x}");
	const size_t yPosition = pattern.find("{y}");
	const bool hasSingleX = xPosition != std::string::npos &&
		pattern.find("{x}", xPosition + 3) == std::string::npos;
	const bool hasSingleY = yPosition != std::string::npos &&
		pattern.find("{y}", yPosition + 3) == std::string::npos;
	if (!hasSingleX || !hasSingleY)
	{
		return FailValue(
			outError,
			"tile pattern must contain {x} and {y}",
			pattern);
	}

	outText = pattern;
	std::string xText = std::to_string(tileX);
	std::string yText = std::to_string(tileY);
	outText.replace(xPosition, 3, xText);
	const size_t replacedY = outText.find("{y}");
	outText.replace(replacedY, 3, yText);

	return true;
}

static bool ConvertDouble(
	yyjson_val* pValue,
	const char* pDescription,
	double& outValue,
	CFixedString& outError)
{
	if (!yyjson_is_num(pValue))
	{
		return FailValue(outError, "expected a number for", pDescription);
	}

	const double value = yyjson_get_num(pValue);
	if (!IsFiniteDouble(value))
	{
		return FailValue(outError, "number is out of range for", pDescription);
	}

	outValue = value;

	return true;
}

static bool ConvertFloatValue(
	yyjson_val* pValue,
	const char* pDescription,
	float32& outValue,
	CFixedString& outError)
{
	double value = 0.0;
	if (!ConvertDouble(pValue, pDescription, value, outError))
	{
		return false;
	}

	if (value > double(FLT_MAX) || value < -double(FLT_MAX))
	{
		return FailValue(outError, "number is out of range for", pDescription);
	}

	outValue = float32(value);

	return true;
}

static bool ConvertInteger(
	yyjson_val* pValue,
	const char* pDescription,
	int64& outValue,
	CFixedString& outError)
{
	if (!yyjson_is_num(pValue))
	{
		return FailValue(outError, "expected an integer for", pDescription);
	}

	const double value = yyjson_get_num(pValue);
	if (!IsFiniteDouble(value) || value != floor(value) ||
		value < double(INT64_MIN) || value > double(INT64_MAX))
	{
		return FailValue(outError, "expected an integer for", pDescription);
	}

	outValue = int64(value);

	return true;
}

static bool FailUnknownKey(
	CFixedString& outError,
	const char* pDescription,
	const std::string& key)
{
	char buffer[s_ErrorBufferSize];
	snprintf(
		buffer,
		sizeof(buffer),
		"unknown key in %s '%s'",
		pDescription,
		key.c_str());
	outError = buffer;

	return false;
}

static bool ParseSizePair(
	yyjson_val* pValue,
	const char* pDescription,
	int32& outX,
	int32& outY,
	CFixedString& outError)
{
	if (!yyjson_is_arr(pValue) || yyjson_arr_size(pValue) != 2)
	{
		return FailValue(outError, "expected a pair of integers for", pDescription);
	}

	int64 values[2] = { 0, 0 };
	for (size_t i = 0; i < 2; i++)
	{
		if (!ConvertInteger(
				yyjson_arr_get(pValue, i),
				pDescription,
				values[i],
				outError) ||
			values[i] <= 0 || values[i] > int64(INT_MAX))
		{
			return FailValue(
				outError,
				"expected a positive pair of integers for",
				pDescription);
		}
	}

	outX = int32(values[0]);
	outY = int32(values[1]);

	return true;
}

static bool ParseSourceObject(
	yyjson_val* pValue,
	const char* pDescription,
	bool allowResolution,
	bool allowSize,
	SourceImage_t& outSource,
	CFixedString& outError)
{
	if (!yyjson_is_obj(pValue))
	{
		return FailValue(outError, "expected an object for", pDescription);
	}

	if (HasDuplicateKeys(pValue))
	{
		return FailValue(outError, "duplicate key in", pDescription);
	}

	yyjson_obj_iter iter = yyjson_obj_iter_with(pValue);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pField = yyjson_obj_iter_get_val(pKey);
		if (key == "file")
		{
			if (!ConvertString(
					pField,
					pDescription,
					s_MaxPathLength,
					false,
					outSource.m_File,
					outError))
			{
				return false;
			}

			outSource.m_HasFile = true;
		}
		else if (key == "tiles")
		{
			if (!ConvertString(
					pField,
					pDescription,
					s_MaxPathLength,
					false,
					outSource.m_Tiles,
					outError))
			{
				return false;
			}

			outSource.m_HasTiles = true;
		}
		else if (key == "grid")
		{
			if (!ParseSizePair(
					pField,
					pDescription,
					outSource.m_GridX,
					outSource.m_GridY,
					outError))
			{
				return false;
			}

			outSource.m_HasGrid = true;
		}
		else if (key == "size" && allowSize)
		{
			if (!ParseSizePair(
					pField,
					pDescription,
					outSource.m_SizeX,
					outSource.m_SizeY,
					outError))
			{
				return false;
			}

			outSource.m_HasSize = true;
		}
		else if (key == "resolution" && allowResolution)
		{
			if (!ConvertDouble(
					pField,
					pDescription,
					outSource.m_Resolution,
					outError) ||
				outSource.m_Resolution <= 0.0)
			{
				return FailValue(
					outError,
					"resolution must be positive for",
					pDescription);
			}

			outSource.m_HasResolution = true;
		}
		else
		{
			return FailUnknownKey(outError, pDescription, key);
		}
	}

	if (outSource.m_HasFile == outSource.m_HasTiles)
	{
		return FailValue(
			outError,
			"expected exactly one of file or tiles for",
			pDescription);
	}

	if (outSource.m_HasTiles && !outSource.m_HasGrid)
	{
		return FailValue(
			outError,
			"tiles requires a grid for",
			pDescription);
	}

	if (outSource.m_HasFile && outSource.m_HasGrid)
	{
		return FailValue(
			outError,
			"grid requires tiles for",
			pDescription);
	}

	if (outSource.m_HasGrid &&
		outSource.m_GridX != outSource.m_GridY)
	{
		return Fail(
			outError,
			"tile grid must be square");
	}

	if (allowResolution && !outSource.m_HasResolution)
	{
		return FailValue(
			outError,
			"resolution is required for",
			pDescription);
	}

	return true;
}

static bool ParsePalette(
	yyjson_val* pValue,
	TerrainConfig_t& outConfig,
	CFixedString& outError)
{
	if (!yyjson_is_arr(pValue))
	{
		return Fail(outError, "palette must be an array");
	}

	const size_t count = yyjson_arr_size(pValue);
	if (count == 0 || count > size_t(s_TerrainMaxPalette))
	{
		return Fail(outError, "palette must contain 1 to 16 entries");
	}

	outConfig.m_HasPalette = true;
	for (size_t i = 0; i < count; i++)
	{
		yyjson_val* pEntry = yyjson_arr_get(pValue, i);
		if (!yyjson_is_obj(pEntry))
		{
			return Fail(outError, "palette entry must be an object");
		}

		if (HasDuplicateKeys(pEntry))
		{
			return Fail(outError, "duplicate key in palette entry");
		}

		PaletteInput_t entry;
		bool hasColor = false;
		bool hasMaterial = false;
		bool hasTiling = false;
		yyjson_obj_iter iter = yyjson_obj_iter_with(pEntry);
		yyjson_val* pKey;
		while ((pKey = yyjson_obj_iter_next(&iter)))
		{
			const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
			yyjson_val* pField = yyjson_obj_iter_get_val(pKey);
			if (key == "color")
			{
				if (!ConvertString(
						pField,
						"palette color",
						64,
						false,
						entry.m_ColorText,
						outError))
				{
					return false;
				}

				if (!ParseHexColour(
						entry.m_ColorText,
						entry.m_R,
						entry.m_G,
						entry.m_B))
				{
					return FailValue(
						outError,
						"invalid palette colour",
						entry.m_ColorText);
				}

				hasColor = true;
			}
			else if (key == "material")
			{
				std::string material;
				if (!ConvertString(
						pField,
						"palette material",
						64,
						false,
						material,
						outError) ||
					!ParseGUIDHex(material, entry.m_GUID))
				{
					return FailValue(
						outError,
						"invalid palette material guid",
						material);
				}

				hasMaterial = true;
			}
			else if (key == "detailNormal")
			{
				std::string detailNormal;
				if (!ConvertString(
						pField,
						"palette detailNormal",
						64,
						false,
						detailNormal,
						outError) ||
					!ParseGUIDHex(detailNormal, entry.m_DetailNormalGUID))
				{
					return FailValue(
						outError,
						"invalid palette detailNormal guid",
						detailNormal);
				}
			}
			else if (key == "tiling")
			{
				if (!ConvertFloatValue(
						pField,
						"palette tiling",
						entry.m_Tiling,
						outError) ||
					entry.m_Tiling <= 0.0f)
				{
					return Fail(outError, "palette tiling must be positive");
				}

				hasTiling = true;
			}
			else
			{
				return FailUnknownKey(outError, "palette entry", key);
			}
		}

		if (!hasColor || !hasMaterial || !hasTiling)
		{
			return Fail(outError, "palette entry is incomplete");
		}

		for (size_t j = 0; j < outConfig.m_Palette.size(); j++)
		{
			const PaletteInput_t& existing = outConfig.m_Palette[j];
			if (existing.m_R == entry.m_R &&
				existing.m_G == entry.m_G &&
				existing.m_B == entry.m_B)
			{
				return FailValue(
					outError,
					"duplicate palette colour",
					entry.m_ColorText);
			}
		}

		outConfig.m_Palette.push_back(entry);
	}

	return true;
}

static bool ParseRoot(
	yyjson_val* pRoot,
	TerrainConfig_t& outConfig,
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

	yyjson_obj_iter iter = yyjson_obj_iter_with(pRoot);
	yyjson_val* pKey;
	while ((pKey = yyjson_obj_iter_next(&iter)))
	{
		const std::string key(yyjson_get_str(pKey), yyjson_get_len(pKey));
		yyjson_val* pValue = yyjson_obj_iter_get_val(pKey);
		if (key == "sampleSpacing")
		{
			if (!ConvertDouble(
					pValue,
					"sampleSpacing",
					outConfig.m_SampleSpacing,
					outError) ||
				outConfig.m_SampleSpacing <= 0.0 ||
				outConfig.m_SampleSpacing > double(FLT_MAX))
			{
				return Fail(outError, "sampleSpacing must be positive");
			}

			outConfig.m_HasSampleSpacing = true;
		}
		else if (key == "heightRange")
		{
			if (!yyjson_is_arr(pValue) || yyjson_arr_size(pValue) != 2)
			{
				return Fail(
					outError,
					"heightRange must be an array of two numbers");
			}

			if (!ConvertFloatValue(
					yyjson_arr_get(pValue, 0),
					"heightRange",
					outConfig.m_HeightMin,
					outError) ||
				!ConvertFloatValue(
					yyjson_arr_get(pValue, 1),
					"heightRange",
					outConfig.m_HeightMax,
					outError) ||
				outConfig.m_HeightMax <= outConfig.m_HeightMin)
			{
				return Fail(
					outError,
					"heightRange must be [min, max] with max above min");
			}

			outConfig.m_HasHeightRange = true;
		}
		else if (key == "regionSize")
		{
			if (!ConvertDouble(
					pValue,
					"regionSize",
					outConfig.m_RegionSize,
					outError) ||
				outConfig.m_RegionSize <= 0.0)
			{
				return Fail(outError, "regionSize must be positive");
			}
		}
		else if (key == "height")
		{
			if (!ParseSourceObject(
					pValue,
					"height",
					false,
					true,
					outConfig.m_Height,
					outError))
			{
				return false;
			}

			outConfig.m_HasHeight = true;
		}
		else if (key == "baseColor")
		{
			if (!ParseSourceObject(
					pValue,
					"baseColor",
					true,
					false,
					outConfig.m_BaseColor,
					outError))
			{
				return false;
			}

			outConfig.m_HasBaseColor = true;
		}
		else if (key == "materialMask")
		{
			if (!ParseSourceObject(
					pValue,
					"materialMask",
					false,
					false,
					outConfig.m_MaterialMask,
					outError))
			{
				return false;
			}

			outConfig.m_HasMaterialMask = true;
		}
		else if (key == "palette")
		{
			if (!ParsePalette(pValue, outConfig, outError))
			{
				return false;
			}
		}
		else if (key == "materialLevels")
		{
			if (!ConvertInteger(
					pValue,
					"materialLevels",
					outConfig.m_MaterialLevels,
					outError))
			{
				return false;
			}

			outConfig.m_HasMaterialLevels = true;
		}
		else if (key == "weightsSize")
		{
			if (!ConvertInteger(
					pValue,
					"weightsSize",
					outConfig.m_WeightsSize,
					outError))
			{
				return false;
			}
		}
		else if (key == "detailBlend")
		{
			std::string blendMode;
			if (!ConvertString(
					pValue,
					"detailBlend",
					64,
					false,
					blendMode,
					outError))
			{
				return false;
			}

			if (blendMode == "replace")
			{
				outConfig.m_DetailBlend =
					uint8_t(TerrainDetailBlend_t::Replace);
			}
			else if (blendMode == "multiply")
			{
				outConfig.m_DetailBlend =
					uint8_t(TerrainDetailBlend_t::Multiply);
			}
			else
			{
				return FailValue(
					outError,
					"invalid detailBlend",
					blendMode);
			}
		}
		else if (key == "baseColorTileSize")
		{
			if (!ConvertInteger(
					pValue,
					"baseColorTileSize",
					outConfig.m_BaseColorTileSize,
					outError))
			{
				return false;
			}
		}
		else
		{
			return FailValue(outError, "unknown root key", key);
		}
	}

	if (!outConfig.m_HasSampleSpacing)
	{
		return Fail(outError, "missing sampleSpacing");
	}

	if (!outConfig.m_HasHeightRange)
	{
		return Fail(outError, "missing heightRange");
	}

	if (!outConfig.m_HasHeight)
	{
		return Fail(outError, "missing height");
	}

	if (outConfig.m_WeightsSize < 16 ||
		outConfig.m_WeightsSize > 256 ||
		!IsPowerOfTwo(uint32(outConfig.m_WeightsSize)))
	{
		return Fail(
			outError,
			"weightsSize must be a power of two from 16 to 256");
	}

	if (outConfig.m_BaseColorTileSize < 64 ||
		outConfig.m_BaseColorTileSize > 1024 ||
		!IsPowerOfTwo(uint32(outConfig.m_BaseColorTileSize)))
	{
		return Fail(
			outError,
			"baseColorTileSize must be a power of two from 64 to 1024");
	}

	return true;
}

static bool IsValidSampleCount(uint32 samplesPerSide)
{
	return samplesPerSide >= 33 &&
		(samplesPerSide - 1) % 32 == 0 &&
		IsPowerOfTwo((samplesPerSide - 1) / 32);
}

static bool ReadPngHeightHeader(
	const std::filesystem::path& path,
	const std::string& relativeText,
	CFixedString& outError)
{
	FILE* pFile = fopen(path.c_str(), "rb");
	if (!pFile)
	{
		return FailValue(outError, "failed to read heightmap", relativeText);
	}

	unsigned char header[26];
	const size_t readCount = fread(header, 1, sizeof(header), pFile);
	fclose(pFile);
	static const unsigned char s_PngSignature[8] =
	{
		137, 80, 78, 71, 13, 10, 26, 10
	};
	if (readCount != sizeof(header) ||
		memcmp(header, s_PngSignature, sizeof(s_PngSignature)) != 0)
	{
		return FailValue(outError, "invalid PNG heightmap", relativeText);
	}

	if (header[24] != 16)
	{
		return FailValue(
			outError,
			"heightmap PNG must be 16-bit",
			relativeText);
	}

	if (header[25] != 0 && header[25] != 4)
	{
		return FailValue(
			outError,
			"heightmap PNG must be greyscale",
			relativeText);
	}

	return true;
}

static bool LoadHeightTile(
	const std::filesystem::path& path,
	const std::string& relativeText,
	const SourceImage_t& source,
	RawHeightTile_t& outTile,
	CFixedString& outError)
{
	const std::string extension = GetExtension(relativeText);
	if (extension == ".png")
	{
		if (!ReadPngHeightHeader(path, relativeText, outError))
		{
			return false;
		}

		int32 width = 0;
		int32 height = 0;
		int32 channels = 0;
		uint16_t* pSamples = stbi_load_16(
			path.c_str(),
			&width,
			&height,
			&channels,
			1);
		if (!pSamples)
		{
			return FailValue(
				outError,
				"failed to decode heightmap",
				relativeText);
		}

		if (width <= 0 || height <= 0)
		{
			stbi_image_free(pSamples);

			return FailValue(
				outError,
				"heightmap dimensions are out of range",
				relativeText);
		}

		outTile.m_Width = uint32(width);
		outTile.m_Height = uint32(height);
		outTile.m_Samples.assign(
			pSamples,
			pSamples + size_t(width) * size_t(height));
		stbi_image_free(pSamples);

		return true;
	}

	if (extension == ".r16")
	{
		if (!source.m_HasSize)
		{
			return Fail(
				outError,
				".r16 heightmap requires size");
		}

		CUtlVector<uint8> bytes;
		if (!ReadFile(path.c_str(), bytes))
		{
			return FailValue(
				outError,
				"failed to read heightmap",
				relativeText);
		}

		const uint64 expectedSize =
			uint64(source.m_SizeX) * uint64(source.m_SizeY) * 2;
		if (uint64(bytes.Count()) != expectedSize)
		{
			return FailValue(
				outError,
				".r16 heightmap size does not match size",
				relativeText);
		}

		outTile.m_Width = uint32(source.m_SizeX);
		outTile.m_Height = uint32(source.m_SizeY);
		outTile.m_Samples.resize(
			size_t(source.m_SizeX) * size_t(source.m_SizeY));
		for (size_t i = 0; i < outTile.m_Samples.size(); i++)
		{
			outTile.m_Samples[i] = uint16_t(
				uint32(bytes[int32(i * 2)]) |
				(uint32(bytes[int32(i * 2 + 1)]) << 8));
		}

		return true;
	}

	return FailValue(
		outError,
		"unsupported heightmap format",
		relativeText);
}

static bool AssembleHeight(
	const SourceContext_t& context,
	const SourceImage_t& source,
	LoadedHeight_t& outHeight,
	CFixedString& outError)
{
	std::vector<RawHeightTile_t> tiles;
	const int32 gridX = source.m_HasTiles ? source.m_GridX : 1;
	const int32 gridY = source.m_HasTiles ? source.m_GridY : 1;
	for (int32 tileY = 0; tileY < gridY; tileY++)
	{
		for (int32 tileX = 0; tileX < gridX; tileX++)
		{
			std::string relativeText = source.m_File;
			if (source.m_HasTiles &&
				!ExpandTilePattern(
					source.m_Tiles,
					tileX,
					tileY,
					relativeText,
					outError))
			{
				return false;
			}

			std::filesystem::path path;
			if (!ResolveSourcePath(context, relativeText, path, outError))
			{
				return false;
			}

			RawHeightTile_t tile;
			if (!LoadHeightTile(path, relativeText, source, tile, outError))
			{
				return false;
			}

			if (!tiles.empty() &&
				(tile.m_Width != tiles[0].m_Width ||
					tile.m_Height != tiles[0].m_Height))
			{
				return FailValue(
					outError,
					"heightmap tiles must have the same size",
					relativeText);
			}

			tiles.push_back(tile);
		}
	}

	if (tiles.empty() || tiles[0].m_Width != tiles[0].m_Height)
	{
		return Fail(outError, "heightmap must be square");
	}

	const uint32 tileSize = tiles[0].m_Width;
	uint32 samplesPerSide = 0;
	std::vector<uint16_t> rawSamples;
	if (!source.m_HasTiles)
	{
		if (!IsValidSampleCount(tileSize))
		{
			return Fail(
				outError,
				"heightmap size must be 32*2^k+1 samples per side");
		}

		samplesPerSide = tileSize;
		rawSamples = tiles[0].m_Samples;
	}
	else
	{
		const uint32 sharedSamples =
			uint32(gridX) * (tileSize > 0 ? tileSize - 1 : 0) + 1;
		const uint32 plainSamples = uint32(gridX) * tileSize + 1;
		const bool hasShared = tileSize > 1 &&
			IsValidSampleCount(sharedSamples);
		const bool hasPlain = IsValidSampleCount(plainSamples);
		if (!hasShared && !hasPlain)
		{
			return Fail(
				outError,
				"heightmap tile size must give 32*2^k+1 samples per side");
		}

		samplesPerSide = hasShared ? sharedSamples : plainSamples;
		rawSamples.assign(
			size_t(samplesPerSide) * size_t(samplesPerSide),
			0);
		if (hasShared)
		{
			for (int32 tileY = 0; tileY < gridY; tileY++)
			{
				for (int32 tileX = 0; tileX < gridX; tileX++)
				{
					const RawHeightTile_t& tile =
						tiles[size_t(tileY * gridX + tileX)];
					if (tileX + 1 < gridX)
					{
						const RawHeightTile_t& right =
							tiles[size_t(tileY * gridX + tileX + 1)];
						for (uint32 y = 0; y < tileSize; y++)
						{
							if (tile.m_Samples[
									size_t(y * tileSize + tileSize - 1)] !=
								right.m_Samples[size_t(y * tileSize)])
							{
								char buffer[s_ErrorBufferSize];
								snprintf(
									buffer,
									sizeof(buffer),
									"heightmap tile edge mismatch between (%d, %d) and (%d, %d)",
									tileX,
									tileY,
									tileX + 1,
									tileY);
								outError = buffer;

								return false;
							}
						}
					}

					if (tileY + 1 < gridY)
					{
						const RawHeightTile_t& below =
							tiles[size_t((tileY + 1) * gridX + tileX)];
						for (uint32 x = 0; x < tileSize; x++)
						{
							if (tile.m_Samples[
									size_t((tileSize - 1) * tileSize + x)] !=
								below.m_Samples[size_t(x)])
							{
								char buffer[s_ErrorBufferSize];
								snprintf(
									buffer,
									sizeof(buffer),
									"heightmap tile edge mismatch between (%d, %d) and (%d, %d)",
									tileX,
									tileY,
									tileX,
									tileY + 1);
								outError = buffer;

								return false;
							}
						}
					}
				}
			}

			for (int32 tileY = 0; tileY < gridY; tileY++)
			{
				for (int32 tileX = 0; tileX < gridX; tileX++)
				{
					const RawHeightTile_t& tile =
						tiles[size_t(tileY * gridX + tileX)];
					const uint32 originX =
						uint32(tileX) * (tileSize - 1);
					const uint32 originY =
						uint32(tileY) * (tileSize - 1);
					for (uint32 y = 0; y < tileSize; y++)
					{
						for (uint32 x = 0; x < tileSize; x++)
						{
							rawSamples[size_t(
								(originY + y) * samplesPerSide +
								originX + x)] =
								tile.m_Samples[size_t(y * tileSize + x)];
						}
					}
				}
			}
		}
		else
		{
			for (int32 tileY = 0; tileY < gridY; tileY++)
			{
				for (int32 tileX = 0; tileX < gridX; tileX++)
				{
					const RawHeightTile_t& tile =
						tiles[size_t(tileY * gridX + tileX)];
					const uint32 originX = uint32(tileX) * tileSize;
					const uint32 originY = uint32(tileY) * tileSize;
					for (uint32 y = 0; y < tileSize; y++)
					{
						for (uint32 x = 0; x < tileSize; x++)
						{
							rawSamples[size_t(
								(originY + y) * samplesPerSide +
								originX + x)] =
								tile.m_Samples[size_t(y * tileSize + x)];
						}
					}
				}
			}

			for (uint32 y = 0; y + 1 < samplesPerSide; y++)
			{
				rawSamples[size_t(y * samplesPerSide + samplesPerSide - 1)] =
					rawSamples[size_t(
						y * samplesPerSide + samplesPerSide - 2)];
			}

			for (uint32 x = 0; x < samplesPerSide; x++)
			{
				rawSamples[size_t(
					(samplesPerSide - 1) * samplesPerSide + x)] =
					rawSamples[size_t(
						(samplesPerSide - 2) * samplesPerSide + x)];
			}
		}
	}

	outHeight.m_SamplesPerSide = samplesPerSide;
	outHeight.m_RawSamples = rawSamples;

	return true;
}

static bool ConvertHeightSamples(
	const TerrainConfig_t& config,
	LoadedHeight_t& height)
{
	height.m_Heights.resize(height.m_RawSamples.size());
	const double range =
		double(config.m_HeightMax) - double(config.m_HeightMin);
	for (size_t i = 0; i < height.m_RawSamples.size(); i++)
	{
		height.m_Heights[i] = float32(
			double(config.m_HeightMin) +
			double(height.m_RawSamples[i]) / 65535.0 * range);
	}

	return true;
}

static bool LoadRgbFile(
	const std::filesystem::path& path,
	const std::string& relativeText,
	RgbImage_t& outImage,
	CFixedString& outError)
{
	const std::string extension = GetExtension(relativeText);
	if (extension != ".png" && extension != ".jpg" &&
		extension != ".jpeg")
	{
		return FailValue(
			outError,
			"unsupported image format",
			relativeText);
	}

	int32 width = 0;
	int32 height = 0;
	int32 channels = 0;
	uint8* pPixels = stbi_load(path.c_str(), &width, &height, &channels, 4);
	if (!pPixels)
	{
		return FailValue(outError, "failed to decode image", relativeText);
	}

	if (width <= 0 || height <= 0)
	{
		stbi_image_free(pPixels);

		return FailValue(
			outError,
			"image dimensions are out of range",
			relativeText);
	}

	outImage.m_Width = uint32(width);
	outImage.m_Height = uint32(height);
	outImage.m_Pixels.assign(
		pPixels,
		pPixels + size_t(width) * size_t(height) * 4);
	stbi_image_free(pPixels);

	return true;
}

static bool LoadRgbSource(
	const SourceContext_t& context,
	const SourceImage_t& source,
	RgbImage_t& outImage,
	CFixedString& outError)
{
	if (!source.m_HasTiles)
	{
		std::filesystem::path path;
		if (!ResolveSourcePath(context, source.m_File, path, outError))
		{
			return false;
		}

		return LoadRgbFile(path, source.m_File, outImage, outError);
	}

	std::vector<RgbImage_t> tiles;
	for (int32 tileY = 0; tileY < source.m_GridY; tileY++)
	{
		for (int32 tileX = 0; tileX < source.m_GridX; tileX++)
		{
			std::string relativeText;
			if (!ExpandTilePattern(
					source.m_Tiles,
					tileX,
					tileY,
					relativeText,
					outError))
			{
				return false;
			}

			std::filesystem::path path;
			if (!ResolveSourcePath(context, relativeText, path, outError))
			{
				return false;
			}

			RgbImage_t tile;
			if (!LoadRgbFile(path, relativeText, tile, outError))
			{
				return false;
			}

			if (!tiles.empty() &&
				(tile.m_Width != tiles[0].m_Width ||
					tile.m_Height != tiles[0].m_Height))
			{
				return FailValue(
					outError,
					"image tiles must have the same size",
					relativeText);
			}

			tiles.push_back(tile);
		}
	}

	if (tiles.empty())
	{
		return Fail(outError, "image tiles are missing");
	}

	outImage.m_Width = tiles[0].m_Width * uint32(source.m_GridX);
	outImage.m_Height = tiles[0].m_Height * uint32(source.m_GridY);
	outImage.m_Pixels.assign(
		size_t(outImage.m_Width) * size_t(outImage.m_Height) * 4,
		0);
	for (int32 tileY = 0; tileY < source.m_GridY; tileY++)
	{
		for (int32 tileX = 0; tileX < source.m_GridX; tileX++)
		{
			const RgbImage_t& tile =
				tiles[size_t(tileY * source.m_GridX + tileX)];
			const uint32 originX = uint32(tileX) * tile.m_Width;
			const uint32 originY = uint32(tileY) * tile.m_Height;
			for (uint32 y = 0; y < tile.m_Height; y++)
			{
				const uint8_t* pSource =
					&tile.m_Pixels[size_t(y * tile.m_Width) * 4];
				uint8_t* pDest = &outImage.m_Pixels[size_t(
					(originY + y) * outImage.m_Width + originX) * 4];
				memcpy(
					pDest,
					pSource,
					size_t(tile.m_Width) * 4);
			}
		}
	}

	return true;
}

static bool MapMaterialMask(
	const TerrainConfig_t& config,
	RgbImage_t& mask,
	CFixedString& outError)
{
	mask.m_PaletteIndices.assign(
		size_t(mask.m_Width) * size_t(mask.m_Height),
		0xFF);
	for (uint32 y = 0; y < mask.m_Height; y++)
	{
		for (uint32 x = 0; x < mask.m_Width; x++)
		{
			const size_t pixelIndex = size_t(y * mask.m_Width + x);
			const uint8_t* pPixel = &mask.m_Pixels[pixelIndex * 4];
			bool isMatched = false;
			for (size_t i = 0; i < config.m_Palette.size(); i++)
			{
				const PaletteInput_t& entry = config.m_Palette[i];
				if (pPixel[0] == entry.m_R &&
					pPixel[1] == entry.m_G &&
					pPixel[2] == entry.m_B)
				{
					mask.m_PaletteIndices[pixelIndex] = uint8(i);
					isMatched = true;

					break;
				}
			}

			if (!isMatched)
			{
				char buffer[s_ErrorBufferSize];
				snprintf(
					buffer,
					sizeof(buffer),
					"unmatched material mask colour #%02x%02x%02x at (%u, %u)",
					unsigned(pPixel[0]),
					unsigned(pPixel[1]),
					unsigned(pPixel[2]),
					unsigned(x),
					unsigned(y));
				outError = buffer;

				return false;
			}
		}
	}

	return true;
}

static uint64 WorldHeaderSizeFor(
	uint32 paletteCount,
	uint32 regionsPerSide,
	uint32 nodeCount)
{
	return uint64(s_WorldFixedHeaderSize) +
		uint64(paletteCount) * uint64(s_PaletteEntrySize) +
		uint64(4) +
		uint64(regionsPerSide) * uint64(regionsPerSide) +
		uint64(4) +
		uint64(nodeCount) * uint64(s_NodeRecordSize);
}

static uint64 RegionHeaderSizeFor(uint32 nodeCount)
{
	return uint64(s_RegionHeaderSize) +
		uint64(nodeCount) * uint64(s_NodeRecordSize);
}

static int32 ClampInt32(int32 value, int32 low, int32 high)
{
	if (value < low)
	{
		return low;
	}

	return value > high ? high : value;
}

static void EnumerateWorldNodes(
	const TerrainConfig_t& config,
	std::vector<NodeCoord_t>& outNodes)
{
	outNodes.clear();
	const uint32 rootLevel = Log2(config.m_NodesPerSide);
	for (int32 level = int32(rootLevel);
		level > int32(config.m_RegionLevel);
		level--)
	{
		const uint32 nodesPerSide =
			config.m_NodesPerSide >> uint32(level);
		for (uint32 iz = 0; iz < nodesPerSide; iz++)
		{
			for (uint32 ix = 0; ix < nodesPerSide; ix++)
			{
				outNodes.push_back(
					NodeCoord_t(uint32(level), ix, iz));
			}
		}
	}
}

static void EnumerateRegionNodes(
	const TerrainConfig_t& config,
	uint32 regionX,
	uint32 regionZ,
	std::vector<NodeCoord_t>& outNodes)
{
	outNodes.clear();
	const uint32 maxLevel = config.m_RegionLevel;
	for (int32 level = int32(maxLevel); level >= 0; level--)
	{
		const uint32 shift = maxLevel - uint32(level);
		const uint32 nodesPerSide = uint32(1) << shift;
		const uint32 baseX = regionX * nodesPerSide;
		const uint32 baseZ = regionZ * nodesPerSide;
		for (uint32 iz = 0; iz < nodesPerSide; iz++)
		{
			for (uint32 ix = 0; ix < nodesPerSide; ix++)
			{
				outNodes.push_back(
					NodeCoord_t(uint32(level), baseX + ix, baseZ + iz));
			}
		}
	}
}

static float32 SampleHeight(
	const TerrainBuild_t& build,
	int32 sampleX,
	int32 sampleZ)
{
	return build.m_Height.m_Heights[size_t(
		int64(sampleZ) * int64(build.m_Height.m_SamplesPerSide) +
		int64(sampleX))];
}

static float32 ComputeLodError(
	const TerrainBuild_t& build,
	const NodeCoord_t& coord)
{
	if (coord.m_Level == 0)
	{
		return 0.0f;
	}

	const int32 stride = int32(1) << coord.m_Level;
	const int32 originX = int32(coord.m_IX * 32) * stride;
	const int32 originZ = int32(coord.m_IZ * 32) * stride;
	double maxError = 0.0;
	const int32 endX = originX + 32 * stride;
	const int32 endZ = originZ + 32 * stride;
	for (int32 sampleZ = originZ; sampleZ <= endZ; sampleZ++)
	{
		const double v = double(sampleZ - originZ) / double(stride);
		int32 gridZ = int32(v);
		if (gridZ > 31)
		{
			gridZ = 31;
		}

		const double fractionZ = v - double(gridZ);
		const int32 row0Z = originZ + gridZ * stride;
		const int32 row1Z = row0Z + stride;
		for (int32 sampleX = originX; sampleX <= endX; sampleX++)
		{
			const double u = double(sampleX - originX) / double(stride);
			int32 gridX = int32(u);
			if (gridX > 31)
			{
				gridX = 31;
			}

			const double fractionX = u - double(gridX);
			const int32 column0X = originX + gridX * stride;
			const int32 column1X = column0X + stride;
			const double height00 = SampleHeight(build, column0X, row0Z);
			const double height10 = SampleHeight(build, column1X, row0Z);
			const double height01 = SampleHeight(build, column0X, row1Z);
			const double height11 = SampleHeight(build, column1X, row1Z);
			const double interpolated =
				height00 * (1.0 - fractionX) * (1.0 - fractionZ) +
				height10 * fractionX * (1.0 - fractionZ) +
				height01 * (1.0 - fractionX) * fractionZ +
				height11 * fractionX * fractionZ;
			const double error = fabs(
				double(SampleHeight(build, sampleX, sampleZ)) -
				interpolated);
			if (error > maxError)
			{
				maxError = error;
			}
		}
	}

	return float32(maxError);
}

static void RawMaskCoverage(
	const TerrainBuild_t& build,
	uint32 level,
	uint32 globalX,
	uint32 globalZ,
	std::vector<float32>& outCoverage)
{
	const size_t paletteCount = build.m_Config.m_Palette.size();
	outCoverage.assign(paletteCount, 0.0f);
	if (paletteCount == 0 || build.m_MaterialMask.m_Width == 0)
	{
		return;
	}

	const uint32 weightsSize = uint32(build.m_Config.m_WeightsSize);
	const double texelMetres = 32.0 *
		double(uint32(1) << level) *
		build.m_Config.m_SampleSpacing /
		double(weightsSize);
	const double worldExtent =
		double(build.m_Height.m_SamplesPerSide - 1) *
		build.m_Config.m_SampleSpacing;
	const double maskWidth = double(build.m_MaterialMask.m_Width);
	const double maskHeight = double(build.m_MaterialMask.m_Height);
	const double x0 = double(globalX) * texelMetres / worldExtent *
		maskWidth;
	const double x1 = double(globalX + 1) * texelMetres / worldExtent *
		maskWidth;
	const double y0 = double(globalZ) * texelMetres / worldExtent *
		maskHeight;
	const double y1 = double(globalZ + 1) * texelMetres / worldExtent *
		maskHeight;
	if (x1 - x0 < 1.0 && y1 - y0 < 1.0)
	{
		const int32 pixelX = ClampInt32(
			int32(floor((x0 + x1) * 0.5)),
			0,
			int32(build.m_MaterialMask.m_Width) - 1);
		const int32 pixelZ = ClampInt32(
			int32(floor((y0 + y1) * 0.5)),
			0,
			int32(build.m_MaterialMask.m_Height) - 1);
		const uint8 index = build.m_MaterialMask.m_PaletteIndices[size_t(
			int64(pixelZ) * int64(build.m_MaterialMask.m_Width) +
			int64(pixelX))];
		if (index != 0xFF)
		{
			outCoverage[index] = 1.0f;
		}

		return;
	}

	const int32 firstX = ClampInt32(
		int32(floor(x0)),
		0,
		int32(build.m_MaterialMask.m_Width) - 1);
	const int32 lastX = ClampInt32(
		int32(ceil(x1)) - 1,
		0,
		int32(build.m_MaterialMask.m_Width) - 1);
	const int32 firstY = ClampInt32(
		int32(floor(y0)),
		0,
		int32(build.m_MaterialMask.m_Height) - 1);
	const int32 lastY = ClampInt32(
		int32(ceil(y1)) - 1,
		0,
		int32(build.m_MaterialMask.m_Height) - 1);
	const double area = (x1 - x0) * (y1 - y0);
	for (int32 pixelY = firstY; pixelY <= lastY; pixelY++)
	{
		for (int32 pixelX = firstX; pixelX <= lastX; pixelX++)
		{
			const double overlapX =
				std::min(x1, double(pixelX + 1)) -
				std::max(x0, double(pixelX));
			const double overlapY =
				std::min(y1, double(pixelY + 1)) -
				std::max(y0, double(pixelY));
			if (overlapX <= 0.0 || overlapY <= 0.0)
			{
				continue;
			}

			const uint8 index = build.m_MaterialMask.m_PaletteIndices[size_t(
				int64(pixelY) * int64(build.m_MaterialMask.m_Width) +
				int64(pixelX))];
			if (index != 0xFF)
			{
				outCoverage[index] += float32(
					overlapX * overlapY / area);
			}
		}
	}
}

static bool BuildWeights(
	const TerrainBuild_t& build,
	const NodeCoord_t& coord,
	CUtlVector<uint8>& outBlob,
	uint8 outPalette[4],
	bool& outDroppedOverFive,
	bool& outDroppedAny)
{
	for (int32 i = 0; i < 4; i++)
	{
		outPalette[i] = 0xFF;
	}

	outDroppedOverFive = false;
	outDroppedAny = false;
	const size_t paletteCount = build.m_Config.m_Palette.size();
	if (paletteCount == 0)
	{
		return false;
	}

	const uint32 weightsSize = uint32(build.m_Config.m_WeightsSize);
	const uint32 globalTexelsPerSide =
		(build.m_Config.m_NodesPerSide >> coord.m_Level) * weightsSize;
	std::vector<float32> sums(paletteCount, 0.0f);
	std::vector<float32> blurred(
		size_t(weightsSize) * size_t(weightsSize) * paletteCount,
		0.0f);
	std::vector<float32> raw(paletteCount, 0.0f);
	std::vector<float32> neighbour(paletteCount, 0.0f);
	for (uint32 texelZ = 0; texelZ < weightsSize; texelZ++)
	{
		for (uint32 texelX = 0; texelX < weightsSize; texelX++)
		{
			const int32 globalX =
				int32(coord.m_IX * weightsSize + texelX);
			const int32 globalZ =
				int32(coord.m_IZ * weightsSize + texelZ);
			for (size_t i = 0; i < paletteCount; i++)
			{
				neighbour[i] = 0.0f;
			}

			for (int32 offsetZ = -1; offsetZ <= 1; offsetZ++)
			{
				for (int32 offsetX = -1; offsetX <= 1; offsetX++)
				{
					const int32 sampleX = ClampInt32(
						globalX + offsetX,
						0,
						int32(globalTexelsPerSide) - 1);
					const int32 sampleZ = ClampInt32(
						globalZ + offsetZ,
						0,
						int32(globalTexelsPerSide) - 1);
					RawMaskCoverage(
						build,
						coord.m_Level,
						uint32(sampleX),
						uint32(sampleZ),
						raw);
					for (size_t i = 0; i < paletteCount; i++)
					{
						neighbour[i] += raw[i];
					}
				}
			}

			const size_t texelIndex =
				(size_t(texelZ) * size_t(weightsSize) + size_t(texelX)) *
				paletteCount;
			for (size_t i = 0; i < paletteCount; i++)
			{
				blurred[texelIndex + i] = neighbour[i] / 9.0f;
				sums[i] += blurred[texelIndex + i];
			}
		}
	}

	std::vector<int32> ranking(paletteCount);
	for (size_t i = 0; i < paletteCount; i++)
	{
		ranking[i] = int32(i);
	}

	PaletteRanking_t rankingLess;
	rankingLess.m_pSums = &sums[0];
	std::sort(ranking.begin(), ranking.end(), rankingLess);
	size_t slotCount = 0;
	while (slotCount < paletteCount && slotCount < 4 &&
		(slotCount == 0 || sums[size_t(ranking[slotCount])] > 0.0f))
	{
		slotCount++;
	}

	for (size_t i = 0; i < slotCount; i++)
	{
		outPalette[i] = uint8(ranking[i]);
	}

	double totalCoverage = 0.0;
	double droppedCoverage = 0.0;
	const size_t texelCount =
		size_t(weightsSize) * size_t(weightsSize);
	for (size_t texel = 0; texel < texelCount; texel++)
	{
		double kept = 0.0;
		double texelTotal = 0.0;
		for (size_t i = 0; i < paletteCount; i++)
		{
			texelTotal += double(blurred[texel * paletteCount + i]);
		}

		for (size_t slot = 0; slot < slotCount; slot++)
		{
			kept += double(
				blurred[texel * paletteCount + size_t(ranking[slot])]);
		}

		totalCoverage += texelTotal;
		droppedCoverage += texelTotal - kept;
		if (texelTotal - kept > 1e-12)
		{
			outDroppedAny = true;
		}
	}

	if (totalCoverage > 0.0 &&
		droppedCoverage / totalCoverage > 0.05)
	{
		outDroppedOverFive = true;
	}

	CUtlVector<uint8> pixels;
	pixels.SetCount(int32(texelCount * 4));
	for (size_t texel = 0; texel < texelCount; texel++)
	{
		for (int32 slot = 0; slot < 4; slot++)
		{
			float32 value = 0.0f;
			if (outPalette[slot] != 0xFF)
			{
				value = blurred[
					texel * paletteCount + outPalette[slot]];
			}

			if (value < 0.0f)
			{
				value = 0.0f;
			}
			else if (value > 1.0f)
			{
				value = 1.0f;
			}

			int32 byteValue = int32(value * 255.0f + 0.5f);
			if (byteValue < 0)
			{
				byteValue = 0;
			}
			else if (byteValue > 255)
			{
				byteValue = 255;
			}

			pixels[int32(texel * 4 + size_t(slot))] =
				uint8(byteValue);
		}
	}

	TextureData_t texture;
	if (!CTextureEncoder::EncodeImage(
			pixels,
			weightsSize,
			weightsSize,
			TextureFileFormat_t::ARGB8,
			false,
			TextureFileWrapMode_t::ClampToEdge,
			s_TerrainWeightsMipCount,
			texture))
	{
		return false;
	}

	return CTextureSerializer::Serialize(texture, outBlob);
}

struct SRGBByteTable_t
{
	float32 m_Values[256];

	SRGBByteTable_t()
	{
		for (int32 i = 0; i < 256; i++)
		{
			m_Values[i] = CColorSpace::SRGBToLinear(float32(i) / 255.0f);
		}
	}
};

static float32 SRGBByteToLinear(uint8 value)
{
	static const SRGBByteTable_t s_Table;

	return s_Table.m_Values[value];
}

static uint8 FloatToByte(float32 value)
{
	int32 byteValue = int32(value * 255.0f + 0.5f);
	if (byteValue < 0)
	{
		byteValue = 0;
	}
	else if (byteValue > 255)
	{
		byteValue = 255;
	}

	return uint8(byteValue);
}

static bool BuildBaseColorTile(
	const TerrainBuild_t& build,
	const NodeCoord_t& coord,
	CUtlVector<uint8>& outBlob)
{
	const uint32 tileSize = uint32(build.m_Config.m_BaseColorTileSize);
	const double resolution = build.m_Config.m_BaseColor.m_Resolution;
	const double sampleSpacing = build.m_Config.m_SampleSpacing;
	const double nodeExtent = 32.0 *
		double(uint32(1) << coord.m_Level) * sampleSpacing;
	const double texelMetres = nodeExtent / double(tileSize);
	const double originX = double(coord.m_IX * 32) *
		double(uint32(1) << coord.m_Level) * sampleSpacing;
	const double originZ = double(coord.m_IZ * 32) *
		double(uint32(1) << coord.m_Level) * sampleSpacing;
	const int32 sourceWidth = int32(build.m_BaseColor.m_Width);
	const int32 sourceHeight = int32(build.m_BaseColor.m_Height);
	CUtlVector<uint8> pixels;
	pixels.SetCount(int32(tileSize * tileSize * 4));
	for (uint32 texelZ = 0; texelZ < tileSize; texelZ++)
	{
		for (uint32 texelX = 0; texelX < tileSize; texelX++)
		{
			const double x0 = (originX + double(texelX) * texelMetres) /
				resolution;
			const double x1 = (originX +
				double(texelX + 1) * texelMetres) / resolution;
			const double y0 = (originZ + double(texelZ) * texelMetres) /
				resolution;
			const double y1 = (originZ +
				double(texelZ + 1) * texelMetres) / resolution;
			const size_t outputIndex =
				(size_t(texelZ) * size_t(tileSize) + size_t(texelX)) * 4;
			if (x1 - x0 < 1.0 && y1 - y0 < 1.0)
			{
				const int32 pixelX = ClampInt32(
					int32(floor((x0 + x1) * 0.5)),
					0,
					sourceWidth - 1);
				const int32 pixelY = ClampInt32(
					int32(floor((y0 + y1) * 0.5)),
					0,
					sourceHeight - 1);
				const uint8_t* pPixel = &build.m_BaseColor.m_Pixels[size_t(
					int64(pixelY) * int64(sourceWidth) +
					int64(pixelX)) * 4];
				pixels[int32(outputIndex + 0)] = pPixel[0];
				pixels[int32(outputIndex + 1)] = pPixel[1];
				pixels[int32(outputIndex + 2)] = pPixel[2];
				pixels[int32(outputIndex + 3)] = pPixel[3];

				continue;
			}

			const int32 firstX = ClampInt32(
				int32(floor(x0)),
				0,
				sourceWidth - 1);
			const int32 lastX = ClampInt32(
				int32(ceil(x1)) - 1,
				0,
				sourceWidth - 1);
			const int32 firstY = ClampInt32(
				int32(floor(y0)),
				0,
				sourceHeight - 1);
			const int32 lastY = ClampInt32(
				int32(ceil(y1)) - 1,
				0,
				sourceHeight - 1);
			double sumR = 0.0;
			double sumG = 0.0;
			double sumB = 0.0;
			double sumA = 0.0;
			double totalWeight = 0.0;
			for (int32 pixelY = firstY; pixelY <= lastY; pixelY++)
			{
				for (int32 pixelX = firstX; pixelX <= lastX; pixelX++)
				{
					const double overlapX =
						std::min(x1, double(pixelX + 1)) -
						std::max(x0, double(pixelX));
					const double overlapY =
						std::min(y1, double(pixelY + 1)) -
						std::max(y0, double(pixelY));
					if (overlapX <= 0.0 || overlapY <= 0.0)
					{
						continue;
					}

					const double weight = overlapX * overlapY;
					const uint8_t* pPixel =
						&build.m_BaseColor.m_Pixels[size_t(
							int64(pixelY) * int64(sourceWidth) +
							int64(pixelX)) * 4];
					sumR += double(SRGBByteToLinear(pPixel[0])) * weight;
					sumG += double(SRGBByteToLinear(pPixel[1])) * weight;
					sumB += double(SRGBByteToLinear(pPixel[2])) * weight;
					sumA += double(pPixel[3]) / 255.0 * weight;
					totalWeight += weight;
				}
			}

			pixels[int32(outputIndex + 0)] = FloatToByte(float32(
				CColorSpace::LinearToSRGB(float32(sumR / totalWeight))));
			pixels[int32(outputIndex + 1)] = FloatToByte(float32(
				CColorSpace::LinearToSRGB(float32(sumG / totalWeight))));
			pixels[int32(outputIndex + 2)] = FloatToByte(float32(
				CColorSpace::LinearToSRGB(float32(sumB / totalWeight))));
			pixels[int32(outputIndex + 3)] =
				FloatToByte(float32(sumA / totalWeight));
		}
	}

	TextureData_t texture;
	if (!CTextureEncoder::EncodeImage(
			pixels,
			tileSize,
			tileSize,
			TextureFileFormat_t::BC1,
			true,
			TextureFileWrapMode_t::ClampToEdge,
			0,
			texture))
	{
		return false;
	}

	return CTextureSerializer::Serialize(texture, outBlob);
}

static uint32 AppendPayloadBytes(
	CUtlVector<uint8>& payload,
	const CUtlVector<uint8>& bytes)
{
	const uint32 offset = uint32(payload.Count());
	const int32 oldCount = payload.Count();
	payload.SetCount(oldCount + bytes.Count());
	if (bytes.Count() > 0)
	{
		memcpy(
			payload.Base() + oldCount,
			bytes.Base(),
			size_t(bytes.Count()));
	}

	return offset;
}

static bool BuildNodeRecord(
	const TerrainBuild_t& build,
	const NodeCoord_t& coord,
	uint32 payloadStart,
	CUtlVector<uint8>& payload,
	TerrainNodeRecord_t& outRecord,
	int32& outDroppedNodeCount,
	int32& outDroppedAnyNodeCount,
	CFixedString& outError)
{
	const int32 samplesPerSide =
		int32(build.m_Height.m_SamplesPerSide);
	const int32 stride = int32(1) << coord.m_Level;
	const int32 originX = int32(coord.m_IX * 32) * stride;
	const int32 originZ = int32(coord.m_IZ * 32) * stride;
	std::vector<float32> samples(35 * 35);
	float32 minHeight = 0.0f;
	float32 maxHeight = 0.0f;
	for (int32 gridZ = -1; gridZ <= 33; gridZ++)
	{
		const int32 sampleZ = ClampInt32(
			originZ + gridZ * stride,
			0,
			samplesPerSide - 1);
		for (int32 gridX = -1; gridX <= 33; gridX++)
		{
			const int32 sampleX = ClampInt32(
				originX + gridX * stride,
				0,
				samplesPerSide - 1);
			const float32 height = SampleHeight(build, sampleX, sampleZ);
			const size_t index =
				size_t(gridZ + 1) * 35 + size_t(gridX + 1);
			samples[index] = height;
			if (index == 0 || height < minHeight)
			{
				minHeight = height;
			}

			if (index == 0 || height > maxHeight)
			{
				maxHeight = height;
			}
		}
	}

	CUtlVector<uint8> heightsBlock;
	heightsBlock.SetCount(int32(samples.size() * 2));
	for (size_t i = 0; i < samples.size(); i++)
	{
		uint32 quantized = 0;
		if (maxHeight > minHeight)
		{
			const double ratio =
				(double(samples[i]) - double(minHeight)) /
				(double(maxHeight) - double(minHeight));
			quantized = uint32(ratio * 65534.0 + 0.5);
			if (quantized > 65534)
			{
				quantized = 65534;
			}
		}

		heightsBlock[int32(i * 2)] = uint8(quantized);
		heightsBlock[int32(i * 2 + 1)] = uint8(quantized >> 8);
	}

	outRecord = TerrainNodeRecord_t();
	outRecord.m_Level = uint8(coord.m_Level);
	outRecord.m_IX = coord.m_IX;
	outRecord.m_IZ = coord.m_IZ;
	outRecord.m_MinH = minHeight;
	outRecord.m_MaxH = maxHeight;
	outRecord.m_LodError = ComputeLodError(build, coord);
	outRecord.m_HeightsOffset =
		payloadStart + AppendPayloadBytes(payload, heightsBlock);
	outRecord.m_HeightsSize = uint32(heightsBlock.Count());

	if (build.m_Config.m_HasMaterialMask &&
		coord.m_Level < build.m_Config.m_MaterialLevelsEffective)
	{
		CUtlVector<uint8> blob;
		uint8 palette[4];
		bool droppedOverFive = false;
		bool droppedAny = false;
		if (!BuildWeights(
			build,
			coord,
			blob,
			palette,
			droppedOverFive,
			droppedAny))
		{
			outError = "failed to encode terrain weights";

			return false;
		}

		for (int32 i = 0; i < 4; i++)
		{
			outRecord.m_Palette[i] = palette[i];
		}

		outRecord.m_WeightsOffset =
			payloadStart + AppendPayloadBytes(payload, blob);
		outRecord.m_WeightsSize = uint32(blob.Count());
		if (droppedOverFive)
		{
			outDroppedNodeCount++;
		}

		if (droppedAny)
		{
			outDroppedAnyNodeCount++;
		}
	}

	if (build.m_Config.m_HasBaseColor &&
		build.m_Config.m_BaseColorMinLevel != 0xFF &&
		coord.m_Level >= build.m_Config.m_BaseColorMinLevel)
	{
		CUtlVector<uint8> blob;
		if (!BuildBaseColorTile(build, coord, blob))
		{
			outError = "failed to encode terrain base colour";

			return false;
		}

		outRecord.m_BaseColorOffset =
			payloadStart + AppendPayloadBytes(payload, blob);
		outRecord.m_BaseColorSize = uint32(blob.Count());
	}

	return true;
}

static bool BuildNodes(
	const TerrainBuild_t& build,
	const std::vector<NodeCoord_t>& coords,
	uint32 payloadStart,
	CUtlVector<TerrainNodeRecord_t>& outRecords,
	CUtlVector<uint8>& payload,
	int32& outDroppedNodeCount,
	int32& outDroppedAnyNodeCount,
	CFixedString& outError)
{
	outRecords.RemoveAll();
	for (size_t i = 0; i < coords.size(); i++)
	{
		TerrainNodeRecord_t record;
		if (!BuildNodeRecord(
				build,
				coords[i],
				payloadStart,
				payload,
				record,
				outDroppedNodeCount,
				outDroppedAnyNodeCount,
				outError))
		{
			return false;
		}

		outRecords.AddToTail(record);
	}

	return true;
}

// Regions built by a different terragen build are never reused
static uint64 GetToolHash()
{
	static bool s_IsComputed = false;
	static uint64 s_ToolHash = 0;
	if (!s_IsComputed)
	{
		CUtlVector<uint8> bytes;
		FnvHash_t hash;
		if (ReadFile("/proc/self/exe", bytes) && bytes.Count() > 0)
		{
			hash.AddBytes(bytes.Base(), size_t(bytes.Count()));
		}

		s_ToolHash = hash.m_Hash;
		s_IsComputed = true;
	}

	return s_ToolHash;
}

static uint64 ComputeRegionHash(
	const TerrainBuild_t& build,
	uint32 regionX,
	uint32 regionZ)
{
	const TerrainConfig_t& config = build.m_Config;
	FnvHash_t hash;
	hash.AddUint64(GetToolHash());
	hash.AddUint16(s_TerrainWorldVersion);
	hash.AddUint16(s_TerrainRegionVersion);
	hash.AddFloat32(float32(config.m_SampleSpacing));
	hash.AddFloat32(config.m_HeightMin);
	hash.AddFloat32(config.m_HeightMax);
	hash.AddUint32(config.m_NodesPerSide);
	hash.AddUint32(config.m_LevelCount);
	hash.AddByte(uint8(config.m_RegionLevel));
	hash.AddByte(uint8(config.m_MaterialLevelsEffective));
	hash.AddByte(uint8(config.m_BaseColorMinLevel));
	hash.AddByte(uint8(Log2(uint32(config.m_WeightsSize))));
	hash.AddByte(uint8(Log2(uint32(config.m_BaseColorTileSize))));
	hash.AddByte(uint8(config.m_Palette.size()));
	hash.AddByte(config.m_DetailBlend);
	hash.AddUint32(config.m_RegionsPerSide);
	hash.AddUint32(regionX);
	hash.AddUint32(regionZ);
	for (size_t i = 0; i < config.m_Palette.size(); i++)
	{
		hash.AddBytes(
			config.m_Palette[i].m_GUID.m_Data,
			sizeof(config.m_Palette[i].m_GUID.m_Data));
		hash.AddFloat32(config.m_Palette[i].m_Tiling);
		hash.AddBytes(
			config.m_Palette[i].m_DetailNormalGUID.m_Data,
			sizeof(config.m_Palette[i].m_DetailNormalGUID.m_Data));
	}

	if (config.m_HasBaseColor)
	{
		hash.AddFloat64(config.m_BaseColor.m_Resolution);
	}

	const int32 samplesPerSide =
		int32(build.m_Height.m_SamplesPerSide);
	const uint32 regionSpan = config.m_RegionsPerSide <= 1
		? uint32(samplesPerSide - 1)
		: uint32(32) << config.m_RegionLevel;
	const int32 regionMinX = int32(regionX * regionSpan);
	const int32 regionMinZ = int32(regionZ * regionSpan);
	const int32 regionMaxX = ClampInt32(
		regionMinX + int32(regionSpan),
		0,
		samplesPerSide - 1);
	const int32 regionMaxZ = ClampInt32(
		regionMinZ + int32(regionSpan),
		0,
		samplesPerSide - 1);
	for (int32 sampleZ = regionMinZ; sampleZ <= regionMaxZ; sampleZ++)
	{
		for (int32 sampleX = regionMinX; sampleX <= regionMaxX; sampleX++)
		{
			hash.AddFloat32(SampleHeight(build, sampleX, sampleZ));
		}
	}

	std::vector<NodeCoord_t> coords;
	EnumerateRegionNodes(config, regionX, regionZ, coords);
	for (size_t i = 0; i < coords.size(); i++)
	{
		const int32 stride = int32(1) << coords[i].m_Level;
		const int32 originX = int32(coords[i].m_IX * 32) * stride;
		const int32 originZ = int32(coords[i].m_IZ * 32) * stride;
		for (int32 gridZ = -1; gridZ <= 33; gridZ++)
		{
			const int32 sampleZ = ClampInt32(
				originZ + gridZ * stride,
				0,
				samplesPerSide - 1);
			for (int32 gridX = -1; gridX <= 33; gridX++)
			{
				const int32 sampleX = ClampInt32(
					originX + gridX * stride,
					0,
					samplesPerSide - 1);
				if (sampleX < regionMinX || sampleX > regionMaxX ||
					sampleZ < regionMinZ || sampleZ > regionMaxZ)
				{
					hash.AddFloat32(SampleHeight(build, sampleX, sampleZ));
				}
			}
		}
	}

	const double worldExtent =
		double(build.m_Height.m_SamplesPerSide - 1) *
		config.m_SampleSpacing;
	const double regionOriginX = double(regionMinX) *
		config.m_SampleSpacing;
	const double regionOriginZ = double(regionMinZ) *
		config.m_SampleSpacing;
	const double regionExtent = double(regionSpan) *
		config.m_SampleSpacing;
	if (config.m_HasMaterialMask &&
		config.m_MaterialLevelsEffective > 0)
	{
		const uint32 maxMaterialLevel =
			config.m_RegionLevel <
				config.m_MaterialLevelsEffective - 1
			? config.m_RegionLevel
			: config.m_MaterialLevelsEffective - 1;
		const double texelMetres = 32.0 *
			double(uint32(1) << maxMaterialLevel) *
			config.m_SampleSpacing /
			double(uint32(config.m_WeightsSize));
		double x0Metres = regionOriginX - texelMetres;
		double x1Metres = regionOriginX + regionExtent + texelMetres;
		double y0Metres = regionOriginZ - texelMetres;
		double y1Metres = regionOriginZ + regionExtent + texelMetres;
		if (x0Metres < 0.0)
		{
			x0Metres = 0.0;
		}

		if (y0Metres < 0.0)
		{
			y0Metres = 0.0;
		}

		if (x1Metres > worldExtent)
		{
			x1Metres = worldExtent;
		}

		if (y1Metres > worldExtent)
		{
			y1Metres = worldExtent;
		}

		const int32 maskWidth =
			int32(build.m_MaterialMask.m_Width);
		const int32 maskHeight =
			int32(build.m_MaterialMask.m_Height);
		const int32 firstX = ClampInt32(
			int32(floor(x0Metres / worldExtent * double(maskWidth))),
			0,
			maskWidth - 1);
		const int32 lastX = ClampInt32(
			int32(ceil(x1Metres / worldExtent * double(maskWidth))) - 1,
			0,
			maskWidth - 1);
		const int32 firstY = ClampInt32(
			int32(floor(y0Metres / worldExtent * double(maskHeight))),
			0,
			maskHeight - 1);
		const int32 lastY = ClampInt32(
			int32(ceil(y1Metres / worldExtent * double(maskHeight))) - 1,
			0,
			maskHeight - 1);
		for (int32 pixelY = firstY; pixelY <= lastY; pixelY++)
		{
			for (int32 pixelX = firstX; pixelX <= lastX; pixelX++)
			{
				const uint8_t* pPixel =
					&build.m_MaterialMask.m_Pixels[size_t(
						int64(pixelY) * int64(maskWidth) +
						int64(pixelX)) * 4];
				hash.AddBytes(pPixel, 3);
			}
		}
	}

	if (config.m_HasBaseColor &&
		config.m_BaseColorMinLevel != 0xFF &&
		config.m_RegionLevel >= config.m_BaseColorMinLevel)
	{
		const double resolution = config.m_BaseColor.m_Resolution;
		const int32 sourceWidth = int32(build.m_BaseColor.m_Width);
		const int32 sourceHeight = int32(build.m_BaseColor.m_Height);
		const int32 firstX = ClampInt32(
			int32(floor(regionOriginX / resolution)),
			0,
			sourceWidth - 1);
		const int32 lastX = ClampInt32(
			int32(ceil(
				(regionOriginX + regionExtent) / resolution)) - 1,
			0,
			sourceWidth - 1);
		const int32 firstY = ClampInt32(
			int32(floor(regionOriginZ / resolution)),
			0,
			sourceHeight - 1);
		const int32 lastY = ClampInt32(
			int32(ceil(
				(regionOriginZ + regionExtent) / resolution)) - 1,
			0,
			sourceHeight - 1);
		for (int32 pixelY = firstY; pixelY <= lastY; pixelY++)
		{
			for (int32 pixelX = firstX; pixelX <= lastX; pixelX++)
			{
				const uint8_t* pPixel =
					&build.m_BaseColor.m_Pixels[size_t(
						int64(pixelY) * int64(sourceWidth) +
						int64(pixelX)) * 4];
				hash.AddBytes(pPixel, 4);
			}
		}
	}

	return hash.m_Hash;
}

static std::filesystem::path GetOutputStemPath(const char* pOutputPath)
{
	const std::filesystem::path outputPath(pOutputPath);
	const std::string fileName = outputPath.filename().string();
	const std::string lowerName = ToLower(fileName);
	std::string stem;
	if (EndsWith(lowerName, ".terw.tmp"))
	{
		stem = fileName.substr(0, fileName.size() - 9);
	}
	else if (EndsWith(lowerName, ".terw"))
	{
		stem = fileName.substr(0, fileName.size() - 5);
	}
	else
	{
		stem = outputPath.filename().stem().string();
	}

	std::filesystem::path parent = outputPath.parent_path();
	if (parent.empty())
	{
		parent = ".";
	}

	return parent / stem;
}

static std::filesystem::path GetRegionFilePath(
	const std::filesystem::path& stemPath,
	uint32 regionX,
	uint32 regionZ)
{
	const std::string fileName = stemPath.filename().string() +
		"_" +
		std::to_string(regionX) +
		"_" +
		std::to_string(regionZ) +
		".ter";

	return stemPath.parent_path() / fileName;
}

static bool ReadExistingRegionHash(
	const std::filesystem::path& path,
	uint64& outHash)
{
	CUtlVector<uint8> bytes;
	if (!ReadFile(path.c_str(), bytes) || bytes.Count() < s_RegionHeaderSize)
	{
		return false;
	}

	if (memcmp(bytes.Base(), "TERR", 4) != 0)
	{
		return false;
	}

	const uint16 version = uint16(bytes[4]) | uint16(uint16(bytes[5]) << 8);
	if (version != s_TerrainRegionVersion)
	{
		return false;
	}

	outHash = 0;
	for (int32 i = 0; i < 8; i++)
	{
		outHash |= uint64(bytes[16 + i]) << (i * 8);
	}

	return true;
}

static bool IsRegionFileForStem(
	const std::string& fileName,
	const std::string& stem)
{
	const std::string prefix = stem + "_";
	if (!EndsWith(fileName, ".ter") ||
		fileName.size() <= prefix.size() + 4 ||
		fileName.compare(0, prefix.size(), prefix) != 0)
	{
		return false;
	}

	const std::string middle = fileName.substr(
		prefix.size(),
		fileName.size() - prefix.size() - 4);

	return middle.find('_') != std::string::npos;
}

static bool ComputeRegionLevel(
	TerrainConfig_t& config,
	CFixedString& outError)
{
	const double ratio = config.m_RegionSize /
		(32.0 * config.m_SampleSpacing);
	double power = 1.0;
	uint32 level = 0;
	while (power < ratio)
	{
		power *= 2.0;
		level++;
		if (level > 60)
		{
			break;
		}
	}

	const double tolerance = ratio * 1e-6;
	if (level > 60 || fabs(power - ratio) > tolerance)
	{
		return Fail(
			outError,
			"regionSize must equal 32*2^G*sampleSpacing");
	}

	const uint32 rootLevel = Log2(config.m_NodesPerSide);
	config.m_RegionLevel = level < rootLevel ? level : rootLevel;
	config.m_RegionsPerSide =
		config.m_RegionLevel >= rootLevel
			? 1
			: config.m_NodesPerSide >> config.m_RegionLevel;

	return true;
}

static bool ValidateBaseColorSize(
	const TerrainBuild_t& build,
	CFixedString& outError)
{
	const double worldExtent =
		double(build.m_Height.m_SamplesPerSide - 1) *
		build.m_Config.m_SampleSpacing;
	const double expected =
		worldExtent / build.m_Config.m_BaseColor.m_Resolution;
	const double rounded = floor(expected + 0.5);
	const double tolerance = expected * 1e-6 > 1e-6
		? expected * 1e-6
		: 1e-6;
	if (rounded < 1.0 ||
		fabs(expected - rounded) > tolerance ||
		rounded > double(UINT32_MAX) ||
		build.m_BaseColor.m_Width != uint32(rounded) ||
		build.m_BaseColor.m_Height != uint32(rounded))
	{
		char buffer[s_ErrorBufferSize];
		snprintf(
			buffer,
			sizeof(buffer),
			"baseColor image size %ux%u does not match resolution",
			unsigned(build.m_BaseColor.m_Width),
			unsigned(build.m_BaseColor.m_Height));
		outError = buffer;

		return false;
	}

	return true;
}

static uint32 ComputeBaseColorMinLevel(const TerrainConfig_t& config)
{
	if (!config.m_HasBaseColor)
	{
		return 0xFF;
	}

	const uint32 rootLevel = Log2(config.m_NodesPerSide);
	const double tileSize = double(config.m_BaseColorTileSize);
	for (uint32 level = 0; level <= rootLevel; level++)
	{
		const double nodeExtent = 32.0 *
			double(uint32(1) << level) *
			config.m_SampleSpacing;
		if (nodeExtent / config.m_BaseColor.m_Resolution >=
			tileSize * (1.0 - 1e-9))
		{
			return level;
		}
	}

	return rootLevel;
}

bool CTerrainGenerator::Generate(
	const char* pInputPath,
	const char* pOutputPath,
	TerrainGenerateResult_t& outResult,
	CFixedString& outError)
{
	outResult = TerrainGenerateResult_t();
	if (!pInputPath || !pInputPath[0])
	{
		return Fail(outError, "missing input path");
	}

	if (!pOutputPath || !pOutputPath[0])
	{
		return Fail(outError, "missing output path");
	}

	SourceContext_t context;
	std::error_code errorCode;
	const std::filesystem::path canonicalInput =
		std::filesystem::canonical(pInputPath, errorCode);
	if (errorCode)
	{
		return Fail(outError, "failed to read input file");
	}

	context.m_InputDirectory = canonicalInput.parent_path();
	const std::string inputName = canonicalInput.filename().string();
	if (EndsWith(ToLower(inputName), ".terrain.json"))
	{
		context.m_Stem = inputName.substr(
			0,
			inputName.size() - std::string(".terrain.json").size());
	}
	else
	{
		context.m_Stem = canonicalInput.filename().stem().string();
	}

	const std::filesystem::path terrainDirectory =
		context.m_InputDirectory / (context.m_Stem + ".terrain");
	const std::filesystem::path canonicalTerrain =
		std::filesystem::canonical(terrainDirectory, errorCode);
	context.m_TerrainDirectory = errorCode
		? terrainDirectory.lexically_normal()
		: canonicalTerrain;
	errorCode.clear();

	CUtlVector<uint8> bytes;
	yyjson_doc* pDocument = CF_NULL;
	if (!ReadJsonFile(pInputPath, bytes, pDocument, outError))
	{
		return false;
	}

	TerrainBuild_t build;
	const bool isParsed = ParseRoot(
		yyjson_doc_get_root(pDocument),
		build.m_Config,
		outError);
	yyjson_doc_free(pDocument);
	if (!isParsed)
	{
		return false;
	}

	if (!AssembleHeight(
			context,
			build.m_Config.m_Height,
			build.m_Height,
			outError))
	{
		return false;
	}

	ConvertHeightSamples(build.m_Config, build.m_Height);
	build.m_Config.m_NodesPerSide =
		(build.m_Height.m_SamplesPerSide - 1) / 32;
	const uint32 rootLevel = Log2(build.m_Config.m_NodesPerSide);
	build.m_Config.m_LevelCount = rootLevel + 1;
	if (!ComputeRegionLevel(build.m_Config, outError))
	{
		return false;
	}

	if (build.m_Config.m_HasMaterialLevels)
	{
		if (build.m_Config.m_MaterialLevels < 0 ||
			build.m_Config.m_MaterialLevels >
				int64(build.m_Config.m_LevelCount))
		{
			return Fail(outError, "materialLevels is out of range");
		}

		build.m_Config.m_MaterialLevelsEffective =
			uint32(build.m_Config.m_MaterialLevels);
	}
	else
	{
		build.m_Config.m_MaterialLevelsEffective =
			build.m_Config.m_LevelCount < 3
				? build.m_Config.m_LevelCount
				: 3;
	}

	if (build.m_Config.m_HasMaterialMask)
	{
		if (build.m_Config.m_Palette.empty())
		{
			return Fail(outError, "materialMask requires palette");
		}

		if (!LoadRgbSource(
				context,
				build.m_Config.m_MaterialMask,
				build.m_MaterialMask,
				outError) ||
			!MapMaterialMask(
				build.m_Config,
				build.m_MaterialMask,
				outError))
		{
			return false;
		}
	}

	if (build.m_Config.m_HasBaseColor)
	{
		if (!LoadRgbSource(
				context,
				build.m_Config.m_BaseColor,
				build.m_BaseColor,
				outError) ||
			!ValidateBaseColorSize(build, outError))
		{
			return false;
		}

		build.m_Config.m_BaseColorMinLevel =
			ComputeBaseColorMinLevel(build.m_Config);
	}

	int32 droppedNodeCount = 0;
	int32 droppedAnyNodeCount = 0;
	uint64 totalNodeCount = 0;
	int32 rebuiltRegionCount = 0;
	int32 unchangedRegionCount = 0;
	std::set<std::string> producedRegions;
	const uint32 regionsPerSide = build.m_Config.m_RegionsPerSide;
	const std::filesystem::path regionStemPath =
		GetOutputStemPath(pOutputPath);
	for (uint32 regionZ = 0; regionZ < regionsPerSide; regionZ++)
	{
		for (uint32 regionX = 0; regionX < regionsPerSide; regionX++)
		{
			const uint64 contentHash = ComputeRegionHash(
				build,
				regionX,
				regionZ);
			std::vector<NodeCoord_t> coords;
			EnumerateRegionNodes(
				build.m_Config,
				regionX,
				regionZ,
				coords);
			totalNodeCount += coords.size();
			const std::filesystem::path regionPath =
				GetRegionFilePath(regionStemPath, regionX, regionZ);
			producedRegions.insert(regionPath.filename().string());
			uint64 existingHash = 0;
			if (ReadExistingRegionHash(regionPath, existingHash) &&
				existingHash == contentHash)
			{
				unchangedRegionCount++;

				continue;
			}

			rebuiltRegionCount++;
			TerrainRegionData_t region;
			region.m_RX = regionX;
			region.m_RZ = regionZ;
			region.m_ContentHash = contentHash;
			const uint64 payloadStart64 =
				RegionHeaderSizeFor(uint32(coords.size()));
			if (payloadStart64 > uint64(INT_MAX))
			{
				return Fail(outError, "terrain region is too large");
			}

			if (!BuildNodes(
					build,
					coords,
					uint32(payloadStart64),
					region.m_NodeRecords,
					region.m_Payload,
					droppedNodeCount,
					droppedAnyNodeCount,
					outError))
			{
				return false;
			}

			CUtlVector<uint8> regionBytes;
			if (!CTerrainSerializer::Serialize(region, regionBytes))
			{
				return Fail(
					outError,
					"generated region validation failed");
			}

			const std::filesystem::path temporaryPath =
				std::filesystem::path(regionPath.string() + ".tmp");
			if (!WriteFile(temporaryPath.c_str(), regionBytes))
			{
				return FailValue(
					outError,
					"failed to write region file",
					regionPath.string());
			}

			std::filesystem::rename(temporaryPath, regionPath, errorCode);
			if (errorCode)
			{
				std::filesystem::remove(temporaryPath, errorCode);

				return FailValue(
					outError,
					"failed to write region file",
					regionPath.string());
			}
		}
	}

	const std::filesystem::path stemPath = GetOutputStemPath(pOutputPath);
	const std::string stemName = stemPath.filename().string();
	const std::filesystem::path outputDirectory =
		stemPath.parent_path();
	std::filesystem::directory_iterator entry(outputDirectory, errorCode);
	const std::filesystem::directory_iterator endEntry;
	for (; entry != endEntry; entry++)
	{
		const std::string fileName = entry->path().filename().string();
		if (entry->is_regular_file(errorCode) &&
			IsRegionFileForStem(fileName, stemName) &&
			producedRegions.find(fileName) == producedRegions.end())
		{
			std::filesystem::remove(entry->path(), errorCode);
		}
	}

	TerrainWorldData_t world;
	world.m_SampleSpacing = float32(build.m_Config.m_SampleSpacing);
	world.m_HeightMin = build.m_Config.m_HeightMin;
	world.m_HeightMax = build.m_Config.m_HeightMax;
	world.m_NodesPerSide = build.m_Config.m_NodesPerSide;
	world.m_RegionsPerSide = regionsPerSide;
	world.m_LevelCount = uint8(build.m_Config.m_LevelCount);
	world.m_NodeQuads = uint8(s_TerrainNodeQuads);
	world.m_RegionLevel = uint8(build.m_Config.m_RegionLevel);
	world.m_MaterialLevels =
		uint8(build.m_Config.m_MaterialLevelsEffective);
	world.m_BaseColorMinLevel =
		uint8(build.m_Config.m_BaseColorMinLevel);
	world.m_WeightsSizeLog2 =
		uint8(Log2(uint32(build.m_Config.m_WeightsSize)));
	world.m_BaseColorTileSizeLog2 =
		uint8(Log2(uint32(build.m_Config.m_BaseColorTileSize)));
	world.m_DetailBlend = build.m_Config.m_DetailBlend;
	world.m_Palette.SetCount(int32(build.m_Config.m_Palette.size()));
	for (size_t i = 0; i < build.m_Config.m_Palette.size(); i++)
	{
		world.m_Palette[int32(i)].m_GUID =
			build.m_Config.m_Palette[i].m_GUID;
		world.m_Palette[int32(i)].m_DetailNormalGUID =
			build.m_Config.m_Palette[i].m_DetailNormalGUID;
		world.m_Palette[int32(i)].m_Tiling =
			build.m_Config.m_Palette[i].m_Tiling;
	}

	const uint64 presentCount =
		uint64(regionsPerSide) * uint64(regionsPerSide);
	if (presentCount > uint64(INT_MAX))
	{
		return Fail(outError, "terrain region grid is too large");
	}

	world.m_RegionPresent.SetCount(int32(presentCount));
	for (int32 i = 0; i < world.m_RegionPresent.Count(); i++)
	{
		world.m_RegionPresent[i] = 1;
	}

	std::vector<NodeCoord_t> worldCoords;
	EnumerateWorldNodes(build.m_Config, worldCoords);
	const uint64 worldPayloadStart64 = WorldHeaderSizeFor(
		uint32(build.m_Config.m_Palette.size()),
		regionsPerSide,
		uint32(worldCoords.size()));
	if (worldPayloadStart64 > uint64(INT_MAX))
	{
		return Fail(outError, "terrain world is too large");
	}

	if (!BuildNodes(
			build,
			worldCoords,
			uint32(worldPayloadStart64),
			world.m_NodeRecords,
			world.m_Payload,
			droppedNodeCount,
			droppedAnyNodeCount,
			outError))
	{
		return false;
	}

	totalNodeCount += worldCoords.size();
	CUtlVector<uint8> worldBytes;
	if (!CTerrainSerializer::Serialize(world, worldBytes))
	{
		return Fail(outError, "generated world validation failed");
	}

	if (!WriteFile(pOutputPath, worldBytes))
	{
		remove(pOutputPath);

		return FailValue(
			outError,
			"failed to write file",
			std::string(pOutputPath));
	}

	outResult.m_NodeCount = int32(totalNodeCount);
	outResult.m_RegionCount = int32(presentCount);
	outResult.m_RebuiltRegionCount = rebuiltRegionCount;
	outResult.m_UnchangedRegionCount = unchangedRegionCount;
	outResult.m_DroppedCoverageNodeCount = droppedNodeCount;
	outResult.m_DroppedAnyCoverageNodeCount = droppedAnyNodeCount;
	outResult.m_WorldBytes = uint32(worldBytes.Count());

	return true;
}

static void PrintNodeRecord(const TerrainNodeRecord_t& record)
{
	printf(
		"node level %u ix %u iz %u min height %g max height %g lod error %g palette %u %u %u %u heights size %u weights size %u base color size %u\n",
		unsigned(record.m_Level),
		unsigned(record.m_IX),
		unsigned(record.m_IZ),
		double(record.m_MinH),
		double(record.m_MaxH),
		double(record.m_LodError),
		unsigned(record.m_Palette[0]),
		unsigned(record.m_Palette[1]),
		unsigned(record.m_Palette[2]),
		unsigned(record.m_Palette[3]),
		unsigned(record.m_HeightsSize),
		unsigned(record.m_WeightsSize),
		unsigned(record.m_BaseColorSize));
}

static int DumpWorld(const char* pPath, const CUtlVector<uint8>& bytes)
{
	TerrainWorldData_t world;
	if (!CTerrainSerializer::Deserialize(bytes, world))
	{
		return Fail(pPath, "invalid terrain world");
	}

	printf("magic TERW\n");
	printf("version %u\n", unsigned(s_TerrainWorldVersion));
	printf("sample spacing %g\n", double(world.m_SampleSpacing));
	printf(
		"height range %g %g\n",
		double(world.m_HeightMin),
		double(world.m_HeightMax));
	printf("nodes per side %u\n", unsigned(world.m_NodesPerSide));
	printf("level count %u\n", unsigned(world.m_LevelCount));
	printf("node quads %u\n", unsigned(world.m_NodeQuads));
	printf("region level %u\n", unsigned(world.m_RegionLevel));
	printf("material levels %u\n", unsigned(world.m_MaterialLevels));
	printf(
		"base color min level %u\n",
		unsigned(world.m_BaseColorMinLevel));
	printf(
		"weights size %u\n",
		unsigned(uint32(1) << world.m_WeightsSizeLog2));
	printf(
		"base color tile size %u\n",
		unsigned(uint32(1) << world.m_BaseColorTileSizeLog2));
	printf(
		"detail blend %s\n",
		world.m_DetailBlend == uint8(TerrainDetailBlend_t::Multiply)
			? "multiply"
			: "replace");
	printf("palette count %d\n", int(world.m_Palette.Count()));
	for (int32 i = 0; i < world.m_Palette.Count(); i++)
	{
		char guidBuffer[33];
		char detailNormalBuffer[33];
		world.m_Palette[i].m_GUID.WriteHex(guidBuffer);
		world.m_Palette[i].m_DetailNormalGUID.WriteHex(
			detailNormalBuffer);
		printf(
			"palette %d %s tiling %g detailNormal %s\n",
			int(i),
			guidBuffer,
			double(world.m_Palette[i].m_Tiling),
			detailNormalBuffer);
	}

	printf("regions per side %u\n", unsigned(world.m_RegionsPerSide));
	for (uint32 regionZ = 0; regionZ < world.m_RegionsPerSide; regionZ++)
	{
		printf("region present row %u:", unsigned(regionZ));
		for (uint32 regionX = 0;
			regionX < world.m_RegionsPerSide;
			regionX++)
		{
			const size_t index =
				size_t(regionZ) * size_t(world.m_RegionsPerSide) +
				size_t(regionX);
			printf(
				" %u",
				unsigned(world.m_RegionPresent[int32(index)]));
		}
		printf("\n");
	}

	printf("node count %d\n", int(world.m_NodeRecords.Count()));
	printf("file size %d\n", int(bytes.Count()));
	for (int32 i = 0; i < world.m_NodeRecords.Count(); i++)
	{
		PrintNodeRecord(world.m_NodeRecords[i]);
	}

	return 0;
}

static int DumpRegion(const char* pPath, const CUtlVector<uint8>& bytes)
{
	TerrainRegionData_t region;
	if (!CTerrainSerializer::Deserialize(bytes, region))
	{
		return Fail(pPath, "invalid terrain region");
	}

	printf("magic TERR\n");
	printf("version %u\n", unsigned(s_TerrainRegionVersion));
	printf(
		"region %u %u\n",
		unsigned(region.m_RX),
		unsigned(region.m_RZ));
	printf(
		"content hash %llu\n",
		(unsigned long long)region.m_ContentHash);
	printf("node count %d\n", int(region.m_NodeRecords.Count()));
	printf("file size %d\n", int(bytes.Count()));
	for (int32 i = 0; i < region.m_NodeRecords.Count(); i++)
	{
		PrintNodeRecord(region.m_NodeRecords[i]);
	}

	return 0;
}

static int DumpTerrain(const char* pPath)
{
	CUtlVector<uint8> bytes;
	if (!ReadFile(pPath, bytes))
	{
		return Fail(pPath, "failed to read file");
	}

	if (bytes.Count() < 4)
	{
		return Fail(pPath, "unsupported asset format");
	}

	if (memcmp(bytes.Base(), "TERW", 4) == 0)
	{
		return DumpWorld(pPath, bytes);
	}

	if (memcmp(bytes.Base(), "TERR", 4) == 0)
	{
		return DumpRegion(pPath, bytes);
	}

	return Fail(pPath, "unsupported asset format");
}

static void PrintUsage()
{
	fprintf(
		stderr,
		"usage: terragen <input.terrain.json> <output.terw>\n"
		"       terragen --dump <file.terw|file.ter>\n"
		"       terragen --version\n");
}

static int GenerateTerrainFile(
	const char* pInputPath,
	const char* pOutputPath)
{
	TerrainGenerateResult_t result;
	CFixedString error;
	if (!CTerrainGenerator::Generate(
			pInputPath,
			pOutputPath,
			result,
			error))
	{
		return Fail(
			pInputPath,
			error.IsEmpty() ? "generation failed" : error.c_str());
	}

	printf(
		"%s: %d nodes, %d regions rebuilt, %d unchanged, %d nodes dropped over 5%% coverage, %d nodes dropped any coverage, %u bytes\n",
		pOutputPath,
		int(result.m_NodeCount),
		int(result.m_RebuiltRegionCount),
		int(result.m_UnchangedRegionCount),
		int(result.m_DroppedCoverageNodeCount),
		int(result.m_DroppedAnyCoverageNodeCount),
		unsigned(result.m_WorldBytes));

	return 0;
}

int main(int argc, char* argv[])
{
	if (argc >= 2 && strcmp(argv[1], "--dump") == 0)
	{
		if (argc == 3)
		{
			return DumpTerrain(argv[2]);
		}

		fprintf(stderr, "error: terragen: --dump takes one file\n");
		PrintUsage();

		return 2;
	}

	if (argc >= 2 && strcmp(argv[1], "--version") == 0)
	{
		if (argc == 2)
		{
			printf("terrain 1\n");

			return 0;
		}

		fprintf(stderr, "error: terragen: --version takes no arguments\n");
		PrintUsage();

		return 2;
	}

	const char* pInputPath = CF_NULL;
	const char* pOutputPath = CF_NULL;
	for (int32 i = 1; i < argc; i++)
	{
		const char* pArgument = argv[i];
		if (strncmp(pArgument, "--", 2) == 0)
		{
			fprintf(
				stderr,
				"error: terragen: unknown option '%s'\n",
				pArgument);
			PrintUsage();

			return 2;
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
			"error: %s: unexpected argument '%s'\n",
			pInputPath,
			pArgument);
		PrintUsage();

		return 2;
	}

	if (!pInputPath || !pOutputPath)
	{
		fprintf(
			stderr,
			"error: terragen: %s\n",
			pInputPath ? "missing output path" : "missing input path");
		PrintUsage();

		return 2;
	}

	return GenerateTerrainFile(pInputPath, pOutputPath);
}