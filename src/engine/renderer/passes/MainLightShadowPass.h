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
#include "renderer/DepthDrawList.h"

class CMainLightShadowPass : public IRenderPass
{
public:
	virtual void Render(RenderPassContext_t& context) override;
private:
	CDepthDrawList m_CasterDrawList;
};

#endif // MAINLIGHTSHADOWPASS_H