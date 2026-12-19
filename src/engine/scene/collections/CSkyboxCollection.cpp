//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/collections/CSkyboxCollection.h"
#include "renderer/material/Material.h"
#include "renderer/shader/Shader.h"
#include "renderer/texture/Texture.h"
#include "renderer/RenderQueue.h"

void CSkyboxCollection::Collect(SceneCollectionContext_t& context)
{
	if (context.m_pSkybox && context.m_pSkybox->GetMesh())
	{
		context.m_pSkybox->SetPosition(context.m_CameraPos);

		CMaterial* pSkyMaterial = context.m_pSkybox->GetMaterial();
		if (pSkyMaterial)
		{
			CTexture* pSkyTexture = pSkyMaterial->GetTexture().Get();
			if (!pSkyTexture && pSkyMaterial->GetShader())
			{
				pSkyTexture = pSkyMaterial->GetShader()->GetTexture(0).Get();
			}

			if (pSkyTexture)
			{
				context.m_RenderQueueManager.SetGlobalEnvironmentMap(pSkyTexture);
			}
		}

		CDrawCommand skybox(
			0,
			context.m_pSkybox->GetMesh(),
			context.m_pSkybox->GetTransform(),
			0.0f,
			-1);
		context.m_RenderQueueManager.AddCommand(RenderQueue_t::Background, skybox);
	}
}