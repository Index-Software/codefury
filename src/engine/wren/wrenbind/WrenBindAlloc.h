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

static inline CUtlVector<void*>& WrenBindVector3Foreigns()
{
	static CUtlVector<void*> s_Foreigns;

	return s_Foreigns;
}

static inline CUtlVector<void*>& WrenBindVector3dForeigns()
{
	static CUtlVector<void*> s_Foreigns;

	return s_Foreigns;
}

static inline void WrenBindTrackForeign(void* pObject, const CVector3*)
{
	if (pObject)
	{
		WrenBindVector3Foreigns().AddToTail(pObject);
	}
}

static inline void WrenBindTrackForeign(void* pObject, const CVector3d*)
{
	if (pObject)
	{
		WrenBindVector3dForeigns().AddToTail(pObject);
	}
}

static inline void WrenBindTrackForeign(void* pObject, const void*)
{
	(void)pObject;
}

static inline void WrenBindUntrackForeign(void* pObject)
{
	WrenBindVector3Foreigns().FindAndRemove(pObject);
	WrenBindVector3dForeigns().FindAndRemove(pObject);
}

static inline bool WrenBindIsVector3Foreign(const void* pObject)
{
	void* pValue = const_cast<void*>(pObject);

	return WrenBindVector3Foreigns().HasElement(pValue);
}

static inline bool WrenBindIsVector3dForeign(const void* pObject)
{
	void* pValue = const_cast<void*>(pObject);

	return WrenBindVector3dForeigns().HasElement(pValue);
}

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