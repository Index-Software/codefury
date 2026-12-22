//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef INSTANCEDDRAWLIST_H
#define INSTANCEDDRAWLIST_H

#pragma once

#include "renderer/Renderer.h"
#include "Matrix4.h"
#include "utils/UtlVector.h"

class CDrawCommand;
class CMaterial;
class CConstantBuffers;
class CMesh;
class CVector3d;

class CInstancedDrawList
{
public:
	void Add(
		const CDrawCommand& drawCommand,
		const CVector3d& renderOrigin,
		CMaterial* pMaterial);
	void Draw(
		IRenderer& renderer,
		CConstantBuffers& constantBuffers,
		const CMatrix4& transform,
		bool isAddPass);
private:
	struct InstancedDrawBatch_t
	{
		CMatrix4 m_Model;
		CUtlVector<DrawIndexedInstancesCommand_t> m_Commands;
		CMesh* m_pMesh;
		CMaterial* m_pMaterial;
		BufferHandle m_hInstanceBuffer;

		InstancedDrawBatch_t() :
			m_Model(1.0f),
			m_pMesh(nullptr),
			m_pMaterial(nullptr),
			m_hInstanceBuffer(0)
		{
		}
	};

	CUtlVector<InstancedDrawBatch_t> m_Batches;
};

#endif // INSTANCEDDRAWLIST_H