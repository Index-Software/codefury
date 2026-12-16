//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef WIDGET_ALIGN_H
#define WIDGET_ALIGN_H

#pragma once

#ifdef WREN_BIND_CODEGEN

#include "platform.h"
#include "WrenBind.h"

struct WidgetAlign_t
{
	static int32 GetLeft() WREN_BIND_STATIC("Left=Left");
	static int32 GetCenter() WREN_BIND_STATIC("Center=Center");
	static int32 GetRight() WREN_BIND_STATIC("Right=Right");
};

#endif // WREN_BIND_CODEGEN

#endif // WIDGET_ALIGN_H