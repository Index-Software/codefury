//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/texture/Texture.h"
#include "application/Application.h"
#include "config/ConfigVar.h"
#include "dbg.h"
#include "renderer/ibl/EnvironmentFaces.h"
#include "renderer/texture/TextureCache.h"
#include "renderer/texture/TextureData.h"
#include "renderer/texture/TextureSerializer.h"
#include "utils/Utils.h"
#include "mathsfury/Maths.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

static CConfigVar s_rAnisotropy(
	"r_anisotropy",
	int32(-1),
	ConfigVarArchive,
	int32(-1),
	int32(16),
	"Anisotropic filtering: -1 default, 0 off, 2-16 forced");

static CConfigVar s_rTextureLod(
	"r_textureLod",
	CApplication::GetPlatform() == Platform_t::PS3 ? 1 : 0,
	ConfigVarArchive,
	0,
	16,
	"Texture LOD: 0 full source detail, higher values permit lower"
	" source mip levels");

static const size_t s_MaxImportedPathLength = 512;

static CUtlVector<CTexture*> s_Textures;
static int32 s_AppliedAnisotropy = -1;

CTexture::CTexture(IRenderer* pRenderer)
	: m_pRenderer(pRenderer)
	, m_hTexture(0)
	, m_Width(0)
	, m_Height(0)
	, m_AnisoLevel(1)
	, m_WrapMode(TextureWrapMode_t::Repeat)
	, m_Kind(TextureKind_t::Texture2D)
	, m_IsMipmapEnabled(false)
{
	s_Textures.AddToTail(this);
}

CTexture::~CTexture()
{
	s_Textures.FindAndRemove(this);

	if (m_hTexture != 0)
	{
		m_pRenderer->DestroyTexture(m_hTexture);
	}
}

static void GetImportedTexturePath(
	const char* pFilename,
	char (&outPath)[s_MaxImportedPathLength])
{
	const size_t length = strlen(pFilename);
	if (length == 0 || length >= s_MaxImportedPathLength - 4)
	{
		outPath[0] = '\0';

		return;
	}

	memcpy(outPath, pFilename, length + 1);
	char* pLastSlash = strrchr(outPath, '/');
	char* pBaseName = pLastSlash ? pLastSlash + 1 : outPath;
	char* pExtension = strrchr(pBaseName, '.');
	if (pExtension && pExtension != pBaseName)
	{
		*pExtension = '\0';
	}

	strcat(outPath, ".tex");
}

static TextureWrapMode_t::Enum MapImportedWrapMode(uint8 wrapMode)
{
	switch (wrapMode)
	{
		case TextureFileWrapMode_t::MirroredRepeat:
			return TextureWrapMode_t::MirroredRepeat;
		case TextureFileWrapMode_t::ClampToEdge:
			return TextureWrapMode_t::ClampToEdge;
		default:
			return TextureWrapMode_t::Repeat;
	}
}

static bool ReadImportedMipChain(
	FILE* pFile,
	const TextureData_t& data,
	uint32 lod,
	TextureDesc_t& outDesc,
	CUtlVector<uint8>& outPayload)
{
	TextureDesc_t fullDesc;
	if (!data.GetDesc(fullDesc))
	{
		return false;
	}

	TextureDesc_t outputDesc;
	if (!data.GetDesc(outputDesc, lod))
	{
		return false;
	}

	const uint32 faceCount =
		outputDesc.m_Kind == TextureKind_t::Cube ? 6 : 1;
	const uint32 fullFaceStride =
		CTextureLayout::GetTextureFaceStride(fullDesc);
	const uint32 outputFaceStride =
		CTextureLayout::GetTextureFaceStride(outputDesc);
	const uint32 outputFaceSize =
		CTextureLayout::GetTextureFaceByteSize(outputDesc);
	const uint32 lodByteOffset =
		CTextureLayout::GetTextureFaceByteSize(fullDesc) -
		outputFaceSize;

	outPayload.SetCount(
		int32(CTextureLayout::GetTexturePayloadByteSize(outputDesc)));
	memset(outPayload.Base(), 0, size_t(outPayload.Count()));

	for (uint32 face = 0; face < faceCount; face++)
	{
		const long offset = long(s_TexturePayloadOffset) +
			long(face * fullFaceStride) +
			long(lodByteOffset);
		if (fseek(pFile, offset, SEEK_SET) != 0 ||
			fread(outPayload.Base() + int32(face * outputFaceStride),
				1,
				size_t(outputFaceSize),
				pFile) != size_t(outputFaceSize))
		{
			return false;
		}
	}

	outDesc = outputDesc;

	return true;
}

