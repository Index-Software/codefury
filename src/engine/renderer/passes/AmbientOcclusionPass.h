//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef AMBIENTOCCLUSIONPASS_H
#define AMBIENTOCCLUSIONPASS_H

#pragma once

#include "renderer/Renderer.h"
#include "renderer/DepthDrawList.h"

struct RenderPassContext_t;

class CAmbientOcclusionPass
{
public:
	CAmbientOcclusionPass();
	~CAmbientOcclusionPass();

	void Init(IRenderer& renderer);
	void Shutdown();

	bool IsReady() const;
	void Render(RenderPassContext_t& context);
	void Bind() const;
private:
	bool Prepare();
	void DestroyTargets();
	void DrawFullscreen(
		ShaderProgramHandle hProgram,
		RenderTargetHandle hRenderTarget,
		TextureHandle hTexture);

	CDepthDrawList m_DrawList;
	CVertexLayout m_VertexLayout;
	IRenderer* m_pRenderer;
	ShaderProgramHandle m_hOcclusionProgram;
	ShaderProgramHandle m_hBlurProgram;
	BufferHandle m_hVertexBuffer;
	BufferHandle m_hConstantBuffer;
	UniformBlockLayoutHandle m_hUniformLayout;
	RenderTargetHandle m_hDepthTarget;
	RenderTargetHandle m_hOcclusionTarget;
	RenderTargetHandle m_hBlurTarget;
	TextureHandle m_hDefaultTexture;
	uint32 m_Width;
	uint32 m_Height;
	bool m_IsActive;
	bool m_HasTargetFailed;
};

#endif // AMBIENTOCCLUSIONPASS_H