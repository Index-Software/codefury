//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MATERIAL_H
#define MATERIAL_H

#pragma once

#include "renderer/Renderer.h"
#include "renderer/material/MaterialData.h"
#include "renderer/shader/Shader.h"
#include "WrenBind.h"
#include "renderer/texture/Texture.h"
#include "utils/UtlMap.h"
#include "utils/FixedString.h"
#include "utils/RefCounted.h"
#include "mathsfury/Vector4.h"

class CConstantBuffers;

struct SharedLayout_t
{
	IRenderer* m_pRenderer;
	CFixedString m_Name;
	uint32 m_Binding;
	uint32 m_Size;
	UniformBlockLayoutHandle m_hLayout;
};

struct MaterialProperty_t
{
	enum Type_t
	{
		Float,
		Vector
	};

	CVector4 m_Value;
	uint32 m_hBuffer;
	uint32 m_hLayout;
	uint32 m_Binding;
	Type_t m_Type;

	MaterialProperty_t() :
		m_Value(0.0f, 0.0f, 0.0f, 0.0f),
		m_hBuffer(0),
		m_hLayout(0),
		m_Binding(0),
		m_Type(Float)
	{
	}
};

class CMaterial : public CRefCounted
{
public:
	CMaterial(IRenderer* pRenderer) WREN_CONSTRUCTOR("init new()");
	virtual ~CMaterial() CF_OVERRIDE;

	static CRef<CMaterial> LoadFromFile(IRenderer* pRenderer, const char* pPath)
		WREN_BIND_STATIC("loadFromFile(_)");
	static void DestroySharedLayouts(IRenderer* pRenderer);

	void SetShader(const char* pShaderName) WREN_BIND("setShaderName(_)");
	void SetShader(CShader* pShader) WREN_BIND("setShader(_)");
	CRef<CShader> GetShader() const WREN_BIND("getShader");
	void SetTexture(CTexture* pTexture) WREN_BIND("setTexture(_)");
	void SetTexture(uint32 slot, CTexture* pTexture)
		WREN_BIND_FWD("setTexture(_,_)", "WrenFwd_CMaterial_SetTexture");
	CRef<CTexture> GetTexture() const WREN_BIND("getTexture");
	const CRef<CTexture>& GetTexture(uint32 slot) const;
	void SetRenderQueue(int32 queue) WREN_BIND("setRenderQueue(_)");
	int32 GetRenderQueue() const WREN_BIND("getRenderQueue");
	void SetCullMode(CullMode_t::Enum mode);
	CullMode_t::Enum GetCullMode() const;
	bool GetAlphaBlending() const WREN_BIND("getAlphaBlending");
	void SetBlendEnabled(bool isEnabled) WREN_BIND("setBlendEnabled(_)");
	void SetAdditive(bool isAdditive) WREN_BIND("setAdditive(_)");
	const BlendState_t& GetBlendState() const;
	MaterialHandle GetHandle() const WREN_BIND("getHandle");

	void SetFloat(const char* pName, float32 value) WREN_BIND("setFloat(_,_)");
	void SetVector(const char* pName, const CVector4& value);
	float32 GetFloat(const char* pName, float32 defaultValue) const
		WREN_BIND("getFloat(_,_)");
	CRef<CMaterial> Clone() WREN_BIND("clone()");
	void FlushProperties() const WREN_BIND("flushProperties()");
	void Bind(
		IRenderer& renderer,
		const CConstantBuffers& constantBuffers,
		ShaderProgramHandle hProgram) const;

	const CUtlMap<CFixedString, MaterialProperty_t>& GetProperties() const
		WREN_BIND("getProperties")
	{
		return m_Properties;
	}
private:
	CUtlMap<CFixedString, MaterialProperty_t> m_Properties;

	IRenderer* m_pRenderer;
	CRef<CShader> m_pShader;
	CRef<CTexture> m_pTextures[s_MaterialMaxTextureSlots];

	MaterialHandle m_hMaterial;
	int32 m_RenderQueue;
	CullMode_t::Enum m_CullMode;
	BlendState_t m_BlendState;
};

CMaterial* GetDefaultMaterial(IRenderer* pRenderer);
CMaterial* GetDefaultLitMaterial(IRenderer* pRenderer);
void ReleaseDefaultMaterial();

#endif // MATERIAL_H