static bool ReadImportedFile(
	FILE* pFile,
	TextureData_t& outData,
	TextureDesc_t& outDesc,
	CUtlVector<uint8>& outPayload)
{
	if (fseek(pFile, 0, SEEK_END) != 0)
	{
		return false;
	}

	const long fileLength = ftell(pFile);
	if (fileLength <= 0 || fileLength > 0x7fffffff ||
		fseek(pFile, 0, SEEK_SET) != 0)
	{
		return false;
	}

	CUtlVector<uint8> header;
	header.SetCount(int32(s_TexturePayloadOffset));
	if (fread(header.Base(),
			1,
			size_t(s_TexturePayloadOffset),
			pFile) != size_t(s_TexturePayloadOffset))
	{
		return false;
	}

	if (!CTextureSerializer::DeserializeHeader(
			header,
			uint32(fileLength),
			outData))
	{
		return false;
	}

	const uint32 actualLod = CMaths::Min(
		uint32(outData.m_MaxLod),
		uint32(s_rTextureLod.GetInt()));

	return ReadImportedMipChain(pFile, outData, actualLod, outDesc, outPayload);
}

bool CTexture::LoadFromFile(const char* pFilename)
{
	char importedPath[s_MaxImportedPathLength];
	GetImportedTexturePath(pFilename, importedPath);
	if (importedPath[0] != '\0' &&
		CUtils::FileExists(CFixedString(importedPath)))
	{
		return LoadImported(pFilename, importedPath);
	}

	const CFixedString fullPath = CUtils::GetFullPath(pFilename);

	int32 width;
	int32 height;
	int32 channels;
	uint8* pImageData = reinterpret_cast<uint8*>(stbi_load(
		fullPath.c_str(),
		&width,
		&height,
		&channels,
		STBI_rgb_alpha));

	if (!pImageData)
	{
		Error("[CTexture] Failed to load image %s\n", fullPath.c_str());

		return false;
	}

	uint64 dataSize = uint64(width) * uint64(height) * 4;
	m_Data.SetCount(int32(dataSize));
	if (m_Data.Base() == CF_NULL)
	{
		Error("[CTexture] Failed to allocate m_Data buffer!\n");

		stbi_image_free(pImageData);

		return false;
	}

	memcpy(m_Data.Base(), pImageData, uint64(dataSize));

	stbi_image_free(pImageData);

	const TextureHandle hTexture = m_pRenderer->CreateTexture2D(
		uint32(width),
		uint32(height),
		TextureFormat_t::RGBA8,
		m_Data.Base(),
		m_IsMipmapEnabled);

	if (hTexture == 0)
	{
		Error("[CTexture] Failed to create texture %s\n", fullPath.c_str());

		return false;
	}

	ReplaceTextureHandle(hTexture);
	m_Width = uint32(width);
	m_Height = uint32(height);
	m_Kind = TextureKind_t::Texture2D;
	m_SourcePath = pFilename;

	ApplyAnisoLevel();

	return true;
}

CRef<CTexture> CTexture::LoadFromFile(IRenderer* pRenderer, const char* pPath)
{
	return CTextureCache::LoadFromFile(pRenderer, pPath);
}

bool CTexture::CreateFromMemory(
	uint32 width,
	uint32 height,
	const CUtlVector<uint8>& pixelData)
{
	if (pixelData.Count() == 0)
	{
		return false;
	}

	const TextureHandle hTexture = m_pRenderer->CreateTexture2D(
		width,
		height,
		TextureFormat_t::RGBA8,
		pixelData.Base(),
		m_IsMipmapEnabled);
	if (hTexture == 0)
	{
		Error("[CTexture] Failed to create texture from memory\n");

		return false;
	}

	ReplaceTextureHandle(hTexture);
	m_Width = width;
	m_Height = height;
	m_Kind = TextureKind_t::Texture2D;
	m_Data = pixelData;

	ApplyAnisoLevel();

	return true;
}

bool CTexture::CreateFromCubeMemory(
	uint32 size,
	const CUtlVector< CUtlVector<uint8> >& faces)
{
	if (faces.Count() != 6)
	{
		return false;
	}

	const void* pFacePtrs[6];
	for (int32 i = 0; i < 6; i++)
	{
		if (faces[i].Count() == 0)
		{
			return false;
		}

		pFacePtrs[i] = faces[i].Base();
	}

	const TextureHandle hTexture = m_pRenderer->CreateTextureCube(
		size,
		TextureFormat_t::RGBA8,
		pFacePtrs);
	if (hTexture == 0)
	{
		Error("[CTexture] Failed to create cube texture from memory\n");

		return false;
	}

	ReplaceTextureHandle(hTexture);
	m_Width = size;
	m_Height = size;
	m_WrapMode = TextureWrapMode_t::ClampToEdge;
	m_Kind = TextureKind_t::Cube;

	ApplyAnisoLevel();

	m_CubeFaces = faces;

	return true;
}

