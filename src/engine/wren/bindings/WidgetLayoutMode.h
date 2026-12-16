//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef WIDGET_LAYOUT_MODE_H
#define WIDGET_LAYOUT_MODE_H

#pragma once

#ifdef WREN_BIND_CODEGEN

#include "platform.h"
#include "WrenBind.h"

struct WidgetLayoutMode_t
{
	static int32 GetNone() WREN_BIND_STATIC("None=None");
	static int32 GetVertical() WREN_BIND_STATIC("Vertical=Vertical");
	static int32 GetHorizontal() WREN_BIND_STATIC("Horizontal=Horizontal");
};

#endif // WREN_BIND_CODEGEN

#endif // WIDGET_LAYOUT_MODE_H