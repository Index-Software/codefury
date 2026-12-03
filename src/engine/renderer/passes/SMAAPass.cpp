//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/passes/SMAAPass.h"
#include "mathsfury/Vector4.h"
#include "utils/UtlVector.h"
#include "../../shaders/ShaderBindings.h"
#include "../../shaders/smaa/AreaTex.h"
#include "../../shaders/smaa/SearchTex.h"
#include "dbg.h"

static const float32 s_Vertices[] = {
	-1.0f, -1.0f,
	3.0f, -1.0f,
	-1.0f, 3.0f
};

static const uint32 s_VertexStride = 2 * sizeof(float32);

static UniformBlockLayout_t GetSMAALayout()
{
	UniformBlockLayout_t layout;
	layout.m_UniformNames.AddToTail("g_SMAAMetrics");
	layout.m_UniformOffsets.AddToTail(0);
	layout.m_UniformSizes.AddToTail(sizeof(CVector4));
	layout.m_Binding = CF_BINDING_SMAA;
	layout.m_Size = sizeof(CVector4);

	return layout;
}

static TextureHandle CreateLookupTexture(
	IRenderer& renderer,
	const uint8* pSource,
	uint32 width,
	uint32 height,
	uint32 channelCount)
{
	CUtlVector<uint8> pixels;
	pixels.SetCount(int32(width * height * 4));
	for (uint32 i = 0; i < width * height; ++i)
	{
		pixels[i * 4] = pSource[i * channelCount];
		pixels[i * 4 + 1] =
			channelCount > 1 ? pSource[i * channelCount + 1] : 0;
		pixels[i * 4 + 2] = 0;
		pixels[i * 4 + 3] = 255;
	}

	return renderer.CreateTexture2D(
		width,
		height,
		TextureFormat_t::RGBA8,
		pixels.Base());
}

CSMAAPass::CSMAAPass() :
	m_pRenderer(CF_NULL),
	m_hEdgeProgram(0),
	m_hWeightProgram(0),
	m_hBlendProgram(0),
	m_hVertexBuffer(0),
	m_hConstantBuffer(0),
	m_hUniformLayout(0),
	m_hAreaTexture(0),
	m_hSearchTexture(0),
	m_hEdgeTarget(0),
	m_hWeightTarget(0),
	m_Width(0),
	m_Height(0),
	m_HasFailed(false)
{
}

CSMAAPass::~CSMAAPass()
{
	Shutdown();
}

void CSMAAPass::Init(IRenderer& renderer)
{
	m_pRenderer = &renderer;
}

void CSMAAPass::Shutdown()
{
	if (!m_pRenderer)
	{
		return;
	}

	DestroyTargets();
	DestroyResources();
	m_HasFailed = false;
	m_pRenderer = CF_NULL;
}

bool CSMAAPass::Prepare()
{
	if (!m_pRenderer || m_HasFailed)
	{
		return false;
	}

	uint32 width;
	uint32 height;
	m_pRenderer->GetFramebufferSize(width, height);
	if (width == 0 || height == 0)
	{
		return false;
	}

	if (m_hEdgeProgram == 0 && !CreateResources())
	{
		Warning("[CSMAAPass] Failed to create the resources, using FXAA\n");
		DestroyResources();
		m_HasFailed = true;

		return false;
	}

	if ((width != m_Width || height != m_Height)
		&& !CreateTargets(width, height))
	{
		Warning("[CSMAAPass] Failed to create the targets, using FXAA\n");
		DestroyTargets();
		m_HasFailed = true;

		return false;
	}

	return true;
}

void CSMAAPass::Render(TextureHandle hColorTexture)
{
	const CVector4 metrics(
		1.0f / float32(m_Width),
		1.0f / float32(m_Height),
		float32(m_Width),
		float32(m_Height));
	m_pRenderer->UpdateBuffer(m_hConstantBuffer, &metrics, sizeof(metrics));

	DepthStencilState_t depthState;
	depthState.m_IsDepthTest = false;
	depthState.m_IsDepthWrite = false;
	m_pRenderer->SetDepthStencilState(depthState);

	BlendState_t blendState;
	blendState.m_IsEnabled = false;
	blendState.m_IsAdditive = false;
	m_pRenderer->SetBlendState(blendState);
	m_pRenderer->SetCullMode(CullMode_t::None);

	const CColor clearColor(0.0f, 0.0f, 0.0f, 0.0f);

	m_pRenderer->SetRenderTarget(m_hEdgeTarget);
	m_pRenderer->Clear(ClearColor, clearColor, 1.0f, 0);
	m_pRenderer->SetTexture(
		hColorTexture,
		0,
		ShaderStageFragment,
		TextureWrapMode_t::ClampToEdge);
	DrawTriangle(m_hEdgeProgram);

	m_pRenderer->SetRenderTarget(m_hWeightTarget);
	m_pRenderer->Clear(ClearColor, clearColor, 1.0f, 0);
	m_pRenderer->SetTexture(
		m_pRenderer->GetRenderTargetColorTexture(m_hEdgeTarget),
		0,
		ShaderStageFragment,
		TextureWrapMode_t::ClampToEdge);
	m_pRenderer->SetTexture(
		m_hAreaTexture,
		1,
		ShaderStageFragment,
		TextureWrapMode_t::ClampToEdge);
	m_pRenderer->SetTexture(
		m_hSearchTexture,
		2,
		ShaderStageFragment,
		TextureWrapMode_t::ClampToEdge);
	DrawTriangle(m_hWeightProgram);

	m_pRenderer->SetRenderTarget(0);
	m_pRenderer->SetTexture(
		hColorTexture,
		0,
		ShaderStageFragment,
		TextureWrapMode_t::ClampToEdge);
	m_pRenderer->SetTexture(
		m_pRenderer->GetRenderTargetColorTexture(m_hWeightTarget),
		1,
		ShaderStageFragment,
		TextureWrapMode_t::ClampToEdge);
	DrawTriangle(m_hBlendProgram);

	depthState.m_IsDepthTest = true;
	depthState.m_IsDepthWrite = true;
	m_pRenderer->SetDepthStencilState(depthState);
	m_pRenderer->SetCullMode(CullMode_t::Back);
}

