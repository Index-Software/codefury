//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef DEPTHDRAWLIST_H
#define DEPTHDRAWLIST_H

#pragma once

#include "renderer/RendererTypes.h"
#include "Matrix4.h"
#include "utils/UtlVector.h"

class CDrawCommand;
class CMaterial;
class CMesh;
class CScatter;
class CVector3d;
struct RenderPassContext_t;

struct DepthDrawFilter_t
{
	enum Enum
	{
		All,
		ShadowCasters
	};
};

struct DepthDrawBatch_t
{
	CMatrix4 m_Model;
	CUtlVector<DrawIndexedInstancesCommand_t> m_Commands;
	CScatter* m_pScatter;
	CMesh* m_pMesh;
	CMaterial* m_pSourceMaterial;

	DepthDrawBatch_t() :
		m_Model(1.0f),
		m_pScatter(nullptr),
		m_pMesh(nullptr),
		m_pSourceMaterial(nullptr)
	{
	}
};

class CDepthDrawList
{
public:
	void Draw(
		RenderPassContext_t& context,
		const CMatrix4& viewProjection,
		DepthDrawFilter_t::Enum filter);
private:
	void AddToBatch(
		const CDrawCommand& drawCommand,
		const CVector3d& renderOrigin,
		CMaterial* pSourceMaterial);
	void FlushBatches(
		RenderPassContext_t& context,
		const CMatrix4& viewProjection);

	CUtlVector<DepthDrawBatch_t> m_Batches;
};

#endif // DEPTHDRAWLIST_H