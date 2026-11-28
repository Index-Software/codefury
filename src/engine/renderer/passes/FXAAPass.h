//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef FXAAPASS_H
#define FXAAPASS_H

#pragma once

#include "renderer/Renderer.h"

class CFXAAPass
{
public:
	CFXAAPass();
	~CFXAAPass();

	void Init(IRenderer& renderer);
	void Shutdown();

	bool IsReady() const;
	void Render(TextureHandle hColorTexture);
private:
	CVertexLayout m_VertexLayout;
	IRenderer* m_pRenderer;
	ShaderProgramHandle m_hProgram;
	BufferHandle m_hVertexBuffer;
	BufferHandle m_hConstantBuffer;
	UniformBlockLayoutHandle m_hUniformLayout;
};

#endif // FXAAPASS_H