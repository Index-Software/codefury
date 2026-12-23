//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Material.h"
#include "MaterialCache.h"
#include "dbg.h"
#include "renderer/RenderTypes.h"
#include "renderer/ConstantBuffers.h"
#include "renderer/texture/Texture.h"
#include "renderer/shader/Shader.h"
#include "mathsfury/Vector4.h"
#include "shaders/ShaderBindings.h"
#include "utils/UniqueID.h"

static CUtlVector<SharedLayout_t> s_Layouts;

static UniformBlockLayoutHandle GetSharedLayout(
	IRenderer* pRenderer,
	const char* pName,
	uint32 binding,
	uint32 size)
{
	for (int32 i = 0; i < s_Layouts.Count(); i++)
	{
		const SharedLayout_t& shared = s_Layouts[i];
		if (shared.m_pRenderer == pRenderer &&
			shared.m_Name == pName &&
			shared.m_Binding == binding &&
			shared.m_Size == size)
		{
			return shared.m_hLayout;
		}
	}

	UniformBlockLayout_t layout;
	layout.m_UniformNames.AddToTail(pName);
	layout.m_Binding = binding;
	layout.m_Size = size;
	SharedLayout_t shared;
	shared.m_pRenderer = pRenderer;
	shared.m_Name = pName;
	shared.m_Binding = binding;
	shared.m_Size = size;
	shared.m_hLayout = pRenderer->CreateUniformBlockLayout(layout);
	s_Layouts.AddToTail(shared);

	return shared.m_hLayout;
}

static bool CreatePropertyBuffer(
	IRenderer* pRenderer,
	const CRef<CShader>& pShader,
	const char* pName,
	uint32 size,
	MaterialProperty_t& outProp)
{
	int32 binding = pRenderer->GetUniformBlockBinding(
		pShader->GetHandle(),
		pName);
	if (binding < 0 && pShader->GetInstancedHandle() != 0)
	{
		binding = pRenderer->GetUniformBlockBinding(
			pShader->GetInstancedHandle(),
			pName);
	}
	outProp.m_Binding = (binding >= 0)
		? uint32(binding)
		: uint32(CF_BINDING_UNUSED);
	outProp.m_hLayout = GetSharedLayout(
		pRenderer,
		pName,
		outProp.m_Binding,
		size);
	outProp.m_hBuffer = pRenderer->CreateConstantBuffer(
		size,
		BufferUsage_t::Dynamic);

	return binding >= 0;
}

CMaterial::CMaterial(IRenderer* pRenderer)
	: m_pRenderer(pRenderer)
	, m_hMaterial(CUniqueID::Generate())
	, m_RenderQueue(RenderQueue_t::Opaque)
	, m_CullMode(CullMode_t::Back)
{
	m_BlendState.m_IsEnabled = true;
	m_BlendState.m_IsAdditive = false;
}

CMaterial::~CMaterial()
{
	for (int32 i = m_Properties.FirstInorder();
		m_Properties.IsValidIndex(i);
		i = m_Properties.NextInorder(i))
	{
		const MaterialProperty_t& prop = m_Properties.Element(i);
		if (prop.m_hBuffer)
		{
			m_pRenderer->DestroyBuffer(prop.m_hBuffer);
		}
	}
}

CRef<CMaterial> CMaterial::LoadFromFile(
	IRenderer* pRenderer,
	const char* pPath)
{
	return CMaterialCache::LoadFromFile(pRenderer, pPath);
}

void CMaterial::DestroySharedLayouts(IRenderer* pRenderer)
{
	if (!pRenderer)
	{
		return;
	}

	for (int32 i = s_Layouts.Count() - 1; i >= 0; i--)
	{
		if (s_Layouts[i].m_pRenderer != pRenderer)
		{
			continue;
		}

		pRenderer->DestroyUniformBlockLayout(s_Layouts[i].m_hLayout);
		s_Layouts.RemoveAt(i);
	}
}

void CMaterial::SetShader(const char* pShaderName)
{
	CRef<CShader> pShader = CRef<CShader>::Create(m_pRenderer);
	if (!pShader.IsValid())
	{
		Error("[CMaterial] Failed to create shader %s\n", pShaderName);

		return;
	}
	if (!pShader->CreateFromSource(pShaderName))
	{
		return;
	}

	m_pShader = pShader;
}

void CMaterial::SetShader(CShader* pShader)
{
	m_pShader.Reset(pShader);
}

CRef<CShader> CMaterial::GetShader() const
{
	return m_pShader;
}

void CMaterial::SetTexture(CTexture* pTexture)
{
	SetTexture(MaterialTextureSlot_t::BaseColor, pTexture);
}

