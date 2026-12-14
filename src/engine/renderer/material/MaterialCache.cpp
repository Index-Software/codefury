//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/material/MaterialCache.h"
#include "renderer/material/Material.h"
#include "renderer/material/MaterialData.h"
#include "renderer/material/MaterialSerializer.h"
#include "renderer/texture/TextureCache.h"
#include "renderer/texture/Texture.h"
#include "utils/AssetCache.h"
#include "utils/FixedString.h"
#include "utils/UtlVector.h"
#include "utils/Utils.h"
#include "dbg.h"

struct MaterialReadResult_t
{
	enum Enum
	{
		Success,
		Missing,
		Broken
	};
};

static CAssetCache<CMaterial> s_Cache;
static CUtlVector<CFixedString> s_MissingPaths;
static CUtlVector<CFixedString> s_BrokenPaths;

static bool ContainsPath(
	const CUtlVector<CFixedString>& paths,
	const CFixedString& path)
{
	for (int32 i = 0; i < paths.Count(); i++)
	{
		if (paths[i] == path)
		{
			return true;
		}
	}

	return false;
}

static CRef<CMaterial> GetMissingMaterial(IRenderer* pRenderer)
{
	return CRef<CMaterial>(GetDefaultLitMaterial(pRenderer));
}

static CRef<CMaterial> GetBrokenMaterial(IRenderer* pRenderer)
{
	return CRef<CMaterial>(GetDefaultMaterial(pRenderer));
}

static MaterialReadResult_t::Enum ReadMaterial(
	const char* pPath,
	MaterialData_t& outData)
{
	const CFixedString path(pPath);
	if (!CUtils::FileExists(path))
	{
		return MaterialReadResult_t::Missing;
	}

	const CUtlVector<uint8> bytes = CUtils::ReadBinaryFile(path);
	if (bytes.Count() == 0)
	{
		Error("[CMaterialCache] Failed to read material %s\n", pPath);

		return MaterialReadResult_t::Broken;
	}
	if (!CMaterialSerializer::Deserialize(bytes, outData))
	{
		Error("[CMaterialCache] Invalid material %s\n", pPath);

		return MaterialReadResult_t::Broken;
	}

	return MaterialReadResult_t::Success;
}

static CRef<CMaterial> CreateMaterial(
	IRenderer* pRenderer,
	const char* pPath,
	const MaterialData_t& data)
{
	CRef<CMaterial> material = CRef<CMaterial>::Create(pRenderer);
	if (!material.IsValid())
	{
		Error("[CMaterialCache] Failed to allocate material %s\n", pPath);

		return CRef<CMaterial>();
	}

	material->SetShader(data.m_Shader.c_str());
	if (!material->GetShader().IsValid())
	{
		return CRef<CMaterial>();
	}

	material->SetRenderQueue(data.m_Queue);
	material->SetCullMode(static_cast<CullMode_t::Enum>(data.m_Cull));
	material->SetAdditive(
		(data.m_Flags & MaterialFlags_t::Additive) != 0);

	for (int32 i = 0; i < data.m_Properties.Count(); i++)
	{
		const MaterialPropertyData_t& property = data.m_Properties[i];
		if (property.m_Type == MaterialPropertyType_t::Float)
		{
			material->SetFloat(
				property.m_Name.c_str(),
				property.m_Value[0]);
		}
		else
		{
			material->SetVector(
				property.m_Name.c_str(),
				CVector4(
					property.m_Value[0],
					property.m_Value[1],
					property.m_Value[2],
					property.m_Value[3]));
		}
	}

	for (int32 i = 0; i < data.m_Textures.Count(); i++)
	{
		const MaterialTextureData_t& textureData = data.m_Textures[i];
		const CFixedString texturePath =
			CFixedString("assets/") + textureData.m_Path;
		CRef<CTexture> texture = CTextureCache::LoadFromFile(
			pRenderer,
			texturePath.c_str());
		if (!texture.IsValid())
		{
			Error("[CMaterialCache] Failed to create textures for %s\n", pPath);

			return CRef<CMaterial>();
		}

		if ((textureData.m_Slot == MaterialTextureSlot_t::Normal ||
				textureData.m_Slot == MaterialTextureSlot_t::MetalRough) &&
			texture->IsSRGB())
		{
			Error(
				"[CMaterialCache] %s: texture %s must be linear, "
				"import it with srgb off\n",
				pPath,
				textureData.m_Path.c_str());

			return CRef<CMaterial>();
		}

		material->SetTexture(textureData.m_Slot, texture.Get());
	}

	return material;
}

CRef<CMaterial> CMaterialCache::LoadFromFile(
	IRenderer* pRenderer,
	const char* pPath)
{
	if (!pRenderer)
	{
		return CRef<CMaterial>();
	}

	const CFixedString path(pPath);
	CRef<CMaterial> cached = s_Cache.Find(path);
	if (cached.IsValid())
	{
		return cached;
	}
	if (ContainsPath(s_MissingPaths, path))
	{
		return GetMissingMaterial(pRenderer);
	}
	if (ContainsPath(s_BrokenPaths, path))
	{
		return GetBrokenMaterial(pRenderer);
	}

	MaterialData_t data;
	const MaterialReadResult_t::Enum result = ReadMaterial(pPath, data);
	if (result == MaterialReadResult_t::Missing)
	{
		s_MissingPaths.AddToTail(path);

		return GetMissingMaterial(pRenderer);
	}
	if (result == MaterialReadResult_t::Broken)
	{
		s_BrokenPaths.AddToTail(path);

		return GetBrokenMaterial(pRenderer);
	}

	CRef<CMaterial> material = CreateMaterial(pRenderer, pPath, data);
	if (!material.IsValid())
	{
		s_BrokenPaths.AddToTail(path);

		return GetBrokenMaterial(pRenderer);
	}

	s_Cache.Add(path, material.Get());

	return material;
}

void CMaterialCache::Release(CMaterial* pMaterial)
{
	s_Cache.Release(pMaterial);
}

void CMaterialCache::ReleaseUnused()
{
	s_MissingPaths.RemoveAll();
	s_BrokenPaths.RemoveAll();
	s_Cache.ReleaseUnused();
}

void CMaterialCache::ReleaseAll()
{
	s_MissingPaths.RemoveAll();
	s_BrokenPaths.RemoveAll();
	s_Cache.ReleaseAll();
}