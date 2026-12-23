//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "Profiler.h"
#include "config/ConCommand.h"
#include "config/ConfigVar.h"
#include "renderer/ui/UIRenderer.h"
#include "renderer/ui/widgets/UIManager.h"
#include "utils/Color.h"
#include "utils/Time.h"
#include "dbg.h"
#include <stdio.h>
#include <string.h>

static CConfigVar s_clShowProfile("cl_showprofile", false, ConfigVarArchive);
static CConfigVar s_profileEnable(
	"profile_enable",
	true,
	ConfigVarArchive,
	"Enable profiler scope timing and overlay");

static const uint64 s_WindowLengthUs = 1000000;
static const CColor s_TextColor(0.867f, 0.867f, 0.867f);

static uint64 GetTimeMicroseconds()
{
	return uint64(CTime::GetTimeSinceStartup() * 1000000.0);
}

static void FormatTriangles(char* pBuffer, uint32 bufferSize, float32 triangles)
{
	if (triangles < 1000.0f)
	{
		snprintf(
			pBuffer,
			bufferSize,
			"%.0f",
			static_cast<double>(triangles));

		return;
	}

	if (triangles < 1000000.0f)
	{
		snprintf(
			pBuffer,
			bufferSize,
			"%.1fk",
			static_cast<double>(triangles) / 1000.0);

		return;
	}

	snprintf(
		pBuffer,
		bufferSize,
		"%.1fM",
		static_cast<double>(triangles) / 1000000.0);
}

const int32 CProfiler::s_MaxSections;
const int32 CProfiler::s_MaxDepth;

IRenderer* CProfiler::s_pRenderer = CF_NULL;
bool CProfiler::s_Enabled = true;
CProfiler::Section_t CProfiler::s_Sections[s_MaxSections];
CProfiler::Scope_t CProfiler::s_Scopes[s_MaxDepth];
int32 CProfiler::s_SnapshotOrder[s_MaxSections];
int32 CProfiler::s_SectionCount = 0;
int32 CProfiler::s_SnapshotCount = 0;
int32 CProfiler::s_ScopeCount = 0;
int32 CProfiler::s_IgnoredDepth = 0;
uint64 CProfiler::s_FrameStartUs = 0;
uint64 CProfiler::s_FrameStartDraws = 0;
uint64 CProfiler::s_FrameStartTriangles = 0;
uint64 CProfiler::s_AccumFrameUs = 0;
uint64 CProfiler::s_AccumFrameDraws = 0;
uint64 CProfiler::s_AccumFrameTriangles = 0;
uint64 CProfiler::s_WindowStartUs = 0;
uint32 CProfiler::s_WindowFrames = 0;
float32 CProfiler::s_FrameAvgMs = 0.0f;
float32 CProfiler::s_FrameAvgDraws = 0.0f;
float32 CProfiler::s_FrameAvgTris = 0.0f;
RendererMemoryStats_t CProfiler::s_MemorySnapshot;

CProfiler::Section_t::Section_t() :
	m_AccumUs(0),
	m_AccumCalls(0),
	m_AccumDraws(0),
	m_AccumTriangles(0),
	m_pName(CF_NULL),
	m_AvgMs(0.0f),
	m_AvgDraws(0.0f),
	m_AvgTris(0.0f),
	m_ParentIndex(-1),
	m_Depth(0)
{
}

CProfiler::Scope_t::Scope_t() :
	m_StartUs(0),
	m_StartDraws(0),
	m_StartTriangles(0),
	m_SectionIndex(-1)
{
}

void CProfiler::Init(IRenderer* pRenderer)
{
	s_pRenderer = pRenderer;
	s_SectionCount = 0;
	s_SnapshotCount = 0;
	s_ScopeCount = 0;
	s_IgnoredDepth = 0;
	s_WindowFrames = 0;
	s_FrameAvgMs = 0.0f;
	s_FrameAvgDraws = 0.0f;
	s_FrameAvgTris = 0.0f;
	s_MemorySnapshot = RendererMemoryStats_t();
	s_WindowStartUs = GetTimeMicroseconds();
	s_FrameStartUs = s_WindowStartUs;
	s_FrameStartDraws = 0;
	s_FrameStartTriangles = 0;

	ClearAccumulators();
}