void CMaterial::SetTexture(uint32 slot, CTexture* pTexture)
{
	if (slot >= s_MaterialMaxTextureSlots)
	{
		return;
	}

	if (pTexture &&
		(slot == MaterialTextureSlot_t::Normal ||
			slot == MaterialTextureSlot_t::MetalRough) &&
		pTexture->IsSRGB())
	{
		Error(
			"[CMaterial] Texture %s in slot %u is sRGB; "
			"normal and metal/rough data must be linear\n",
			pTexture->GetSourcePath().c_str(),
			slot);
	}

	m_pTextures[slot].Reset(pTexture);
}

CRef<CTexture> CMaterial::GetTexture() const
{
	return m_pTextures[MaterialTextureSlot_t::BaseColor];
}

const CRef<CTexture>& CMaterial::GetTexture(uint32 slot) const
{
	static const CRef<CTexture> s_EmptyTexture;
	if (slot >= s_MaterialMaxTextureSlots)
	{
		return s_EmptyTexture;
	}

	return m_pTextures[slot];
}

void CMaterial::SetRenderQueue(int32 queue)
{
	m_RenderQueue = queue;
}

int32 CMaterial::GetRenderQueue() const
{
	return m_RenderQueue;
}

void CMaterial::SetCullMode(CullMode_t::Enum mode)
{
	m_CullMode = mode;
}

CullMode_t::Enum CMaterial::GetCullMode() const
{
	return m_CullMode;
}

bool CMaterial::GetAlphaBlending() const
{
	return m_RenderQueue > RenderQueue_t::Cutoff;
}

void CMaterial::SetBlendEnabled(bool isEnabled)
{
	m_BlendState.m_IsEnabled = isEnabled;
}

void CMaterial::SetAdditive(bool isAdditive)
{
	m_BlendState.m_IsAdditive = isAdditive;
}

const BlendState_t& CMaterial::GetBlendState() const
{
	return m_BlendState;
}

MaterialHandle CMaterial::GetHandle() const
{
	return m_hMaterial;
}

void CMaterial::SetFloat(const char* pName, float32 value)
{
	if (!m_pShader.IsValid())
	{
		Error("[CMaterial] SetFloat %s needs a shader\n", pName);

		return;
	}

	int32 index = m_Properties.Find(CFixedString(pName));
	if (index != m_Properties.InvalidIndex())
	{
		m_Properties.Element(index).m_Value.m_X = value;

		return;
	}

	MaterialProperty_t prop;
	prop.m_Type = MaterialProperty_t::Float;
	prop.m_Value = CVector4(value, 0.0f, 0.0f, 0.0f);
	if (!CreatePropertyBuffer(
		m_pRenderer,
		m_pShader,
		pName,
		sizeof(float32),
		prop))
	{
		WarningOnce(
			"[CMaterial] Property '%s' is not used by the shader\n",
			pName);
	}

	m_Properties.Insert(CFixedString(pName), prop);
}

void CMaterial::SetVector(const char* pName, const CVector4& value)
{
	if (!m_pShader.IsValid())
	{
		Error("[CMaterial] SetVector %s needs a shader\n", pName);

		return;
	}

	int32 index = m_Properties.Find(CFixedString(pName));
	if (index != m_Properties.InvalidIndex())
	{
		m_Properties.Element(index).m_Value = value;

		return;
	}

	MaterialProperty_t prop;
	prop.m_Type = MaterialProperty_t::Vector;
	prop.m_Value = value;
	if (!CreatePropertyBuffer(
		m_pRenderer,
		m_pShader,
		pName,
		sizeof(CVector4),
		prop))
	{
		WarningOnce(
			"[CMaterial] Property '%s' is not used by the shader\n",
			pName);
	}

	m_Properties.Insert(CFixedString(pName), prop);
}

float32 CMaterial::GetFloat(const char* pName, float32 defaultValue) const
{
	const int32 index = m_Properties.Find(CFixedString(pName));
	if (index == m_Properties.InvalidIndex() ||
		m_Properties.Element(index).m_Type != MaterialProperty_t::Float)
	{
		return defaultValue;
	}

	return m_Properties.Element(index).m_Value.m_X;
}

