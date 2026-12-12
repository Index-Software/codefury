//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef FREE_CAMERA_H
#define FREE_CAMERA_H

#pragma once

#include "mathsfury/Vector3.h"
#include "mathsfury/Vector3d.h"
#include "WrenBind.h"

class IInput;
class CTransform;

class CFreeCamera
{
public:
	CFreeCamera() WREN_CONSTRUCTOR("init new()");
	~CFreeCamera();

	void Update(
		CTransform& transform,
		IInput* pInput,
		float32 deltaTime) WREN_BIND("update(_,_)");

	void SetFromTransform(const CTransform& transform)
		WREN_BIND("setFromTransform(_)");
	void SetPosition(const CVector3d& position)
		WREN_BIND_FWD("setPosition(_)", "WrenFwd_CFreeCamera_SetPosition");
	void SetRotation(const CVector3& rotation) WREN_BIND("setRotation(_)");
	void SetSpeed(float32 speed) WREN_BIND("setSpeed(_)");

	CVector3d GetPosition() const WREN_BIND("getPosition");
	CVector3 GetRotation() const WREN_BIND("getRotation");
private:
	CVector3d m_Position;
	float32 m_Yaw;
	float32 m_Pitch;
	float32 m_Speed;
};

#endif // FREE_CAMERA_H