void CProfiler::Shutdown()
{
	s_pRenderer = CF_NULL;
	s_ScopeCount = 0;
	s_IgnoredDepth = 0;
	s_WindowFrames = 0;
	s_SnapshotCount = 0;
}

void CProfiler::BeginFrame()
{
	s_Enabled = s_profileEnable.GetBool();

	if (!s_pRenderer || !s_Enabled)
	{
		return;
	}

	s_FrameStartUs = GetTimeMicroseconds();

	const RendererStats_t& stats = s_pRenderer->GetStats();
	s_FrameStartDraws = stats.m_DrawCalls;
	s_FrameStartTriangles = stats.m_Triangles;
}

void CProfiler::EndFrame()
{
	if (!s_pRenderer || !s_Enabled)
	{
		return;
	}

	const uint64 nowUs = GetTimeMicroseconds();
	const RendererStats_t& stats = s_pRenderer->GetStats();

	s_AccumFrameUs += nowUs - s_FrameStartUs;
	s_AccumFrameDraws += stats.m_DrawCalls - s_FrameStartDraws;
	s_AccumFrameTriangles += stats.m_Triangles - s_FrameStartTriangles;
	s_WindowFrames++;

	if (nowUs - s_WindowStartUs >= s_WindowLengthUs)
	{
		TakeSnapshot(nowUs);
	}
}

void CProfiler::BeginScope(const char* pName)
{
	if (!s_pRenderer || !s_Enabled || !pName || s_IgnoredDepth > 0)
	{
		s_IgnoredDepth++;

		return;
	}

	const int32 parentIndex = s_ScopeCount > 0
		? s_Scopes[s_ScopeCount - 1].m_SectionIndex
		: -1;
	const int32 depth = parentIndex >= 0
		? s_Sections[parentIndex].m_Depth + 1
		: 0;

	if (depth >= s_MaxDepth)
	{
		s_IgnoredDepth++;

		return;
	}

	const int32 sectionIndex = FindOrCreateSection(
		pName,
		parentIndex,
		depth);

	if (sectionIndex < 0)
	{
		s_IgnoredDepth++;

		return;
	}

	Scope_t& scope = s_Scopes[s_ScopeCount++];
	scope.m_SectionIndex = sectionIndex;
	scope.m_StartUs = GetTimeMicroseconds();

	const RendererStats_t& stats = s_pRenderer->GetStats();
	scope.m_StartDraws = stats.m_DrawCalls;
	scope.m_StartTriangles = stats.m_Triangles;
}

void CProfiler::EndScope()
{
	if (s_IgnoredDepth > 0)
	{
		s_IgnoredDepth--;

		return;
	}

	if (s_ScopeCount == 0 || !s_pRenderer)
	{
		return;
	}

	const Scope_t& scope = s_Scopes[s_ScopeCount - 1];
	const uint64 nowUs = GetTimeMicroseconds();
	const RendererStats_t& stats = s_pRenderer->GetStats();

	Section_t& section = s_Sections[scope.m_SectionIndex];
	section.m_AccumUs += nowUs - scope.m_StartUs;
	section.m_AccumCalls++;
	section.m_AccumDraws += stats.m_DrawCalls - scope.m_StartDraws;
	section.m_AccumTriangles +=
		stats.m_Triangles - scope.m_StartTriangles;

	s_ScopeCount--;
}

