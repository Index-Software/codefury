//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SMAAPASS_H
#define SMAAPASS_H

#pragma once

#include "renderer/Renderer.h"

class CSMAAPass
{
public:
	CSMAAPass();
	~CSMAAPass();

	void Init(IRenderer& renderer);
	void Shutdown();

	bool Prepare();
	void Render(TextureHandle hColorTexture);
private:
	bool CreateResources();
	bool CreateTargets(uint32 width, uint32 height);
	void DestroyTargets();
	void DestroyResources();
	void DrawTriangle(ShaderProgramHandle hProgram);

	CVertexLayout m_VertexLayout;
	IRenderer* m_pRenderer;
	ShaderProgramHandle m_hEdgeProgram;
	ShaderProgramHandle m_hWeightProgram;
	ShaderProgramHandle m_hBlendProgram;
	BufferHandle m_hVertexBuffer;
	BufferHandle m_hConstantBuffer;
	UniformBlockLayoutHandle m_hUniformLayout;
	TextureHandle m_hAreaTexture;
	TextureHandle m_hSearchTexture;
	RenderTargetHandle m_hEdgeTarget;
	RenderTargetHandle m_hWeightTarget;
	uint32 m_Width;
	uint32 m_Height;
	bool m_HasFailed;
};

#endif // SMAAPASS_H