bool CTexture::CreateFromCubeMipMemory(
	uint32 size,
	uint32 mipCount,
	TextureFormat_t::Enum format,
	const CUtlVector< CUtlVector<uint8> >& levelFaces)
{
	if (levelFaces.Count() != int32(6 * mipCount))
	{
		return false;
	}

	CUtlVector<const void*> facePtrs;
	facePtrs.SetCount(levelFaces.Count());
	for (int32 i = 0; i < levelFaces.Count(); i++)
	{
		if (levelFaces[i].Count() == 0)
		{
			return false;
		}

		facePtrs[i] = levelFaces[i].Base();
	}

	const TextureHandle hTexture = m_pRenderer->CreateTextureCube(
		size,
		format,
		facePtrs.Base(),
		mipCount);
	if (hTexture == 0)
	{
		Error("[CTexture] Failed to create mipmapped cube texture\n");

		return false;
	}

	ReplaceTextureHandle(hTexture);
	m_Width = size;
	m_Height = size;
	m_WrapMode = TextureWrapMode_t::ClampToEdge;
	m_Kind = TextureKind_t::Cube;

	ApplyAnisoLevel();

	return true;
}

bool CTexture::CreateCubemapFromEquirect(const char* pFilename, int32 faceSize)
{
	const CFixedString fullPath = CUtils::GetFullPath(pFilename);

	int32 width, height, channels;
	uint8* pData = reinterpret_cast<uint8*>(
		stbi_load(fullPath.c_str(), &width, &height, &channels, 4));
	if (!pData)
	{
		Error(
			"[CTexture] Failed to load equirectangular texture: %s\n",
			fullPath.c_str());

		return false;
	}

	Msg(
		"Converting equirectangular to cubemap (%dx%d)...\n",
		faceSize,
		faceSize);

	CUtlVector< CUtlVector<uint8> > faces;
	CEnvironmentFaces::ConvertEquirectToFaces(
		pData, width, height, faceSize, faces);
	stbi_image_free(pData);

	if (!CreateFromCubeMemory(uint32(faceSize), faces))
	{
		return false;
	}

	m_SourcePath = pFilename;

	return true;
}

void CTexture::Bind(uint32 slot) const
{
	m_pRenderer->SetTexture(m_hTexture, slot, ShaderStageFragment, m_WrapMode);
}

void CTexture::UpdateAnisoLevels()
{
	const int32 anisotropy = s_rAnisotropy.GetInt();
	if (anisotropy == s_AppliedAnisotropy)
	{
		return;
	}

	s_AppliedAnisotropy = anisotropy;

	for (int32 i = 0; i < s_Textures.Count(); i++)
	{
		s_Textures[i]->ApplyAnisoLevel();
	}
}

void CTexture::SetAnisoLevel(uint32 anisoLevel)
{
	m_AnisoLevel = anisoLevel > 0 ? anisoLevel : 1;
	ApplyAnisoLevel();
}

void CTexture::ReplaceTextureHandle(TextureHandle hTexture)
{
	if (m_hTexture != 0)
	{
		m_pRenderer->DestroyTexture(m_hTexture);
	}

	m_hTexture = hTexture;
}

void CTexture::ApplyAnisoLevel()
{
	if (m_hTexture == 0)
	{
		return;
	}

	const int32 anisotropy = s_rAnisotropy.GetInt();
	uint32 anisoLevel = m_AnisoLevel;
	if (anisotropy >= 0 && anisotropy <= 1)
	{
		anisoLevel = 1;
	}
	else if (anisotropy > 1 && m_IsMipmapEnabled)
	{
		anisoLevel = uint32(anisotropy);
	}

	m_pRenderer->SetTextureAnisoLevel(m_hTexture, anisoLevel);
}

bool CTexture::LoadImported(const char* pFilename, const char* pImportedPath)
{
	const CFixedString fullPath =
		CUtils::GetFullPath(CFixedString(pImportedPath));

	FILE* pFile = fopen(fullPath.c_str(), "rb");
	TextureData_t data;
	TextureDesc_t desc;
	CUtlVector<uint8> payload;
	const bool isLoaded = pFile &&
		ReadImportedFile(pFile, data, desc, payload);
	if (pFile)
	{
		fclose(pFile);
	}

	const TextureKind_t::Enum kind = data.m_Kind == TextureFileKind_t::Cube
		? TextureKind_t::Cube
		: TextureKind_t::Texture2D;

	if (!isLoaded)
	{
		if (kind == TextureKind_t::Cube && m_hTexture == 0)
		{
			m_Kind = kind;
		}

		Error("[CTexture] Failed to load imported texture %s\n",
			fullPath.c_str());

		return false;
	}

	const TextureHandle hTexture = m_pRenderer->CreateTexture(
		desc,
		payload.Base(),
		payload.Count());
	if (hTexture == 0)
	{
		if (kind == TextureKind_t::Cube && m_hTexture == 0)
		{
			m_Kind = kind;
		}

		Error("[CTexture] Failed to create imported texture %s\n",
			fullPath.c_str());

		return false;
	}

	ReplaceTextureHandle(hTexture);
	m_Kind = kind;
	m_Width = desc.m_Width;
	m_Height = desc.m_Height;
	m_IsMipmapEnabled = desc.m_MipCount > 1;
	m_WrapMode = MapImportedWrapMode(data.m_WrapMode);
	m_SourcePath = pFilename;
	m_Data.RemoveAll();
	m_CubeFaces.RemoveAll();

	ApplyAnisoLevel();

	return true;
}