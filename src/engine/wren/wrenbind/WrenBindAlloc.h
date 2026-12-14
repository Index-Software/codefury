//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef WREN_BIND_ALLOC_H
#define WREN_BIND_ALLOC_H

#pragma once

#include "wrenbind/include/Alloc.h"
#include "platform.h"
#include "mathsfury/Vector3.h"
#include "mathsfury/Vector3d.h"
#include "utils/RefCounted.h"
#include "utils/UtlMemory.h"
#include "utils/UtlVector.h"

CUtlVector<void*>& WrenBindVector3Foreigns();
CUtlVector<void*>& WrenBindVector3dForeigns();

void WrenBindTrackForeign(void* pObject, const CVector3* pType);
void WrenBindTrackForeign(void* pObject, const CVector3d* pType);
void WrenBindTrackForeign(void* pObject, const void* pType);
void WrenBindUntrackForeign(void* pObject);

bool WrenBindIsVector3Foreign(const void* pObject);
bool WrenBindIsVector3dForeign(const void* pObject);

template<typename T>
void* CWrenBindAllocator<T>::Alloc(size_t size)
{
	void* pMemory = CUtlMemory::Alloc(size);
	WrenBindTrackForeign(pMemory, static_cast<T*>(CF_NULL));

	return pMemory;
}

template<typename T>
void WrenBindDispose(T* pObject, const CRefCounted*)
{
	pObject->Release();
}

template<typename T>
void WrenBindDispose(T* pObject, const void*)
{
	pObject->~T();
	CUtlMemory::Free(pObject);
}

template<typename T>
void CWrenBindAllocator<T>::Free(void* p)
{
	if (!p)
	{
		return;
	}

	WrenBindUntrackForeign(p);
	T* pObject = static_cast<T*>(p);

	WrenBindDispose(pObject, pObject);
}

#endif // WREN_BIND_ALLOC_H