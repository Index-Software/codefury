//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/passes/FXAAPass.h"
#include "mathsfury/Vector4.h"
#include "../../shaders/ShaderBindings.h"
#include "dbg.h"

static const float32 s_Vertices[] = {
	-1.0f, -1.0f,
	3.0f, -1.0f,
	-1.0f, 3.0f
};

static const uint32 s_VertexStride = 2 * sizeof(float32);

static UniformBlockLayout_t GetFXAALayout()
{
	UniformBlockLayout_t layout;
	layout.m_UniformNames.AddToTail("g_FXAATexelSize");
	layout.m_UniformOffsets.AddToTail(0);
	layout.m_UniformSizes.AddToTail(sizeof(CVector4));
	layout.m_Binding = CF_BINDING_FXAA;
	layout.m_Size = sizeof(CVector4);

	return layout;
}

CFXAAPass::CFXAAPass() :
	m_pRenderer(CF_NULL),
	m_hProgram(0),
	m_hVertexBuffer(0),
	m_hConstantBuffer(0),
	m_hUniformLayout(0)
{
}

CFXAAPass::~CFXAAPass()
{
	Shutdown();
}

void CFXAAPass::Init(IRenderer& renderer)
{
	m_pRenderer = &renderer;

	m_hProgram = renderer.CreateShaderProgram("post/FXAA");
	if (m_hProgram == 0)
	{
		Warning("[CFXAAPass] Failed to create the shader, FXAA is off\n");

		return;
	}

	m_VertexLayout.AddAttribute(
		"position",
		uint32(VertexFormat_t::Float2),
		0,
		VertexSemantic_t::Position);
	m_VertexLayout.SetStride(s_VertexStride);

	m_hVertexBuffer = renderer.CreateVertexBuffer(
		s_Vertices,
		sizeof(s_Vertices),
		BufferUsage_t::Static);
	m_hConstantBuffer = renderer.CreateConstantBuffer(
		sizeof(CVector4),
		BufferUsage_t::Dynamic);
	m_hUniformLayout = renderer.CreateUniformBlockLayout(GetFXAALayout());
	if (m_hVertexBuffer == 0 || m_hConstantBuffer == 0 || m_hUniformLayout == 0)
	{
		Warning("[CFXAAPass] Failed to create the resources, FXAA is off\n");

		Shutdown();
	}
}

void CFXAAPass::Shutdown()
{
	if (!m_pRenderer)
	{
		return;
	}

	if (m_hUniformLayout != 0)
	{
		m_pRenderer->DestroyUniformBlockLayout(m_hUniformLayout);
		m_hUniformLayout = 0;
	}

	if (m_hConstantBuffer != 0)
	{
		m_pRenderer->DestroyBuffer(m_hConstantBuffer);
		m_hConstantBuffer = 0;
	}

	if (m_hVertexBuffer != 0)
	{
		m_pRenderer->DestroyBuffer(m_hVertexBuffer);
		m_hVertexBuffer = 0;
	}

	if (m_hProgram != 0)
	{
		m_pRenderer->DestroyShaderProgram(m_hProgram);
		m_hProgram = 0;
	}

	m_pRenderer = CF_NULL;
}

bool CFXAAPass::IsReady() const
{
	return m_hProgram != 0;
}

void CFXAAPass::Render(TextureHandle hColorTexture)
{
	uint32 width;
	uint32 height;
	m_pRenderer->GetFramebufferSize(width, height);

	const CVector4 texelSize(
		1.0f / float32(width),
		1.0f / float32(height),
		0.0f,
		0.0f);
	m_pRenderer->UpdateBuffer(m_hConstantBuffer, &texelSize, sizeof(texelSize));

	DepthStencilState_t depthState;
	depthState.m_IsDepthTest = false;
	depthState.m_IsDepthWrite = false;
	m_pRenderer->SetDepthStencilState(depthState);

	BlendState_t blendState;
	blendState.m_IsEnabled = false;
	blendState.m_IsAdditive = false;
	m_pRenderer->SetBlendState(blendState);
	m_pRenderer->SetCullMode(CullMode_t::None);

	m_pRenderer->SetShaderProgram(m_hProgram);
	m_pRenderer->SetConstantBuffer(
		m_hConstantBuffer,
		m_hUniformLayout,
		CF_BINDING_FXAA,
		ShaderStageFragment);
	m_pRenderer->SetTexture(
		hColorTexture,
		0,
		ShaderStageFragment,
		TextureWrapMode_t::ClampToEdge);
	m_pRenderer->SetVertexBuffer(
		m_hVertexBuffer,
		0,
		s_VertexStride,
		0,
		&m_VertexLayout);
	m_pRenderer->Draw(3);

	depthState.m_IsDepthTest = true;
	depthState.m_IsDepthWrite = true;
	m_pRenderer->SetDepthStencilState(depthState);
	m_pRenderer->SetCullMode(CullMode_t::Back);
}