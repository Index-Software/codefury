//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef FORWARDADDPASS_H
#define FORWARDADDPASS_H

#pragma once

#include "renderer/passes/RenderPass.h"

class CDrawCommand;

class CForwardAddPass : public IRenderPass
{
public:
	virtual void Render(RenderPassContext_t& context) override;
private:
	CUtlVector<const CDrawCommand*> m_VisibleDrawCommands;
};

#endif // FORWARDADDPASS_H