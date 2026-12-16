//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef UI_LAYOUT_SERIALIZER_H
#define UI_LAYOUT_SERIALIZER_H

#pragma once

#include "renderer/ui/UILayoutData.h"

class CUILayoutSerializer
{
public:
	static bool Serialize(
		const UILayoutData_t& data,
		CUtlVector<uint8>& outBytes);
	static bool Deserialize(
		const CUtlVector<uint8>& bytes,
		UILayoutData_t& outLayout);
};

#endif // UI_LAYOUT_SERIALIZER_H