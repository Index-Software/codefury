//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef MODELLOAD_H
#define MODELLOAD_H

#pragma once

#include "utils/AssetDatabase.h"
#include "utils/UtlVector.h"

class CMesh;

bool LoadMeshModel(
	CMesh* pMesh,
	const AssetGUID_t& modelGUID,
	const char* pComponentName);
bool LoadMeshMaterials(
	CMesh* pMesh,
	const CUtlVector<AssetGUID_t>& materialGUIDs,
	const char* pComponentName);

#endif // MODELLOAD_H