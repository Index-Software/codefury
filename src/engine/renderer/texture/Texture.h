//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef TEXTURE_H
#define TEXTURE_H

#pragma once

#include "renderer/AssetLoadState.h"
#include "renderer/Renderer.h"
#include "WrenBind.h"
#include "utils/RefCounted.h"

struct TextureData_t;

class CTexture : public CRefCounted
{
public:
	CTexture(IRenderer* pRenderer) WREN_CONSTRUCTOR("init new()");
	virtual ~CTexture() CF_OVERRIDE;

	bool LoadFromFile(const char* pFilename) WREN_BIND("loadFromFile(_)");
	bool LoadFromFileAsync(const char* pFilename)
		WREN_BIND("loadFromFileAsync(_)");
	static CRef<CTexture> LoadFromFile(IRenderer* pRenderer, const char* pPath)
		WREN_BIND_STATIC("loadFromFile(_)");
	static CRef<CTexture> LoadFromFileAsync(
		IRenderer* pRenderer,
		const char* pPath)
		WREN_BIND_STATIC("loadAsync(_)");
	bool CreateFromImportedTexture(
		const TextureData_t& data,
		const TextureDesc_t& desc,
		const CUtlVector<uint8>& payload,
		const char* pSourcePath,
		bool isLoaded);
	bool CreateFromSourceImage(
		const CUtlVector<uint8>& pixels,
		int32 width,
		int32 height,
		const char* pSourcePath);
	static bool ReadTexture(
		const char* pPath,
		TextureData_t& outData,
		TextureDesc_t& outDesc,
		CUtlVector<uint8>& outPayload,
		CUtlVector<uint8>& outPixels,
		int32& outWidth,
		int32& outHeight,
		bool& outIsImported);
	bool CreateFromMemory(
		uint32 width,
		uint32 height,
		const CUtlVector<uint8>& pixelData)
		WREN_BIND("createFromMemory(_,_,_)");
	bool CreateFromCubeMemory(
		uint32 size,
		const CUtlVector< CUtlVector<uint8> >& faces)
		WREN_BIND("createFromCubeMemory(_,_)");
	bool CreateFromCubeMipMemory(
		uint32 size,
		uint32 mipCount,
		TextureFormat_t::Enum format,
		const CUtlVector< CUtlVector<uint8> >& levelFaces);
	bool CreateCubemapFromEquirect(const char* pFilename, int32 faceSize)
		WREN_BIND("createCubemapFromEquirect(_,_)");

	void Bind(uint32 slot) const;

	static void UpdateAnisoLevels();

	void SetWrapMode(TextureWrapMode_t::Enum mode) WREN_BIND("setWrapMode(_)")
	{
		m_WrapMode = mode;
	}

	TextureWrapMode_t::Enum GetWrapMode() const WREN_BIND("getWrapMode")
	{
		return m_WrapMode;
	}

	void SetMipmapEnabled(bool isEnabled) WREN_BIND("setMipmapEnabled(_)")
	{
		m_IsMipmapEnabled = isEnabled;
	}

	bool GetMipmapEnabled() const WREN_BIND("getMipmapEnabled")
	{
		return m_IsMipmapEnabled;
	}

	void SetAnisoLevel(uint32 anisoLevel) WREN_BIND("setAnisoLevel(_)");

	uint32 GetAnisoLevel() const WREN_BIND("getAnisoLevel")
	{
		return m_AnisoLevel;
	}

	TextureHandle GetHandle() const WREN_BIND("getHandle")
	{
		return m_hTexture;
	}

	uint32 GetWidth() const WREN_BIND("getWidth")
	{
		return m_Width;
	}

	uint32 GetHeight() const WREN_BIND("getHeight")
	{
		return m_Height;
	}

	const CUtlVector<uint8>& GetData() const WREN_BIND("getData")
	{
		return m_Data;
	}

	const CUtlVector< CUtlVector<uint8> >& GetCubeFaces() const
	{
		return m_CubeFaces;
	}

	const CFixedString& GetSourcePath() const
	{
		return m_SourcePath;
	}

	TextureKind_t::Enum GetKind() const
	{
		return m_Kind;
	}

	bool IsSRGB() const
	{
		return m_IsSRGB;
	}

	IRenderer* GetRenderer() const
	{
		return m_pRenderer;
	}

	void SetLoadState(AssetLoadState_t::Enum state)
	{
		m_LoadState = state;
	}

	int32 GetLoadState() const WREN_BIND("getLoadState")
	{
		return int32(m_LoadState);
	}
private:
	void ReplaceTextureHandle(TextureHandle hTexture);
	void ApplyAnisoLevel();
	bool LoadImported(const char* pFilename, const char* pImportedPath);
	bool LoadSourceImage(const char* pFilename);

	CFixedString m_SourcePath;
	CUtlVector<uint8> m_Data;
	CUtlVector< CUtlVector<uint8> > m_CubeFaces;
	IRenderer* m_pRenderer;
	TextureHandle m_hTexture;
	uint32 m_Width;
	uint32 m_Height;
	uint32 m_AnisoLevel;
	TextureWrapMode_t::Enum m_WrapMode;
	TextureKind_t::Enum m_Kind;
	AssetLoadState_t::Enum m_LoadState;
	bool m_IsMipmapEnabled;
	bool m_IsSRGB;
};

#endif // TEXTURE_H