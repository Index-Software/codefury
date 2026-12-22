//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef DRAWCOMMAND_H
#define DRAWCOMMAND_H

#pragma once

#include "renderer/Renderable.h"

class IRenderer;
class CConstantBuffers;
class CMaterial;
class CVector3;
class CVector3d;
struct CMatrix4;
struct DrawIndexedInstancesCommand_t;
class CMesh;
class CScatter;
class CTransform;

class CDrawCommand
{
public:
	CMesh* m_pMesh;
	CTransform* m_pTransform;
	const IRenderable* m_pRenderable;
	CScatter* m_pScatter;
	float32 m_SortKey;
	int32 m_SubMeshIndex;
	int32 m_ChunkIndex;

	CDrawCommand() :
		m_pMesh(nullptr),
		m_pTransform(nullptr),
		m_pRenderable(nullptr),
		m_pScatter(nullptr),
		m_SortKey(0.0f),
		m_SubMeshIndex(-1),
		m_ChunkIndex(-1)
	{
	}

	CDrawCommand(
		const IRenderable* pRenderable,
		float32 key = 0.0f) :
		m_pMesh(nullptr),
		m_pTransform(nullptr),
		m_pRenderable(pRenderable),
		m_pScatter(nullptr),
		m_SortKey(key),
		m_SubMeshIndex(-1),
		m_ChunkIndex(-1)
	{
	}

	CDrawCommand(
		CMesh* pMesh,
		CTransform* pTransform,
		float32 key = 0.0f,
		int32 subIdx = -1) :
		m_pMesh(pMesh),
		m_pTransform(pTransform),
		m_pRenderable(nullptr),
		m_pScatter(nullptr),
		m_SortKey(key),
		m_SubMeshIndex(subIdx),
		m_ChunkIndex(-1)
	{
	}

	bool IsInstanced() const
	{
		return m_pScatter != nullptr;
	}

	CMaterial* GetMaterial(IRenderer& renderer) const;
	CMatrix4 GetModelMatrix(const CVector3d& renderOrigin) const;
	bool GetBounds(
		const CVector3d& renderOrigin,
		CMatrix4& outBoundsModel,
		CVector3& outCenter,
		CVector3& outExtent) const;
};

bool BuildIndexedInstancesCommand(
	const CDrawCommand& drawCommand,
	DrawIndexedInstancesCommand_t& outCommand);

#endif // DRAWCOMMAND_H