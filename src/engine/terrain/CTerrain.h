//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef CTERRAIN_H
#define CTERRAIN_H

#pragma once

#include "ecs/EntityComponent.h"
#include "terrain/CTerrainData.h"
#include "utils/AssetDatabase.h"
#include "utils/Color.h"
#include "utils/RefCounted.h"

class CTerrain : public CEntityComponent
{
public:
	CTerrain() :
		m_Color(0.5f, 0.5f, 0.5f, 1.0f)
	{
	}

	CTerrain(const CTerrain& other);
	CTerrain& operator=(const CTerrain& other);

	static void RegisterSchema();

	virtual const char* TypeName() const CF_OVERRIDE
	{
		return "CTerrain";
	}

	virtual bool OnSceneLoaded() CF_OVERRIDE;

	void SetData(CTerrainData* pData)
	{
		m_pData.Reset(pData);
	}

	CTerrainData* GetData() const
	{
		return m_pData.Get();
	}

	const CColor& GetColor() const
	{
		return m_Color;
	}
private:
	CColor m_Color;
	AssetGUID_t m_TerrainGUID;
	CRef<CTerrainData> m_pData;
};

#endif // CTERRAIN_H