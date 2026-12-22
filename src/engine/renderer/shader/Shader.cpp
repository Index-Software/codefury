//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Shader.h"
#include "dbg.h"
#include "renderer/texture/Texture.h"

CShader::CShader(IRenderer* pRenderer)
	: m_pRenderer(pRenderer)
	, m_hProgram(0)
	, m_hAddPassProgram(0)
	, m_hInstancedProgram(0)
	, m_hInstancedAddPassProgram(0)
	, m_Type(ShaderType_t::Default)
{
}

bool CShader::LoadFromFile(const char* pVertexPath, const char* pFragmentPath)
{
	Error("[CShader::LoadFromFile] Not implemented\n");

	return false;
}

bool CShader::CreateFromSource(const char* pName)
{
	m_Name = pName;
	m_hProgram = m_pRenderer->CreateShaderProgram(pName);

	if (!m_hProgram)
	{
		Error("[CShader] Failed to create shader program %s\n", pName);

		return false;
	}

	CFixedString addPassName = m_Name + CFixedString("Add");
	m_hAddPassProgram = 0;
	if (m_pRenderer->HasShaderProgram(addPassName))
	{
		m_hAddPassProgram = m_pRenderer->CreateShaderProgram(addPassName);
		if (!m_hAddPassProgram)
		{
			Warning(
				"[CShader] Failed to create add pass variant %s\n",
				addPassName.Get());
		}
	}

	CFixedString instancedName = m_Name + CFixedString("Instanced");
	m_hInstancedProgram = 0;
	if (m_pRenderer->HasShaderProgram(instancedName))
	{
		m_hInstancedProgram = m_pRenderer->CreateShaderProgram(instancedName);
		if (!m_hInstancedProgram)
		{
			Warning(
				"[CShader] Failed to create instanced variant %s\n",
				instancedName.Get());
		}
	}

	CFixedString instancedAddPassName = m_Name + CFixedString("InstancedAdd");
	m_hInstancedAddPassProgram = 0;
	if (m_pRenderer->HasShaderProgram(instancedAddPassName))
	{
		m_hInstancedAddPassProgram =
			m_pRenderer->CreateShaderProgram(instancedAddPassName);
		if (!m_hInstancedAddPassProgram)
		{
			Warning(
				"[CShader] Failed to create instanced add pass variant %s\n",
				instancedAddPassName.Get());
		}
	}

	return true;
}

void CShader::AddTexture(CTexture* pTexture, uint32 slot)
{
	if (slot > static_cast<uint32>(m_Textures.Count()))
	{
		return;
	}

	m_Textures.Set(static_cast<int32>(slot), pTexture);
}

void CShader::RemoveTexture(uint32 slot)
{
	if (slot >= static_cast<uint32>(m_Textures.Count()))
	{
		return;
	}

	m_Textures.Set(static_cast<int32>(slot), CF_NULL);
}

CRef<CTexture> CShader::GetTexture(uint32 slot) const
{
	return CRef<CTexture>(m_Textures.Get(static_cast<int32>(slot)));
}

bool HasWarnedShader(const char* pShaderName)
{
	static CUtlVector<CFixedString> s_WarnedShaders;
	const CFixedString shaderName(pShaderName ? pShaderName : "");
	for (int32 i = 0; i < s_WarnedShaders.Count(); i++)
	{
		if (s_WarnedShaders[i] == shaderName)
		{
			return true;
		}
	}

	s_WarnedShaders.AddToTail(shaderName);

	return false;
}