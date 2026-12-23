//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/collections/CVolumeCollection.h"
#include "ecs/EntityRegistry.h"
#include "ecs/components/Volume.h"
#include "renderer/RenderQueue.h"
#include "dbg.h"

void CVolumeCollection::Collect(SceneCollectionContext_t& context)
{
	AmbientOcclusion_t ambientOcclusion;
	ColorAdjustments_t colorAdjustments;
	bool hasVolume = false;
	for (int32 i = 0; i < context.m_Entities.Count(); i++)
	{
		const CVolume* pVolume = context.m_pRegistry->GetComponent<CVolume>(
			context.m_Entities[i]);
		if (!pVolume)
		{
			continue;
		}

		if (!pVolume->IsGlobal())
		{
			WarningOnce(
				"[CVolumeCollection] Local volumes are not supported, "
				"ignoring the volume\n");

			continue;
		}

		if (hasVolume)
		{
			WarningOnce(
				"[CVolumeCollection] More than one global volume, "
				"using the first\n");

			break;
		}

		ambientOcclusion.m_Intensity =
			pVolume->GetAmbientOcclusionIntensity();
		ambientOcclusion.m_Radius = pVolume->GetAmbientOcclusionRadius();
		ambientOcclusion.m_DirectStrength =
			pVolume->GetAmbientOcclusionDirectStrength();
		colorAdjustments.m_Tonemapping = pVolume->GetTonemapping();
		colorAdjustments.m_PostExposure = pVolume->GetPostExposure();
		colorAdjustments.m_AmbientIntensity = pVolume->GetAmbientIntensity();
		hasVolume = true;
	}

	context.m_RenderQueueManager.SetAmbientOcclusion(ambientOcclusion);
	context.m_RenderQueueManager.SetColorAdjustments(colorAdjustments);
}