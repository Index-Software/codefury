//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "AmbientOcclusionPass.h"
#include "renderer/passes/RenderPass.h"
#include "renderer/DrawContext.h"
#include "ecs/components/Camera.h"
#include "config/ConfigVar.h"
#include "mathsfury/Vector4.h"
#include "../../shaders/ShaderBindings.h"
#include "dbg.h"
#include <math.h>

static CConfigVar s_rAmbientOcclusion(
	"r_ambientocclusion",
	true,
	ConfigVarArchive,
	"Screen space ambient occlusion");

struct AmbientOcclusionConstants_t
{
	CVector4 m_Projection;
	CVector4 m_TexelSize;
	CVector4 m_Params;
};

static const float32 s_Vertices[] = {
	-1.0f, -1.0f,
	3.0f, -1.0f,
	-1.0f, 3.0f
};

static const float32 s_RangeInRadii = 80.0f;
static const uint32 s_VertexStride = 2 * sizeof(float32);

static UniformBlockLayout_t GetAmbientOcclusionLayout()
{
	UniformBlockLayout_t layout;
	layout.m_UniformNames.AddToTail("g_AmbientOcclusionProjection");
	layout.m_UniformOffsets.AddToTail(0);
	layout.m_UniformSizes.AddToTail(sizeof(CVector4));
	layout.m_UniformNames.AddToTail("g_AmbientOcclusionTexelSize");
	layout.m_UniformOffsets.AddToTail(sizeof(CVector4));
	layout.m_UniformSizes.AddToTail(sizeof(CVector4));
	layout.m_UniformNames.AddToTail("g_AmbientOcclusionParams");
	layout.m_UniformOffsets.AddToTail(2 * sizeof(CVector4));
	layout.m_UniformSizes.AddToTail(sizeof(CVector4));
	layout.m_Binding = CF_BINDING_AMBIENT_OCCLUSION;
	layout.m_Size = sizeof(AmbientOcclusionConstants_t);

	return layout;
}

CAmbientOcclusionPass::CAmbientOcclusionPass() :
	m_pRenderer(CF_NULL),
	m_hOcclusionProgram(0),
	m_hBlurProgram(0),
	m_hVertexBuffer(0),
	m_hConstantBuffer(0),
	m_hUniformLayout(0),
	m_hDepthTarget(0),
	m_hOcclusionTarget(0),
	m_hBlurTarget(0),
	m_hDefaultTexture(0),
	m_Width(0),
	m_Height(0),
	m_IsActive(false),
	m_HasTargetFailed(false)
{
}

CAmbientOcclusionPass::~CAmbientOcclusionPass()
{
	Shutdown();
}

void CAmbientOcclusionPass::Init(IRenderer& renderer)
{
#ifndef PLATFORM_PS3
	m_pRenderer = &renderer;

	const uint8 white[4] = { 255, 255, 255, 255 };
	m_hDefaultTexture = renderer.CreateTexture2D(
		1,
		1,
		TextureFormat_t::RGBA8,
		white);

	m_hOcclusionProgram = renderer.CreateShaderProgram(
		"post/AmbientOcclusion");
	m_hBlurProgram = renderer.CreateShaderProgram(
		"post/AmbientOcclusionBlur");
	if (m_hOcclusionProgram == 0 || m_hBlurProgram == 0)
	{
		Warning(
			"[CAmbientOcclusionPass] Failed to create the shaders, "
			"ambient occlusion is off\n");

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
		sizeof(AmbientOcclusionConstants_t),
		BufferUsage_t::Dynamic);
	m_hUniformLayout = renderer.CreateUniformBlockLayout(
		GetAmbientOcclusionLayout());
#endif // !PLATFORM_PS3
}

