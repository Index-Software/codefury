//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MODEL_IMPORTER_H
#define MODEL_IMPORTER_H

#pragma once

#include "renderer/model/ModelData.h"

class CModelImporter
{
public:
	static bool Import(
		const char* pPath,
		ModelData_t& outData,
		CFixedString& outError);
};

#endif // MODEL_IMPORTER_H