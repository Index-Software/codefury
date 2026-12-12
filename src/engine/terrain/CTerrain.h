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
#include "mathsfury/Vector3.h"
#include "mathsfury/Vector3d.h"
#include "WrenBind.h"

class CTerrain : public CEntityComponent
{
public:
	CTerrain() WREN_CONSTRUCTOR("init new()") :
		m_Color(0.5f, 0.5f, 0.5f, 1.0f)
	{
	}

	virtual ~CTerrain() CF_OVERRIDE;

	CTerrain(const CTerrain& other);
	CTerrain& operator=(const CTerrain& other);

	static void RegisterSchema();

	static CTerrain* Find()
		WREN_BIND_FWD("find()", "WrenFwd_CTerrain_Find");

	virtual const char* TypeName() const CF_OVERRIDE
	{
		return "CTerrain";
	}

	virtual bool OnSceneLoaded() CF_OVERRIDE;

	void SetData(CTerrainData* pData);

	CTerrainData* GetData() const
	{
		return m_pData.Get();
	}

	bool GetHeight(float64 worldX, float64 worldZ, float64& outHeight) const
		WREN_BIND_FWD("getHeight(_,_)", "WrenFwd_CTerrain_GetHeight")
	{
		return m_pData.IsValid() &&
			m_pData->GetHeight(worldX, worldZ, outHeight);
	}

	bool GetNormal(float64 worldX, float64 worldZ, CVector3& outNormal) const
		WREN_BIND_FWD("getNormal(_,_)", "WrenFwd_CTerrain_GetNormal")
	{
		return m_pData.IsValid() &&
			m_pData->GetNormal(worldX, worldZ, outNormal);
	}

	bool GetHeightExact(float64 worldX, float64 worldZ, float64& outHeight)
		WREN_BIND_FWD("getHeightExact(_,_)", "WrenFwd_CTerrain_GetHeightExact")
	{
		return m_pData.IsValid() &&
			m_pData->GetHeightExact(worldX, worldZ, outHeight);
	}

	bool GetNormalExact(float64 worldX, float64 worldZ, CVector3& outNormal)
		WREN_BIND_FWD("getNormalExact(_,_)", "WrenFwd_CTerrain_GetNormalExact")
	{
		return m_pData.IsValid() &&
			m_pData->GetNormalExact(worldX, worldZ, outNormal);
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