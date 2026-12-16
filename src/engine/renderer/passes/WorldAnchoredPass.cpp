//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "WorldAnchoredPass.h"
#include "renderer/ui/widgets/UIManager.h"
#include "debug/Profiler.h"

void CWorldAnchoredPass::Render(
	RenderPassContext_t& context,
	CRenderQueueManager* pManager)
{
	CUIManager* pUIManager = CWrenBindSingleton<CUIManager>::s_pInstance;
	if (!pUIManager)
	{
		return;
	}

	if (context.m_pRenderer)
	{
		context.m_pRenderer->SetRenderTarget(0);
	}

	{
		PROFILE_SCOPE("World Anchored UI");

		pUIManager->DrawWorldAnchored();
	}
}