CRef<CMaterial> CMaterial::Clone()
{
	CRef<CMaterial> clone = CRef<CMaterial>::Create(m_pRenderer);
	if (!clone.IsValid())
	{
		return clone;
	}

	clone->m_pShader = m_pShader;
	for (uint32 i = 0; i < s_MaterialMaxTextureSlots; i++)
	{
		clone->m_pTextures[i] = m_pTextures[i];
	}

	clone->m_RenderQueue = m_RenderQueue;
	clone->m_CullMode = m_CullMode;
	clone->m_BlendState = m_BlendState;

	for (int32 i = m_Properties.FirstInorder();
		m_Properties.IsValidIndex(i);
		i = m_Properties.NextInorder(i))
	{
		const MaterialProperty_t& prop = m_Properties.Element(i);
		const char* pName = m_Properties.Key(i).c_str();
		if (prop.m_Type == MaterialProperty_t::Float)
		{
			clone->SetFloat(pName, prop.m_Value.m_X);
		}
		else
		{
			clone->SetVector(pName, prop.m_Value);
		}
	}

	return clone;
}

void CMaterial::FlushProperties() const
{
	const bool hasMSAA = m_pRenderer &&
		m_pRenderer->GetMSAASampleCount() > 1;

	for (int32 i = m_Properties.FirstInorder();
		m_Properties.IsValidIndex(i);
		i = m_Properties.NextInorder(i))
	{
		const MaterialProperty_t& prop = m_Properties.Element(i);
		if (!prop.m_hBuffer || !prop.m_hLayout)
		{
			continue;
		}

		CVector4 value = prop.m_Value;
		if (!hasMSAA &&
			m_Properties.Key(i) == CFixedString("AlphaCoverage") &&
			value.m_X > 0.0f)
		{
			value.m_X = 0.0f;
		}

		if (prop.m_Type == MaterialProperty_t::Float)
		{
			m_pRenderer->UpdateBuffer(
				prop.m_hBuffer,
				&value.m_X,
				sizeof(float32),
				0);
		}
		else
		{
			m_pRenderer->UpdateBuffer(
				prop.m_hBuffer,
				&value,
				sizeof(CVector4),
				0);
		}

		m_pRenderer->SetConstantBuffer(
			prop.m_hBuffer,
			prop.m_hLayout,
			prop.m_Binding,
			ShaderStageAll);
	}
}

void CMaterial::Bind(
	IRenderer& renderer,
	const CConstantBuffers& constantBuffers,
	ShaderProgramHandle hProgram) const
{
	renderer.SetCullMode(GetCullMode());

	const CRef<CShader>& shader = GetShader();
	CShader* pShader = shader.Get();
	if (!pShader)
	{
		return;
	}

	renderer.SetShaderProgram(hProgram);

	constantBuffers.BindShared(renderer);

	const CUtlVector<CTexture*>& shaderTextures = pShader->GetTextures();
	for (int32 textureIndex = 0;
		textureIndex < shaderTextures.Count();
		textureIndex++)
	{
		CTexture* pShaderTexture = shaderTextures[textureIndex];
		if (pShaderTexture)
		{
			pShaderTexture->Bind(uint32(textureIndex));
		}
	}

	for (uint32 slot = 0; slot < s_MaterialMaxTextureSlots; slot++)
	{
		const CRef<CTexture>& texture = GetTexture(slot);
		if (texture.IsValid())
		{
			texture->Bind(slot);
		}
	}

	constantBuffers.BindMaterialDefaults(renderer);
	FlushProperties();
}

static CRef<CMaterial> s_pDefaultMaterial;

CMaterial* GetDefaultMaterial(IRenderer* pRenderer)
{
	if (!s_pDefaultMaterial.IsValid())
	{
		CRef<CMaterial> material = CRef<CMaterial>::Create(pRenderer);
		if (!material.IsValid())
		{
			return CF_NULL;
		}

		material->SetShader("Error");
		material->SetRenderQueue(RenderQueue_t::Overlay);

		CRef<CTexture> texture = CRef<CTexture>::Create(pRenderer);
		if (texture.IsValid() &&
			texture->LoadFromFile("assets/error_material.png"))
		{
			material->SetTexture(texture.Get());
		}

		s_pDefaultMaterial = material;
	}

	return s_pDefaultMaterial.Get();
}

static CRef<CMaterial> s_pDefaultLitMaterial;

CMaterial* GetDefaultLitMaterial(IRenderer* pRenderer)
{
	if (!s_pDefaultLitMaterial.IsValid())
	{
		CRef<CMaterial> material = CRef<CMaterial>::Create(pRenderer);
		if (!material.IsValid())
		{
			return CF_NULL;
		}

		material->SetShader("lighting/Lit");
		if (material->GetShader().IsValid())
		{
			material->SetFloat("Smoothness", 0.5f);
			material->SetFloat("Metallic", 0.0f);
		}

		s_pDefaultLitMaterial = material;
	}

	return s_pDefaultLitMaterial.Get();
}

void ReleaseDefaultMaterial()
{
	s_pDefaultMaterial.Reset();
	s_pDefaultLitMaterial.Reset();
}