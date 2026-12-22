//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef FORWARDBASEPASS_H
#define FORWARDBASEPASS_H

#pragma once

#include "renderer/passes/RenderPass.h"

class CDrawCommand;

class CForwardBasePass : public IRenderPass
{
public:
	virtual void Render(RenderPassContext_t& context) override;
private:
	CUtlVector<const CDrawCommand*> m_OpaqueCommands;
	CUtlVector<const CDrawCommand*> m_TransparentCommands;
};

#endif // FORWARDBASEPASS_H