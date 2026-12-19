//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef POINTLIGHTSHADOWPASS_H
#define POINTLIGHTSHADOWPASS_H

#pragma once

#include "renderer/RenderQueue.h"
#include "renderer/ShadowCache.h"

class CPointLightShadowPass : public IRenderPass
{
public:
	CPointLightShadowPass();

	virtual void Render(
		RenderPassContext_t& context,
		CRenderQueueManager* pManager) CF_OVERRIDE;
private:
	CShadowCache m_ShadowCache;
	int32 m_RedrawFrames;
};

#endif // POINTLIGHTSHADOWPASS_H