void CProfiler::Render(CUIRenderer& renderer, CUIManager& manager)
{
	if (!s_Enabled || !s_clShowProfile.GetBool())
	{
		return;
	}

	const CColor drawColor = renderer.GetDrawColor();
	const CFontHandle hFont = renderer.GetCurrentFont();
	const float32 fontSize = renderer.GetFontSize();

	manager.BeginUIFrame(renderer);
	renderer.SetFontByName("mono");
	renderer.SetFontSize(16.0f);

	float32 lineHeight = renderer.GetFontSize() * 1.25f;
	if (lineHeight <= 0.0f)
	{
		lineHeight = 30.0f;
	}

	float32 y = 12.0f + lineHeight * 2.0f;

	const float32 ascent = renderer.GetTextAscent();
	const WidgetRect_t expandedRect = manager.GetExpandedRect();
	const float32 left = expandedRect.m_X;
	const float32 top = expandedRect.m_Y + expandedRect.m_Height;

	char buf[128];
	for (int32 lineIndex = 0;
		FormatLine(lineIndex, buf, uint32(sizeof(buf)));
		lineIndex++)
	{
		renderer.SetDrawColor(s_TextColor);
		renderer.DrawTextOutline(
			buf,
			left + 12.0f,
			top - y - ascent,
			CColor::Black,
			1.0f / 16.0f);
		y += lineHeight;
	}

	manager.EndUIFrame(renderer);
	renderer.SetFontSize(fontSize);
	renderer.SetFont(hFont);
	renderer.SetDrawColor(drawColor);
}

void CProfiler::Dump()
{
	if (s_pRenderer)
	{
		s_MemorySnapshot = s_pRenderer->GetMemoryStats();
	}

	char buf[128];
	for (int32 lineIndex = 0;
		FormatLine(lineIndex, buf, uint32(sizeof(buf)));
		lineIndex++)
	{
		Msg("%s\n", buf);
	}
}

int32 CProfiler::FindOrCreateSection(
	const char* pName,
	int32 parentIndex,
	int32 depth)
{
	for (int32 i = 0; i < s_SectionCount; i++)
	{
		if (s_Sections[i].m_ParentIndex == parentIndex &&
			strcmp(s_Sections[i].m_pName, pName) == 0)
		{
			return i;
		}
	}

	if (s_SectionCount >= s_MaxSections)
	{
		return -1;
	}

	s_Sections[s_SectionCount] = Section_t();

	Section_t& section = s_Sections[s_SectionCount];
	section.m_pName = pName;
	section.m_ParentIndex = parentIndex;
	section.m_Depth = depth;

	return s_SectionCount++;
}

void CProfiler::ClearAccumulators()
{
	for (int32 i = 0; i < s_SectionCount; i++)
	{
		s_Sections[i].m_AccumUs = 0;
		s_Sections[i].m_AccumCalls = 0;
		s_Sections[i].m_AccumDraws = 0;
		s_Sections[i].m_AccumTriangles = 0;
	}

	s_AccumFrameUs = 0;
	s_AccumFrameDraws = 0;
	s_AccumFrameTriangles = 0;
}

void CProfiler::AppendSnapshotSection(int32 sectionIndex)
{
	s_SnapshotOrder[s_SnapshotCount++] = sectionIndex;

	for (int32 i = 0; i < s_SectionCount; i++)
	{
		if (s_Sections[i].m_ParentIndex == sectionIndex)
		{
			AppendSnapshotSection(i);
		}
	}
}

void CProfiler::TakeSnapshot(uint64 nowUs)
{
	if (s_WindowFrames > 0)
	{
		const float32 frames = float32(s_WindowFrames);

		s_FrameAvgMs = float32(s_AccumFrameUs) / frames / 1000.0f;
		s_FrameAvgDraws = float32(s_AccumFrameDraws) / frames;
		s_FrameAvgTris = float32(s_AccumFrameTriangles) / frames;

		for (int32 i = 0; i < s_SectionCount; i++)
		{
			Section_t& section = s_Sections[i];
			section.m_AvgMs =
				float32(section.m_AccumUs) / frames / 1000.0f;
			section.m_AvgDraws =
				float32(section.m_AccumDraws) / frames;
			section.m_AvgTris =
				float32(section.m_AccumTriangles) / frames;
		}

		s_SnapshotCount = 0;
		for (int32 i = 0; i < s_SectionCount; i++)
		{
			if (s_Sections[i].m_ParentIndex < 0)
			{
				AppendSnapshotSection(i);
			}
		}

		if (s_pRenderer)
		{
			s_MemorySnapshot = s_pRenderer->GetMemoryStats();
		}
	}

	ClearAccumulators();
	s_WindowFrames = 0;
	s_WindowStartUs = nowUs;
}