void CAmbientOcclusionPass::Shutdown()
{
	if (!m_pRenderer)
	{
		return;
	}

	DestroyTargets();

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

	if (m_hBlurProgram != 0)
	{
		m_pRenderer->DestroyShaderProgram(m_hBlurProgram);
		m_hBlurProgram = 0;
	}

	if (m_hOcclusionProgram != 0)
	{
		m_pRenderer->DestroyShaderProgram(m_hOcclusionProgram);
		m_hOcclusionProgram = 0;
	}

	if (m_hDefaultTexture != 0)
	{
		m_pRenderer->DestroyTexture(m_hDefaultTexture);
		m_hDefaultTexture = 0;
	}

	m_IsActive = false;
	m_HasTargetFailed = false;
	m_pRenderer = CF_NULL;
}

bool CAmbientOcclusionPass::IsReady() const
{
	return m_hOcclusionProgram != 0 && m_hBlurProgram != 0 &&
		m_hVertexBuffer != 0 && m_hConstantBuffer != 0 &&
		m_hUniformLayout != 0;
}

void CAmbientOcclusionPass::Render(RenderPassContext_t& context)
{
	m_IsActive = false;

	const CCamera* pCamera = context.m_pCamera;
	const AmbientOcclusion_t& settings = *context.m_pAmbientOcclusion;
	if (!IsReady() || !pCamera || !s_rAmbientOcclusion.GetBool() ||
		settings.m_Intensity <= 0.0f || !Prepare())
	{
		return;
	}

	const float32 farPlane = CMaths::Clamp(
		settings.m_Radius * s_RangeInRadii,
		pCamera->GetNearPlane() * 2.0f,
		CMaths::Max(
			pCamera->GetFarPlane(),
			pCamera->GetNearPlane() * 2.0f));
	const CMatrix4 viewProjection = CMaths::Perspective(
		pCamera->GetFOV(),
		pCamera->GetAspect(),
		pCamera->GetNearPlane(),
		farPlane) * pCamera->GetViewMatrix();

	RenderPassContext_t depthContext = context;
	depthContext.m_LightSpaceMatrix = viewProjection;
	context.m_pDrawContext->UpdateGlobalBuffers(
		depthContext,
		*context.m_pLightContext,
		CF_NULL,
		false,
		-1);

	const Viewport_t viewport(
		0.0f,
		0.0f,
		float32(m_Width),
		float32(m_Height));
	const Rect_t scissor(0, 0, int32(m_Width), int32(m_Height));

	m_pRenderer->SetRenderTarget(m_hDepthTarget);
	m_pRenderer->SetViewport(viewport);
	m_pRenderer->SetScissor(scissor);
	m_pRenderer->Clear(
		ClearDepth | ClearColor,
		CColor(1.0f, 1.0f, 1.0f, 1.0f),
		1.0f,
		0);
	m_DrawList.Draw(
		depthContext,
		viewProjection,
		DepthDrawFilter_t::All);

	const float32 tanHalfFOV = tanf(
		pCamera->GetFOV() * 0.5f * CMaths::Deg2Rad);
	AmbientOcclusionConstants_t constants;
	constants.m_Projection = CVector4(
		tanHalfFOV * pCamera->GetAspect(),
		tanHalfFOV,
		pCamera->GetNearPlane(),
		farPlane);
	constants.m_TexelSize = CVector4(
		1.0f / float32(m_Width),
		1.0f / float32(m_Height),
		float32(m_Width),
		float32(m_Height));
	constants.m_Params = CVector4(
		settings.m_Intensity,
		settings.m_Radius,
		settings.m_DirectStrength,
		0.0f);
	m_pRenderer->UpdateBuffer(
		m_hConstantBuffer,
		&constants,
		sizeof(constants));

	DepthStencilState_t depthState;
	depthState.m_IsDepthTest = false;
	depthState.m_IsDepthWrite = false;
	m_pRenderer->SetDepthStencilState(depthState);

	BlendState_t blendState;
	blendState.m_IsEnabled = false;
	blendState.m_IsAdditive = false;
	m_pRenderer->SetBlendState(blendState);
	m_pRenderer->SetCullMode(CullMode_t::None);

	DrawFullscreen(
		m_hOcclusionProgram,
		m_hOcclusionTarget,
		m_pRenderer->GetRenderTargetDepthTexture(m_hDepthTarget));
	DrawFullscreen(
		m_hBlurProgram,
		m_hBlurTarget,
		m_pRenderer->GetRenderTargetColorTexture(m_hOcclusionTarget));

	depthState.m_IsDepthTest = true;
	depthState.m_IsDepthWrite = true;
	m_pRenderer->SetDepthStencilState(depthState);
	m_pRenderer->SetCullMode(CullMode_t::Back);

	m_IsActive = true;
}

