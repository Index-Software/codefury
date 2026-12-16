//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef WORLDANCHOREDPASS_H
#define WORLDANCHOREDPASS_H

#pragma once

#include "renderer/RenderQueue.h"

class CWorldAnchoredPass : public IRenderPass
{
public:
	virtual void Render(
		RenderPassContext_t& context,
		CRenderQueueManager* pManager) CF_OVERRIDE;
};

#endif // WORLDANCHOREDPASS_H