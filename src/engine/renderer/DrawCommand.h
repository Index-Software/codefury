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

#include "renderer/Renderer.h"
#include "renderer/Renderable.h"

class CConstantBuffers;
class CMaterial;
class CVector3d;
struct CMatrix4;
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
	uint32 m_hEntity;
	int32 m_SubMeshIndex;
	int32 m_ChunkIndex;

	CDrawCommand() :
		m_pMesh(CF_NULL),
		m_pTransform(CF_NULL),
		m_pRenderable(CF_NULL),
		m_pScatter(CF_NULL),
		m_SortKey(0.0f),
		m_hEntity(0),
		m_SubMeshIndex(-1),
		m_ChunkIndex(-1)
	{
	}

	CDrawCommand(
		uint32 hID,
		const IRenderable* pRenderable,
		float32 key = 0.0f) :
		m_pMesh(CF_NULL),
		m_pTransform(CF_NULL),
		m_pRenderable(pRenderable),
		m_pScatter(CF_NULL),
		m_SortKey(key),
		m_hEntity(hID),
		m_SubMeshIndex(-1),
		m_ChunkIndex(-1)
	{
	}

	CDrawCommand(
		uint32 hID,
		CMesh* pMesh,
		CTransform* pTransform,
		float32 key = 0.0f,
		int32 subIdx = -1) :
		m_pMesh(pMesh),
		m_pTransform(pTransform),
		m_pRenderable(CF_NULL),
		m_pScatter(CF_NULL),
		m_SortKey(key),
		m_hEntity(hID),
		m_SubMeshIndex(subIdx),
		m_ChunkIndex(-1)
	{
	}

	CMaterial* GetMaterial(IRenderer& renderer) const;
};

#endif // DRAWCOMMAND_H