void CAmbientOcclusionPass::Bind() const
{
	if (!m_pRenderer || m_hDefaultTexture == 0)
	{
		return;
	}

	m_pRenderer->SetTexture(
		m_IsActive
			? m_pRenderer->GetRenderTargetColorTexture(m_hBlurTarget)
			: m_hDefaultTexture,
		CF_BINDING_AMBIENT_OCCLUSION,
		ShaderStageFragment,
		TextureWrapMode_t::ClampToEdge);
}

bool CAmbientOcclusionPass::Prepare()
{
	uint32 width;
	uint32 height;
	m_pRenderer->GetFramebufferSize(width, height);
	width = (width + 1) / 2;
	height = (height + 1) / 2;
	if (width == 0 || height == 0)
	{
		return false;
	}

	if (width == m_Width && height == m_Height)
	{
		return !m_HasTargetFailed;
	}

	DestroyTargets();
	m_Width = width;
	m_Height = height;
	m_hDepthTarget = m_pRenderer->CreateRenderTarget(
		width,
		height,
		TextureFormat_t::RGBA8,
		TextureFormat_t::Depth24Stencil8);
	m_hOcclusionTarget = m_pRenderer->CreateRenderTarget(
		width,
		height,
		TextureFormat_t::RGBA8,
		TextureFormat_t::RGBA8);
	m_hBlurTarget = m_pRenderer->CreateRenderTarget(
		width,
		height,
		TextureFormat_t::RGBA8,
		TextureFormat_t::RGBA8);
	m_HasTargetFailed = m_hDepthTarget == 0 || m_hOcclusionTarget == 0 ||
		m_hBlurTarget == 0;
	if (m_HasTargetFailed)
	{
		Warning(
			"[CAmbientOcclusionPass] Failed to create the targets, "
			"ambient occlusion is off\n");
	}

	return !m_HasTargetFailed;
}

void CAmbientOcclusionPass::DestroyTargets()
{
	if (m_hBlurTarget != 0)
	{
		m_pRenderer->DestroyRenderTarget(m_hBlurTarget);
		m_hBlurTarget = 0;
	}

	if (m_hOcclusionTarget != 0)
	{
		m_pRenderer->DestroyRenderTarget(m_hOcclusionTarget);
		m_hOcclusionTarget = 0;
	}

	if (m_hDepthTarget != 0)
	{
		m_pRenderer->DestroyRenderTarget(m_hDepthTarget);
		m_hDepthTarget = 0;
	}

	m_Width = 0;
	m_Height = 0;
}

void CAmbientOcclusionPass::DrawFullscreen(
	ShaderProgramHandle hProgram,
	RenderTargetHandle hRenderTarget,
	TextureHandle hTexture)
{
	m_pRenderer->SetRenderTarget(hRenderTarget);
	m_pRenderer->SetViewport(
		Viewport_t(0.0f, 0.0f, float32(m_Width), float32(m_Height)));
	m_pRenderer->SetScissor(
		Rect_t(0, 0, int32(m_Width), int32(m_Height)));
	m_pRenderer->SetShaderProgram(hProgram);
	m_pRenderer->SetConstantBuffer(
		m_hConstantBuffer,
		m_hUniformLayout,
		CF_BINDING_AMBIENT_OCCLUSION,
		ShaderStageFragment);
	m_pRenderer->SetTexture(
		hTexture,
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
}