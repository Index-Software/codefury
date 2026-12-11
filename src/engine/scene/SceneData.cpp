//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "scene/SceneData.h"

bool SceneData_t::HasParentCycle() const
{
	CUtlVector<int32> state;
	state.SetCount(m_Entities.Count());
	for (int32 i = 0; i < state.Count(); i++)
	{
		state[i] = 0;
	}

	for (int32 i = 0; i < m_Entities.Count(); i++)
	{
		if (state[i] != 0)
		{
			continue;
		}

		const int32 walk = i + 1;
		int32 current = i;
		while (current != -1 && state[current] == 0)
		{
			state[current] = walk;
			current = m_Entities[current].m_ParentIndex;
		}

		if (current != -1 && state[current] == walk)
		{
			return true;
		}

		current = i;
		while (current != -1 && state[current] == walk)
		{
			state[current] = -1;
			current = m_Entities[current].m_ParentIndex;
		}
	}

	return false;
}