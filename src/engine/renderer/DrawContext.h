//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef DRAWCONTEXT_H
#define DRAWCONTEXT_H

#pragma once

#include "renderer/ConstantBuffers.h"
#include "renderer/InstancedDrawList.h"
#include "Matrix4.h"
#include "utils/UtlVector.h"

class IRenderer;
class CCamera;
class CDrawCommand;
class CMaterial;
class CVector3d;
struct Light_t;
struct LightContext_t;
struct RenderPassContext_t;

class CDrawContext
{
public:
	void Init(IRenderer& renderer);
	void UpdateCamera(IRenderer& renderer, const CCamera* pCamera);
	void UpdateGlobalBuffers(
		const RenderPassContext_t& context,
		const LightContext_t& lights,
		const Light_t* pDirLight,
		bool isAddPass,
		int32 currentLightIndex);
	void SetDepthStencilForQueue(
		IRenderer& renderer,
		int32 queueID,
		bool overrideDepthWrite = false) const;
	void DrawCommand(
		const CDrawCommand& drawCommand,
		IRenderer& renderer,
		const CMatrix4& transform,
		const CVector3d& renderOrigin,
		CMaterial* pMaterial = nullptr,
		bool isAddPass = false);
	void DrawInstances(
		const CUtlVector<DrawIndexedInstancesCommand_t>& commands,
		const CMesh& mesh,
		BufferHandle hInstanceBuffer,
		IRenderer& renderer,
		const CMatrix4& transform,
		const CMatrix4& model,
		CMaterial* pMaterial);
	void DrawCommands(
		const CUtlVector<const CDrawCommand*>& commands,
		IRenderer& renderer,
		const CMatrix4& transform,
		const CVector3d& renderOrigin,
		bool isAddPass,
		bool allowInstanceBatching);
private:
	CConstantBuffers m_ConstantBuffers;
	CInstancedDrawList m_InstancedDrawList;
};

#endif // DRAWCONTEXT_H