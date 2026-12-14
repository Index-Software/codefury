//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "wren/wrenbind/WrenBindAlloc.h"

CUtlVector<void*>& WrenBindVector3Foreigns()
{
	static CUtlVector<void*> s_Foreigns;

	return s_Foreigns;
}

CUtlVector<void*>& WrenBindVector3dForeigns()
{
	static CUtlVector<void*> s_Foreigns;

	return s_Foreigns;
}

void WrenBindTrackForeign(void* pObject, const CVector3* pType)
{
	(void)pType;

	if (pObject)
	{
		WrenBindVector3Foreigns().AddToTail(pObject);
	}
}

void WrenBindTrackForeign(void* pObject, const CVector3d* pType)
{
	(void)pType;

	if (pObject)
	{
		WrenBindVector3dForeigns().AddToTail(pObject);
	}
}

void WrenBindTrackForeign(void* pObject, const void* pType)
{
	(void)pObject;
	(void)pType;
}

void WrenBindUntrackForeign(void* pObject)
{
	WrenBindVector3Foreigns().FindAndRemove(pObject);
	WrenBindVector3dForeigns().FindAndRemove(pObject);
}

bool WrenBindIsVector3Foreign(const void* pObject)
{
	void* pValue = const_cast<void*>(pObject);

	return WrenBindVector3Foreigns().HasElement(pValue);
}

bool WrenBindIsVector3dForeign(const void* pObject)
{
	void* pValue = const_cast<void*>(pObject);

	return WrenBindVector3dForeigns().HasElement(pValue);
}