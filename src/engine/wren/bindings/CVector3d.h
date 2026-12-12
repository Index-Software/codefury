//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CVECTOR3D_H
#define CVECTOR3D_H

#pragma once

#ifdef WREN_BIND_CODEGEN

#include "platform.h"
#include "WrenBind.h"
#include "CVector3.h"

struct CVector3d
{
	CVector3d(float64 x, float64 y, float64 z)
		WREN_CONSTRUCTOR("init new(_,_,_)");

	float64 GetX() const WREN_BIND("x=m_X");
	float64 GetY() const WREN_BIND("y=m_Y");
	float64 GetZ() const WREN_BIND("z=m_Z");

	float64 Length() const WREN_BIND("length");
	float64 LengthSq() const WREN_BIND("lengthSq");
	float64 Distance(const CVector3d&) const WREN_BIND("distance(_)");
	float64 DistanceSq(const CVector3d&) const WREN_BIND("distanceSq(_)");
	float64 Dot(const CVector3d&) const WREN_BIND("dot(_)");

	CVector3d operator+(const CVector3d&) const WREN_BIND("add(_)");
	CVector3d operator-(const CVector3d&) const WREN_BIND("subtract(_)");
	CVector3d operator*(float64) const WREN_BIND("multiplyScalar(_)");
	CVector3d operator/(float64) const WREN_BIND("divideScalar(_)");
	bool operator==(const CVector3d&) const WREN_BIND("equals(_)");
	bool operator!=(const CVector3d&) const WREN_BIND("notEquals(_)");
	CVector3 ToVector3() const WREN_BIND("toVector3");
};

#endif // WREN_BIND_CODEGEN

#endif // CVECTOR3D_H