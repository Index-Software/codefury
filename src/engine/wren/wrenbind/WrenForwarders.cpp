//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

extern "C" {
#include "wren.h"
}
#include "Handle.h"
#include "WrenBind.h"
#include "wren/wrenbind/WrenBindArg.h"
#include "ecs/EntityRegistry.h"
#include "ecs/components/Camera.h"
#include "ecs/components/Transform.h"
#include "renderer/Renderer.h"
#include "renderer/RenderQueue.h"
#include "scene/Scene.h"
#include "renderer/material/Material.h"
#include "terrain/CTerrain.h"
#include "Maths.h"
#include "wren/wrenbind/generated/WrenBindGenerated.h"

void WrenFwd_CEntityRegistry_AddComponent(WrenVM* pVM)
{
	uint32 id = static_cast<uint32>(wrenGetSlotDouble(pVM, 1));
	if (wrenGetSlotType(pVM, 2) == WREN_TYPE_FOREIGN)
	{
		void* pForeignSlot = wrenGetSlotForeign(pVM, 2);
		Handle_t* pComponentHandle = static_cast<Handle_t*>(pForeignSlot);
		CEntityComponent* pComponent = static_cast<CEntityComponent*>(
			HandleToPtr(*pComponentHandle));
		CWrenBindSingleton<CEntityRegistry>::s_pInstance->AddComponent(
			id,
			pComponent);
	}
	else
	{
		CWrenBindSingleton<CEntityRegistry>::s_pInstance->AddComponent(
			id,
			static_cast<CEntityComponent*>(HandleToPtr(
				static_cast<Handle_t>(wrenGetSlotDouble(pVM, 2)))));
	}
}

void WrenFwd_CEntityRegistry_CreateEntity2(WrenVM* pVM)
{
	wrenSetSlotDouble(
		pVM,
		0,
		static_cast<double>(
			CWrenBindSingleton<CEntityRegistry>::s_pInstance->CreateEntity(
				wrenGetSlotString(pVM, 1),
				CWrenBindArg<CVector3d>::Get(pVM, 2)).GetID()));
}

void WrenFwd_CEntityRegistry_CreateEntity3(WrenVM* pVM)
{
	wrenSetSlotDouble(
		pVM,
		0,
		static_cast<double>(
			CWrenBindSingleton<CEntityRegistry>::s_pInstance->CreateEntity(
				wrenGetSlotString(pVM, 1),
				CWrenBindArg<CVector3d>::Get(pVM, 2),
				CWrenBindArg<CVector3>::Get(pVM, 3)).GetID()));
}

void WrenFwd_CScene_CreateEntity2(WrenVM* pVM)
{
	wrenSetSlotDouble(
		pVM,
		0,
		static_cast<double>(
			CWrenBindSingleton<CScene>::s_pInstance->CreateEntity(
				wrenGetSlotString(pVM, 1),
				CWrenBindArg<CVector3d>::Get(pVM, 2)).GetID()));
}

void WrenFwd_CScene_CreateEntity3(WrenVM* pVM)
{
	wrenSetSlotDouble(
		pVM,
		0,
		static_cast<double>(
			CWrenBindSingleton<CScene>::s_pInstance->CreateEntity(
				wrenGetSlotString(pVM, 1),
				CWrenBindArg<CVector3d>::Get(pVM, 2),
				CWrenBindArg<CVector3>::Get(pVM, 3)).GetID()));
}

void WrenFwd_CMaterial_SetTexture(WrenVM* pVM)
{
	CMaterial* pMaterial = static_cast<CMaterial*>(HandleToPtr(
		*static_cast<Handle_t*>(wrenGetSlotForeign(pVM, 0))));
	CTexture* pTexture = CF_NULL;
	if (wrenGetSlotType(pVM, 2) == WREN_TYPE_FOREIGN)
	{
		pTexture = static_cast<CTexture*>(HandleToPtr(
			*static_cast<Handle_t*>(wrenGetSlotForeign(pVM, 2))));
	}

	pMaterial->SetTexture(
		static_cast<uint32>(wrenGetSlotDouble(pVM, 1)),
		pTexture);
}

void WrenFwd_CTransform_LookAt(WrenVM* pVM)
{
	CTransform* pTransform = static_cast<CTransform*>(HandleToPtr(
		*static_cast<Handle_t*>(wrenGetSlotForeign(pVM, 0))));
	pTransform->LookAt(CWrenBindArg<CVector3d>::Get(pVM, 1));
}

void WrenFwd_CTerrain_GetHeight(WrenVM* pVM)
{
	CTerrain* pTerrain = static_cast<CTerrain*>(HandleToPtr(
		*static_cast<Handle_t*>(wrenGetSlotForeign(pVM, 0))));
	float64 height = 0.0;
	if (pTerrain && pTerrain->GetHeight(
		wrenGetSlotDouble(pVM, 1),
		wrenGetSlotDouble(pVM, 2),
		height))
	{
		wrenSetSlotDouble(pVM, 0, height);
	}
	else
	{
		wrenSetSlotNull(pVM, 0);
	}
}

void WrenFwd_CTerrain_GetNormal(WrenVM* pVM)
{
	CTerrain* pTerrain = static_cast<CTerrain*>(HandleToPtr(
		*static_cast<Handle_t*>(wrenGetSlotForeign(pVM, 0))));
	CVector3 normal;
	if (pTerrain && pTerrain->GetNormal(
		wrenGetSlotDouble(pVM, 1),
		wrenGetSlotDouble(pVM, 2),
		normal))
	{
		CWrenBindArg<CVector3>::Set(pVM, normal);
	}
	else
	{
		wrenSetSlotNull(pVM, 0);
	}
}

void WrenFwd_CTerrain_GetHeightExact(WrenVM* pVM)
{
	CTerrain* pTerrain = static_cast<CTerrain*>(HandleToPtr(
		*static_cast<Handle_t*>(wrenGetSlotForeign(pVM, 0))));
	float64 height = 0.0;
	if (pTerrain && pTerrain->GetHeightExact(
		wrenGetSlotDouble(pVM, 1),
		wrenGetSlotDouble(pVM, 2),
		height))
	{
		wrenSetSlotDouble(pVM, 0, height);
	}
	else
	{
		wrenSetSlotNull(pVM, 0);
	}
}

void WrenFwd_CTerrain_GetNormalExact(WrenVM* pVM)
{
	CTerrain* pTerrain = static_cast<CTerrain*>(HandleToPtr(
		*static_cast<Handle_t*>(wrenGetSlotForeign(pVM, 0))));
	CVector3 normal;
	if (pTerrain && pTerrain->GetNormalExact(
		wrenGetSlotDouble(pVM, 1),
		wrenGetSlotDouble(pVM, 2),
		normal))
	{
		CWrenBindArg<CVector3>::Set(pVM, normal);
	}
	else
	{
		wrenSetSlotNull(pVM, 0);
	}
}

void WrenFwd_CTerrain_Find(WrenVM* pVM)
{
	CTerrain* pTerrain = CTerrain::Find();
	if (!pTerrain)
	{
		wrenSetSlotNull(pVM, 0);

		return;
	}

	CWrenBindArg<CRef<CTerrain> >::Set(pVM, CRef<CTerrain>(pTerrain));
}

void WrenFwd_CMaths_DirectionToEquirect(WrenVM* pVM)
{
	EquirectUV_t equirectUV = CMaths::DirectionToEquirect(
		CWrenBindArg<CVector3>::Get(pVM, 1));
	CWrenBindArg<CVector2>::Set(pVM, CVector2(equirectUV.m_U, equirectUV.m_V));
}