bool CProfiler::FormatLine(int32 lineIndex, char* pBuffer, uint32 bufferSize)
{
	if (lineIndex == 0)
	{
		if (!s_IsRendererStatsEnabled)
		{
			snprintf(
				pBuffer,
				bufferSize,
				"Frame  %.2f ms",
				static_cast<double>(s_FrameAvgMs));

			return true;
		}

		char tris[16];
		FormatTriangles(tris, uint32(sizeof(tris)), s_FrameAvgTris);

		snprintf(
			pBuffer,
			bufferSize,
			"Frame  %.2f ms  draws %.0f  tris %s",
			static_cast<double>(s_FrameAvgMs),
			static_cast<double>(s_FrameAvgDraws),
			tris);

		return true;
	}

	lineIndex--;

	if (lineIndex < s_SnapshotCount)
	{
		const Section_t& section =
			s_Sections[s_SnapshotOrder[lineIndex]];

		char tris[16];
		FormatTriangles(tris, uint32(sizeof(tris)), section.m_AvgTris);

		char indent[16];
		const int32 indentLength = section.m_Depth * 2;
		for (int32 i = 0; i < indentLength; i++)
		{
			indent[i] = ' ';
		}
		indent[indentLength] = '\0';

		if (!s_IsRendererStatsEnabled)
		{
			snprintf(
				pBuffer,
				bufferSize,
				"%s%s  %.2f ms",
				indent,
				section.m_pName,
				static_cast<double>(section.m_AvgMs));

			return true;
		}

		snprintf(
			pBuffer,
			bufferSize,
			"%s%s  %.2f ms  draws %.0f  tris %s",
			indent,
			section.m_pName,
			static_cast<double>(section.m_AvgMs),
			static_cast<double>(section.m_AvgDraws),
			tris);

		return true;
	}

	lineIndex -= s_SnapshotCount;

	if (!s_IsRendererStatsEnabled)
	{
		if (lineIndex == 0)
		{
			snprintf(
				pBuffer,
				bufferSize,
				"Renderer stats disabled (GCMGL_STATS)");

			return true;
		}

		return false;
	}

	if (s_MemorySnapshot.m_HeapSizeBytes > 0)
	{
		if (lineIndex == 0)
		{
			snprintf(
				pBuffer,
				bufferSize,
				"RSX heap %.1f / %.1f MB (largest free %.1f MB)",
				static_cast<double>(s_MemorySnapshot.m_HeapUsedBytes) /
					1048576.0,
				static_cast<double>(s_MemorySnapshot.m_HeapSizeBytes) /
					1048576.0,
				static_cast<double>(
					s_MemorySnapshot.m_HeapLargestFreeBytes) /
					1048576.0);

			return true;
		}

		lineIndex--;

		if (lineIndex == 0)
		{
			snprintf(
				pBuffer,
				bufferSize,
				"Replicated index %.1f MB",
				static_cast<double>(
					s_MemorySnapshot.m_ReplicatedIndexBytes) /
					1048576.0);

			return true;
		}

		lineIndex--;
	}

	if (lineIndex == 0)
	{
		snprintf(
			pBuffer,
			bufferSize,
			"Buffers %.1f MB  Textures %.1f MB  Targets %.1f MB",
			static_cast<double>(s_MemorySnapshot.m_BufferBytes) /
				1048576.0,
			static_cast<double>(s_MemorySnapshot.m_TextureBytes) /
				1048576.0,
			static_cast<double>(s_MemorySnapshot.m_RenderTargetBytes) /
				1048576.0);

		return true;
	}

	return false;
}

static void ProfileDumpCommand(const CCommand&)
{
	CProfiler::Dump();
}

static CConCommand s_profileDump(
	"profile_dump",
	ProfileDumpCommand,
	"Print the averaged frame profile");

CProfileScope::CProfileScope(const char* pName)
{
	CProfiler::BeginScope(pName);
}

CProfileScope::~CProfileScope()
{
	CProfiler::EndScope();
}