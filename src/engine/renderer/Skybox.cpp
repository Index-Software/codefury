//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Skybox.h"
#include "MeshBuilder.h"
#include "renderer/RenderTypes.h"
#include "renderer/shader/Shader.h"
#include "renderer/texture/Texture.h"
#include "renderer/texture/TextureCache.h"
#include "utils/AssetDatabase.h"
#include "mathsfury/Maths.h"

CSkybox::CSkybox(IRenderer* pRenderer) :
	m_pRenderer(pRenderer),
	m_pTransform(CRef<CTransform>::Create())
{
}

bool CSkybox::Init()
{
	m_pTransform->SetScale(CVector3(1.0f, 1.0f, 1.0f));
	m_pTransform->SetPosition(CVector3d(0.0, 0.0, 0.0));

	return true;
}

bool CSkybox::LoadFromFile(const char* pPath)
{
	CRef<CShader> shader = CRef<CShader>::Create(m_pRenderer);
	if (!shader.IsValid() ||
		!shader->CreateFromSource("skybox/SkyboxCubemap"))
	{
		Warning("[CSkybox] Failed to create skybox shader\n");

		return false;
	}

	shader->SetType(ShaderType_t::Skybox);

	CRef<CTexture> texture = CTextureCache::LoadFromFile(
		m_pRenderer,
		pPath);
	if (!texture.IsValid())
	{
		Warning("[CSkybox] Failed to load skybox texture %s\n", pPath);

		return false;
	}

	shader->AddTexture(texture.Get(), 0);

	CRef<CMaterial> material = CRef<CMaterial>::Create(m_pRenderer);
	if (!material.IsValid())
	{
		Warning("[CSkybox] Failed to create skybox material\n");

		return false;
	}

	material->SetShader(shader.Get());

	if (!Init() || !SetMaterial(material.Get()))
	{
		return false;
	}

	return true;
}

CRef<CSkybox> CSkybox::LoadFromAsset(
	IRenderer* pRenderer,
	const AssetGUID_t& guid)
{
	const AssetEntry_t* entry = CAssetDatabase::FindByGUID(guid);
	if (!entry || entry->m_Type != AssetType_t::Texture)
	{
		char guidBuffer[33];
		guid.WriteHex(guidBuffer);
		Warning("[CSkybox] Failed to resolve skybox asset %s\n", guidBuffer);

		return CRef<CSkybox>();
	}

	if (!pRenderer)
	{
		Warning("[CSkybox] No renderer for skybox %s\n", entry->m_Path.c_str());

		return CRef<CSkybox>();
	}

	CRef<CSkybox> skybox = CRef<CSkybox>::Create(pRenderer);
	if (!skybox.IsValid() ||
		!skybox->LoadFromFile(entry->m_Path.c_str()))
	{
		return CRef<CSkybox>();
	}

	return skybox;
}

bool CSkybox::SetMaterial(CMaterial* pMaterial)
{
	if (!pMaterial)
	{
		return false;
	}

	CShader* pShader = pMaterial->GetShader();
	if (!pShader)
	{
		Warning("[CSkybox] Material has no shader\n");

		return false;
	}

	if (pShader->GetType() != ShaderType_t::Skybox)
	{
		Warning("[CSkybox] Material shader type is not Skybox\n");
	}

	m_pMaterial.Reset(pMaterial);
	m_pMaterial->SetRenderQueue(RenderQueue_t::Background);

	if (pShader->GetType() == ShaderType_t::Skybox)
	{
		CVertexLayout quadLayout;
		quadLayout.AddAttribute(
			"position",
			uint32(VertexFormat_t::Float2),
			0,
			VertexSemantic_t::Position);
		quadLayout.SetStride(sizeof(float32) * 2);

		m_pMesh = CRef<CMesh>::Create(quadLayout);
		if (!m_pMesh.IsValid())
		{
			return false;
		}

		CUtlVector<float32> verts;
		verts.AddToTail(-1.0f);
		verts.AddToTail(-1.0f);

		verts.AddToTail(1.0f);
		verts.AddToTail(-1.0f);

		verts.AddToTail(1.0f);
		verts.AddToTail(1.0f);

		verts.AddToTail(-1.0f);
		verts.AddToTail(1.0f);

		CUtlVector<uint32> indices;
		indices.AddToTail(0);
		indices.AddToTail(1);
		indices.AddToTail(2);

		indices.AddToTail(0);
		indices.AddToTail(2);
		indices.AddToTail(3);

		m_pMesh->SetVertices(verts);
		m_pMesh->SetIndices(indices);
		m_pMesh->SetMaterial(m_pMaterial.Get());
		if (!m_pMesh->Upload(*m_pRenderer))
		{
			AssertMsg(false, "[CSkybox] Mesh upload failed");

			return false;
		}

		m_pTransform->SetScale(CVector3(1.0f, 1.0f, 1.0f));
	}
	else
	{
		m_pMesh = CMeshBuilder::CreateCube(
			m_pRenderer,
			m_pMaterial.Get(),
			0.5f,
			CColor(1.0f, 1.0f, 1.0f, 1.0f),
			FaceOrientation_t::Inwards);
		if (!m_pMesh.IsValid())
		{
			return false;
		}

		m_pTransform->SetScale(CVector3(1.0f, 1.0f, 1.0f));
	}

	return true;
}

void CSkybox::SetPosition(const CVector3d& position)
{
	m_pTransform->SetPosition(position);
}