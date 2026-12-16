//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef PROFILER_H
#define PROFILER_H

#pragma once

#include "platform.h"
#include "renderer/Renderer.h"

class CUIRenderer;
class CUIManager;

class CProfiler
{
public:
	static void Init(IRenderer* pRenderer);
	static void Shutdown();
	static void BeginFrame();
	static void EndFrame();
	static void BeginScope(const char* pName);
	static void EndScope();
	static void Render(CUIRenderer& renderer, CUIManager& manager);
	static void Dump();
private:
	struct Section_t
	{
		uint64 m_AccumUs;
		uint64 m_AccumCalls;
		uint64 m_AccumDraws;
		uint64 m_AccumTriangles;
		const char* m_pName;
		float32 m_AvgMs;
		float32 m_AvgDraws;
		float32 m_AvgTris;
		int32 m_ParentIndex;
		int32 m_Depth;

		Section_t();
	};

	struct Scope_t
	{
		uint64 m_StartUs;
		uint64 m_StartDraws;
		uint64 m_StartTriangles;
		int32 m_SectionIndex;

		Scope_t();
	};

	static int32 FindOrCreateSection(
		const char* pName,
		int32 parentIndex,
		int32 depth);
	static void ClearAccumulators();
	static void AppendSnapshotSection(int32 sectionIndex);
	static void TakeSnapshot(uint64 nowUs);
	static bool FormatLine(int32 lineIndex, char* pBuffer, uint32 bufferSize);

	static const int32 s_MaxSections = 64;
	static const int32 s_MaxDepth = 8;

	static IRenderer* s_pRenderer;
	static bool s_Enabled;
	static Section_t s_Sections[s_MaxSections];
	static Scope_t s_Scopes[s_MaxDepth];
	static int32 s_SnapshotOrder[s_MaxSections];
	static int32 s_SectionCount;
	static int32 s_SnapshotCount;
	static int32 s_ScopeCount;
	static int32 s_IgnoredDepth;
	static uint64 s_FrameStartUs;
	static uint64 s_FrameStartDraws;
	static uint64 s_FrameStartTriangles;
	static uint64 s_AccumFrameUs;
	static uint64 s_AccumFrameDraws;
	static uint64 s_AccumFrameTriangles;
	static uint64 s_WindowStartUs;
	static uint32 s_WindowFrames;
	static float32 s_FrameAvgMs;
	static float32 s_FrameAvgDraws;
	static float32 s_FrameAvgTris;
	static RendererMemoryStats_t s_MemorySnapshot;
};

class CProfileScope
{
public:
	CProfileScope(const char* pName);
	~CProfileScope();
private:
	CProfileScope(const CProfileScope& other);
	CProfileScope& operator=(const CProfileScope& other);
};

#define PROFILE_SCOPE_JOIN(a, b) a##b
#define PROFILE_SCOPE_JOIN2(a, b) PROFILE_SCOPE_JOIN(a, b)
#define PROFILE_SCOPE(name) \
	CProfileScope PROFILE_SCOPE_JOIN2(_profileScope, __LINE__)(name)

#endif // PROFILER_H