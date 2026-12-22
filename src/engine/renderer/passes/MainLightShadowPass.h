//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MAINLIGHTSHADOWPASS_H
#define MAINLIGHTSHADOWPASS_H

#pragma once

#include "renderer/passes/RenderPass.h"
#include "renderer/RendererTypes.h"

class CMaterial;
class CMesh;
class CScatter;

struct ShadowCasterBatch_t
{
	CMatrix4 m_Model;
	CUtlVector<DrawIndexedInstancesCommand_t> m_Commands;
	CScatter* m_pScatter;
	CMesh* m_pMesh;
	CMaterial* m_pSourceMaterial;

	ShadowCasterBatch_t() :
		m_Model(1.0f),
		m_pScatter(nullptr),
		m_pMesh(nullptr),
		m_pSourceMaterial(nullptr)
	{
	}
};

class CMainLightShadowPass : public IRenderPass
{
public:
	virtual void Render(RenderPassContext_t& context) override;
private:
	CUtlVector<ShadowCasterBatch_t> m_CasterBatches;
};

#endif // MAINLIGHTSHADOWPASS_H