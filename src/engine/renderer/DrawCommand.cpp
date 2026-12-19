//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "renderer/DrawCommand.h"
#include "ecs/components/Mesh.h"
#include "renderer/material/Material.h"

CMaterial* CDrawCommand::GetMaterial(IRenderer& renderer) const
{
	if (m_pRenderable)
	{
		CMaterial* pMaterial = m_pRenderable->GetMaterial();

		return pMaterial ? pMaterial : GetDefaultMaterial(&renderer);
	}

	return m_pMesh->GetMaterialForSubMesh(
		m_SubMeshIndex,
		renderer);
}