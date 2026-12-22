//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CFRUSTUM_H
#define CFRUSTUM_H

#pragma once

#include "renderer/Renderer.h"
#include "mathsfury/Vector3d.h"

class CDrawCommand;
struct CMatrix4;

class CFrustum
{
public:
	CFrustum(
		IRenderer& renderer,
		const CMatrix4& viewProjection,
		const CVector3d& renderOrigin);

	bool IsVisible(const CDrawCommand& drawCommand) const;
private:
	Plane_t m_FrustumPlanes[6];
	CVector3d m_RenderOrigin;
	IRenderer* m_pRenderer;
	bool m_IsCullingEnabled;
};

#endif // CFRUSTUM_H