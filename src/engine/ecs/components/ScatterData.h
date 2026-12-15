//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SCATTER_DATA_H
#define SCATTER_DATA_H

#pragma once

#include "platform.h"
#include "utils/UtlVector.h"

static const uint32 s_ScatterDataVersion = 1;
static const uint32 s_ScatterDataMaxInstances = 1048576;
static const int32 s_ScatterDataHeaderSize = 12;
static const int32 s_ScatterDataInstanceSize = 20;

struct ScatterInstanceData_t
{
	float32 m_X;
	float32 m_Y;
	float32 m_Z;
	float32 m_Yaw;
	float32 m_Scale;

	ScatterInstanceData_t() :
		m_X(0.0f),
		m_Y(0.0f),
		m_Z(0.0f),
		m_Yaw(0.0f),
		m_Scale(1.0f)
	{
	}
};

struct ScatterData_t
{
	CUtlVector<ScatterInstanceData_t> m_Instances;
};

#endif // SCATTER_DATA_H