bool CSMAAPass::CreateResources()
{
	m_hEdgeProgram = m_pRenderer->CreateShaderProgram("post/SMAAEdge");
	m_hWeightProgram = m_pRenderer->CreateShaderProgram("post/SMAAWeights");
	m_hBlendProgram = m_pRenderer->CreateShaderProgram("post/SMAABlend");
	if (m_hEdgeProgram == 0 || m_hWeightProgram == 0 || m_hBlendProgram == 0)
	{
		return false;
	}

	m_VertexLayout = CVertexLayout();
	m_VertexLayout.AddAttribute(
		"position",
		uint32(VertexFormat_t::Float2),
		0,
		VertexSemantic_t::Position);
	m_VertexLayout.SetStride(s_VertexStride);

	m_hVertexBuffer = m_pRenderer->CreateVertexBuffer(
		s_Vertices,
		sizeof(s_Vertices),
		BufferUsage_t::Static);
	m_hConstantBuffer = m_pRenderer->CreateConstantBuffer(
		sizeof(CVector4),
		BufferUsage_t::Dynamic);
	m_hUniformLayout = m_pRenderer->CreateUniformBlockLayout(GetSMAALayout());
	m_hAreaTexture = CreateLookupTexture(
		*m_pRenderer,
		areaTexBytes,
		AREATEX_WIDTH,
		AREATEX_HEIGHT,
		2);
	m_hSearchTexture = CreateLookupTexture(
		*m_pRenderer,
		searchTexBytes,
		SEARCHTEX_WIDTH,
		SEARCHTEX_HEIGHT,
		1);

	return m_hVertexBuffer != 0 && m_hConstantBuffer != 0
		&& m_hUniformLayout != 0 && m_hAreaTexture != 0
		&& m_hSearchTexture != 0;
}

bool CSMAAPass::CreateTargets(uint32 width, uint32 height)
{
	DestroyTargets();

	// A non-depth format as the depth format creates no depth buffer
	m_hEdgeTarget = m_pRenderer->CreateRenderTarget(
		width,
		height,
		TextureFormat_t::RGBA8,
		TextureFormat_t::RGBA8);
	m_hWeightTarget = m_pRenderer->CreateRenderTarget(
		width,
		height,
		TextureFormat_t::RGBA8,
		TextureFormat_t::RGBA8);
	if (m_hEdgeTarget == 0 || m_hWeightTarget == 0)
	{
		return false;
	}

	m_Width = width;
	m_Height = height;

	return true;
}

void CSMAAPass::DestroyTargets()
{
	if (m_hWeightTarget != 0)
	{
		m_pRenderer->DestroyRenderTarget(m_hWeightTarget);
		m_hWeightTarget = 0;
	}

	if (m_hEdgeTarget != 0)
	{
		m_pRenderer->DestroyRenderTarget(m_hEdgeTarget);
		m_hEdgeTarget = 0;
	}

	m_Width = 0;
	m_Height = 0;
}

void CSMAAPass::DestroyResources()
{
	if (m_hSearchTexture != 0)
	{
		m_pRenderer->DestroyTexture(m_hSearchTexture);
		m_hSearchTexture = 0;
	}

	if (m_hAreaTexture != 0)
	{
		m_pRenderer->DestroyTexture(m_hAreaTexture);
		m_hAreaTexture = 0;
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

	if (m_hBlendProgram != 0)
	{
		m_pRenderer->DestroyShaderProgram(m_hBlendProgram);
		m_hBlendProgram = 0;
	}

	if (m_hWeightProgram != 0)
	{
		m_pRenderer->DestroyShaderProgram(m_hWeightProgram);
		m_hWeightProgram = 0;
	}

	if (m_hEdgeProgram != 0)
	{
		m_pRenderer->DestroyShaderProgram(m_hEdgeProgram);
		m_hEdgeProgram = 0;
	}
}

void CSMAAPass::DrawTriangle(ShaderProgramHandle hProgram)
{
	m_pRenderer->SetShaderProgram(hProgram);
	m_pRenderer->SetConstantBuffer(
		m_hConstantBuffer,
		m_hUniformLayout,
		CF_BINDING_SMAA,
		ShaderStageAll);
	m_pRenderer->SetVertexBuffer(
		m_hVertexBuffer,
		0,
		s_VertexStride,
		0,
		&m_VertexLayout);
	m_pRenderer->Draw(3);
}