//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef RENDERABLE_H
#define RENDERABLE_H

#pragma once

#include "platform.h"
#include "mathsfury/Matrix4.h"
#include "mathsfury/Vector3.h"
#include "mathsfury/Vector3d.h"

class CMaterial;
class IRenderer;

class IRenderable
{
public:
	virtual ~IRenderable()
	{
	}

	virtual CMatrix4 GetRelativeModelMatrix(const CVector3d& origin) const = 0;
	virtual void GetLocalBounds(
		CVector3& outCenter,
		CVector3& outExtent) const = 0;
	virtual CMaterial* GetMaterial() const = 0;
	virtual bool IsShadowCaster() const = 0;
	virtual bool IsPointShadowCaster() const = 0;
	virtual void Draw(IRenderer& renderer) const = 0;
};

#endif // RENDERABLE_H