//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "audio/AudioMixer.h"
#include "audio/Vorbis.h"
#include "config/ConfigVar.h"
#include "mathsfury/Maths.h"
#include "utils/UtlMemory.h"
#include "utils/Utils.h"
#include "dbg.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const SoundHandle s_InvalidSoundHandle = 0;
static const SoundInstanceHandle s_InvalidSoundInstanceHandle = 0;

static const float32 s_MinSoundPitch = 0.05f;
static const float32 s_MaxSoundPitch = 8.0f;

static CConfigVar s_audioSpatialAttenuation(
	"audio_spatial_attenuation",
	0.1f,
	ConfigVarArchive,
	0.0f,
	10.0f);

STATIC_ASSERT(
	s_AudioEventCount >= s_AudioMaxChannels + s_AudioMaxSounds);
STATIC_ASSERT(s_AudioMaxSounds <= s_AudioLoadQueueSize);

static float32 ClampSoundPitch(float32 pitch)
{
	if (pitch != pitch)
	{
		return 1.0f;
	}

	if (pitch < s_MinSoundPitch)
	{
		return s_MinSoundPitch;
	}

	return pitch > s_MaxSoundPitch ? s_MaxSoundPitch : pitch;
}

static uint32 MakeHandle(uint32 index, uint16 generation)
{
	return (uint32(generation) << 16) | (index + 1);
}

static uint32 GetHandleIndex(uint32 handle)
{
	return (handle & 0xFFFF) - 1;
}

static uint16 GetHandleGeneration(uint32 handle)
{
	return uint16(handle >> 16);
}

static uint32 GetStartFrame(const Sound_t& sound, float64 seconds)
{
	const uint32 startFrame = uint32(seconds * sound.m_SampleRate);
	if (seconds <= 0.0 || startFrame >= sound.m_FrameCount)
	{
		return 0;
	}

	return startFrame;
}

static bool IsSeekNeeded(const SoundSlot_t& slot, uint32 startFrame)
{
	return slot.m_RingFrameCount > 0
		&& (startFrame != slot.m_DecodeStart
			|| slot.m_DecodedEnd - startFrame > slot.m_RingFrameCount);
}

static uint32 GetPrefillEnd(
	const Sound_t& sound,
	uint32 startFrame,
	uint32 frameCount)
{
	const uint32 remaining = sound.m_FrameCount - startFrame;

	return startFrame + (frameCount < remaining ? frameCount : remaining);
}

static bool IsPrefilled(
	const SoundSlot_t& slot,
	uint32 startFrame,
	uint32 frameCount)
{
	return !IsSeekNeeded(slot, startFrame)
		&& slot.m_DecodedEnd
			>= GetPrefillEnd(slot.m_Sound, startFrame, frameCount);
}

static void DeactivateChannel(ChannelSlot_t& channel)
{
	channel.m_IsActive = false;
	channel.m_IsPending = false;
	channel.m_IsAwaitingLoad = false;
}

static uint8* ReadSoundFile(const char* pPath, uint32& outSize)
{
	const CFixedString fullPath = CUtils::GetFullPath(CFixedString(pPath));
	FILE* pFile = fopen(fullPath.c_str(), "rb");
	if (!pFile)
	{
		return CF_NULL;
	}

	fseek(pFile, 0, SEEK_END);
	const long size = ftell(pFile);
	fseek(pFile, 0, SEEK_SET);

	uint8* pData = size > 0
		? static_cast<uint8*>(CUtlMemory::Alloc(size))
		: CF_NULL;
	if (pData && fread(pData, 1, size_t(size), pFile) != size_t(size))
	{
		CUtlMemory::Free(pData);
		pData = CF_NULL;
	}

	fclose(pFile);
	outSize = uint32(size);

	return pData;
}

CAudioMixer::CAudioMixer()
{
	memset(m_MixerChannels, 0, sizeof(m_MixerChannels));
	memset(m_Channels, 0, sizeof(m_Channels));
	m_ListenerPosition = CVector3(0.0f, 0.0f, 0.0f);
	m_ListenerForward = CVector3(0.0f, 0.0f, -1.0f);
	m_MasterVolume = 1.0f;
	for (uint32 i = 0; i < s_AudioBusCount; ++i)
	{
		m_BusVolumes[i] = 1.0f;
	}

	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		m_ChannelFrames[i] = 0;
		m_ChannelPaused[i] = false;
		m_ChannelVolume[i] = 1.0f;
		m_ChannelLooping[i] = false;
		m_ChannelPitch[i] = 1.0f;
		m_ChannelSpatial[i] = false;
		m_ChannelSpatialLeft[i] = 1.0f;
		m_ChannelSpatialRight[i] = 1.0f;
		m_ChannelPositions[i] = CVector3(0.0f, 0.0f, 0.0f);
	}
}

CAudioMixer::~CAudioMixer()
{
	Shutdown();
}

void CAudioMixer::Init()
{
	if (!m_Loader.Start(RunJob, this))
	{
		Warning("[CAudioMixer] Sounds will load on the calling thread\n");
	}
}

void CAudioMixer::Shutdown()
{
	m_Loader.Stop();

	for (uint32 i = 0; i < s_AudioMaxSounds; ++i)
	{
		SoundSlot_t& slot = m_Sounds[i];
		if (slot.m_State != SoundState_t::Free)
		{
			ReleaseSound(slot);
			slot.m_State = SoundState_t::Free;
		}
	}

	memset(m_MixerChannels, 0, sizeof(m_MixerChannels));
	memset(m_Channels, 0, sizeof(m_Channels));
}

SoundHandle CAudioMixer::LoadSound(const char* pPath)
{
	const uint32 slotIndex = ReserveSound(pPath);
	if (slotIndex == s_AudioMaxSounds)
	{
		return s_InvalidSoundHandle;
	}

	SoundSlot_t& slot = m_Sounds[slotIndex];
	if (!LoadSlot(slot))
	{
		slot.m_State = SoundState_t::Free;

		return s_InvalidSoundHandle;
	}

	slot.m_State = SoundState_t::Loaded;

	return MakeHandle(slotIndex, slot.m_Generation);
}

SoundHandle CAudioMixer::LoadSoundAsync(const char* pPath)
{
	const uint32 slotIndex = ReserveSound(pPath);
	if (slotIndex == s_AudioMaxSounds)
	{
		return s_InvalidSoundHandle;
	}

	if (!m_Loader.Push(slotIndex))
	{
		RunJob(this, slotIndex);
	}

	return MakeHandle(slotIndex, m_Sounds[slotIndex].m_Generation);
}

SoundLoadState_t::Enum CAudioMixer::GetSoundLoadState(SoundHandle hSound)
{
	const SoundSlot_t* pSlot = FindSoundSlot(hSound);
	if (!pSlot)
	{
		return SoundLoadState_t::Unloaded;
	}

	const uint8 state = pSlot->m_State;
	if (state == SoundState_t::Loading)
	{
		return SoundLoadState_t::Loading;
	}

	if (state == SoundState_t::Loaded || state == SoundState_t::Prefilling)
	{
		return SoundLoadState_t::Loaded;
	}

	if (state == SoundState_t::Failed)
	{
		return SoundLoadState_t::Failed;
	}

	return SoundLoadState_t::Unloaded;
}

void CAudioMixer::UnloadSound(SoundHandle hSound)
{
	SoundSlot_t* pSlot = FindSoundSlot(hSound);
	if (!pSlot)
	{
		return;
	}

	const uint8 state = pSlot->m_State;
	if (state == SoundState_t::Unloading)
	{
		return;
	}

	const uint32 soundIndex = GetHandleIndex(hSound);
	if (state == SoundState_t::Loaded)
	{
		AudioCommand_t command;
		memset(&command, 0, sizeof(command));
		command.m_Type = AudioCommandType_t::StopSound;
		command.m_SoundIndex = soundIndex;
		if (!m_Commands.Push(command))
		{
			Warning("[CAudioMixer] Command queue full, sound not unloaded\n");

			return;
		}

		pSlot->m_State = SoundState_t::Unloading;
	}
	else if (state == SoundState_t::Loading
		|| state == SoundState_t::Prefilling)
	{
		pSlot->m_IsUnloadRequested = true;
	}
	else
	{
		FreeSound(*pSlot);
	}

	CancelPendingChannels(soundIndex);
}

SoundInstanceHandle CAudioMixer::PlaySound(SoundHandle hSound, float64 seconds)
{
	SoundSlot_t* pSlot = FindSoundSlot(hSound);
	if (!pSlot)
	{
		return s_InvalidSoundInstanceHandle;
	}

	const uint8 state = pSlot->m_State;
	const bool isLoading = state == SoundState_t::Loading;
	const bool isPrefilling = state == SoundState_t::Prefilling;
	if (!isLoading && !isPrefilling && state != SoundState_t::Loaded)
	{
		return s_InvalidSoundInstanceHandle;
	}

	__sync_synchronize();

	const uint32 soundIndex = GetHandleIndex(hSound);
	bool isPending = isLoading || isPrefilling;
	if ((isLoading || pSlot->m_RingFrameCount > 0)
		&& !StopStream(soundIndex, isPending))
	{
		Warning("[CAudioMixer] Command queue full, sound not played\n");

		return s_InvalidSoundInstanceHandle;
	}

	uint32 channelIndex = s_AudioMaxChannels;
	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		if (!m_Channels[i].m_IsActive)
		{
			channelIndex = i;

			break;
		}
	}

	if (channelIndex == s_AudioMaxChannels)
	{
		Warning("[CAudioMixer] No free channel\n");

		return s_InvalidSoundInstanceHandle;
	}

	uint32 startFrame = 0;
	uint32 sampleRate = 0;
	if (!isLoading)
	{
		startFrame = GetStartFrame(pSlot->m_Sound, seconds);
		sampleRate = pSlot->m_Sound.m_SampleRate;
	}

	ChannelSlot_t& channel = m_Channels[channelIndex];
	channel.m_StartSeconds = seconds;
	channel.m_SampleRate = sampleRate;
	channel.m_SoundIndex = soundIndex;
	m_ChannelFrames[channelIndex] = startFrame;
	m_ChannelPaused[channelIndex] = false;
	m_ChannelVolume[channelIndex] = 1.0f;
	m_ChannelLooping[channelIndex] = false;
	m_ChannelPitch[channelIndex] = 1.0f;
	m_ChannelSpatial[channelIndex] = false;
	m_ChannelSpatialLeft[channelIndex] = 1.0f;
	m_ChannelSpatialRight[channelIndex] = 1.0f;
	m_ChannelPositions[channelIndex] = CVector3(0.0f, 0.0f, 0.0f);
	if (!isPending)
	{
		if (!PrepareChannel(channelIndex))
		{
			isPending = true;
		}
		else if (!StartChannel(channelIndex))
		{
			Warning("[CAudioMixer] Command queue full, sound not played\n");

			return s_InvalidSoundInstanceHandle;
		}
	}

	channel.m_Generation++;
	channel.m_IsActive = true;
	channel.m_IsPending = isPending;
	channel.m_IsAwaitingLoad = isLoading;

	return MakeHandle(channelIndex, channel.m_Generation);
}

void CAudioMixer::StopSound(SoundInstanceHandle hInstance)
{
	if (!GetChannelSlot(hInstance))
	{
		return;
	}

	const uint32 channelIndex = GetHandleIndex(hInstance);
	ChannelSlot_t& channel = m_Channels[channelIndex];
	if (channel.m_IsPending)
	{
		DeactivateChannel(channel);

		return;
	}

	if (!PushStop(channelIndex))
	{
		Warning("[CAudioMixer] Command queue full, sound not stopped\n");
	}
}

bool CAudioMixer::IsSoundPlaying(SoundInstanceHandle hInstance) const
{
	return GetChannelSlot(hInstance) != CF_NULL;
}

float64 CAudioMixer::GetSoundTime(SoundInstanceHandle hInstance) const
{
	const ChannelSlot_t* pSlot = GetChannelSlot(hInstance);
	if (!pSlot || pSlot->m_SampleRate == 0)
	{
		return 0.0;
	}

	const uint32 frame = m_ChannelFrames[GetHandleIndex(hInstance)];

	return float64(frame) / float64(pSlot->m_SampleRate);
}

void CAudioMixer::SetSoundPaused(SoundInstanceHandle hInstance, bool isPaused)
{
	if (!GetChannelSlot(hInstance))
	{
		return;
	}

	m_ChannelPaused[GetHandleIndex(hInstance)] = isPaused;
}

void CAudioMixer::SetSoundVolume(SoundInstanceHandle hInstance, float32 volume)
{
	if (!GetChannelSlot(hInstance))
	{
		return;
	}

	m_ChannelVolume[GetHandleIndex(hInstance)] = volume;
}

void CAudioMixer::SetMasterVolume(float32 volume)
{
	m_MasterVolume = volume < 0.0f ? 0.0f : volume;
}

float32 CAudioMixer::GetMasterVolume()
{
	return m_MasterVolume;
}

void CAudioMixer::SetBusVolume(int32 bus, float32 volume)
{
	if (bus < 0 || bus >= int32(s_AudioBusCount))
	{
		WarningOnce("[CAudioMixer] Invalid bus %d\n", bus);

		return;
	}

	m_BusVolumes[bus] = volume < 0.0f ? 0.0f : volume;
}

float32 CAudioMixer::GetBusVolume(int32 bus)
{
	if (bus < 0 || bus >= int32(s_AudioBusCount))
	{
		WarningOnce("[CAudioMixer] Invalid bus %d\n", bus);

		return 1.0f;
	}

	return m_BusVolumes[bus];
}

void CAudioMixer::SetSoundBus(SoundHandle hSound, int32 bus)
{
	SoundSlot_t* pSlot = FindSoundSlot(hSound);
	if (!pSlot)
	{
		return;
	}

	if (bus < 0 || bus >= int32(s_AudioBusCount))
	{
		WarningOnce("[CAudioMixer] Invalid bus %d\n", bus);

		return;
	}

	pSlot->m_Bus = uint8(bus);
}

int32 CAudioMixer::GetSoundBus(SoundHandle hSound)
{
	SoundSlot_t* pSlot = FindSoundSlot(hSound);

	return pSlot ? int32(pSlot->m_Bus) : 0;
}

void CAudioMixer::SetSoundLooping(SoundInstanceHandle hInstance, bool isLooping)
{
	if (!GetChannelSlot(hInstance))
	{
		return;
	}

	m_ChannelLooping[GetHandleIndex(hInstance)] = isLooping;
}

bool CAudioMixer::GetSoundLooping(SoundInstanceHandle hInstance)
{
	if (!GetChannelSlot(hInstance))
	{
		return false;
	}

	return m_ChannelLooping[GetHandleIndex(hInstance)];
}

void CAudioMixer::SetListenerPosition(const CVector3& position)
{
	m_ListenerPosition = position;
}

CVector3 CAudioMixer::GetListenerPosition()
{
	return m_ListenerPosition;
}

void CAudioMixer::SetListenerForward(const CVector3& forward)
{
	m_ListenerForward = forward;
}

CVector3 CAudioMixer::GetListenerForward()
{
	return m_ListenerForward;
}

void CAudioMixer::SetSoundPosition(
	SoundInstanceHandle hInstance,
	const CVector3& position)
{
	if (!GetChannelSlot(hInstance))
	{
		return;
	}

	const uint32 channelIndex = GetHandleIndex(hInstance);
	m_ChannelPositions[channelIndex] = position;
	m_ChannelSpatial[channelIndex] = true;
}

CVector3 CAudioMixer::GetSoundPosition(SoundInstanceHandle hInstance)
{
	if (!GetChannelSlot(hInstance))
	{
		return CVector3(0.0f, 0.0f, 0.0f);
	}

	return m_ChannelPositions[GetHandleIndex(hInstance)];
}

void CAudioMixer::SetSoundPitch(SoundInstanceHandle hInstance, float32 pitch)
{
	if (!GetChannelSlot(hInstance))
	{
		return;
	}

	m_ChannelPitch[GetHandleIndex(hInstance)] = ClampSoundPitch(pitch);
}

float32 CAudioMixer::GetSoundPitch(SoundInstanceHandle hInstance)
{
	if (!GetChannelSlot(hInstance))
	{
		return 1.0f;
	}

	return m_ChannelPitch[GetHandleIndex(hInstance)];
}

void CAudioMixer::Update()
{
	AudioEvent_t event;
	while (m_Events.Pop(event))
	{
		if (event.m_Type == AudioEventType_t::ChannelFinished)
		{
			m_Channels[event.m_Index].m_IsActive = false;
		}
		else
		{
			FreeSound(m_Sounds[event.m_Index]);
		}
	}

	UpdatePendingChannels();

	for (uint32 i = 0; i < s_AudioMaxSounds; ++i)
	{
		SoundSlot_t& slot = m_Sounds[i];
		const uint8 state = slot.m_State;
		if (slot.m_IsUnloadRequested
			&& (state == SoundState_t::Loaded
				|| state == SoundState_t::Failed))
		{
			__sync_synchronize();
			FreeSound(slot);

			continue;
		}

		if (state != SoundState_t::Loaded)
		{
			continue;
		}

		__sync_synchronize();
		if (!slot.m_pDecoder)
		{
			continue;
		}

		uint32 target = slot.m_DecodedEnd + s_AudioDecodeChunk;
		uint32 consumed = slot.m_DecodeStart;
		for (uint32 j = 0; j < s_AudioMaxChannels; ++j)
		{
			if (!m_Channels[j].m_IsActive || m_Channels[j].m_IsPending
				|| m_Channels[j].m_SoundIndex != i)
			{
				continue;
			}

			consumed = m_ChannelFrames[j];

			const uint32 lead = consumed
				+ slot.m_Sound.m_SampleRate * s_AudioDecodeLead;
			target = lead > target ? lead : target;
		}

		if (slot.m_RingFrameCount > 0)
		{
			__sync_synchronize();

			const uint32 limit = consumed + slot.m_RingFrameCount;
			target = limit < target ? limit : target;
		}

		if (target > slot.m_DecodedEnd)
		{
			DecodeSound(slot, target - slot.m_DecodedEnd);
		}
	}

	UpdateSpatialChannels();
}

void CAudioMixer::UpdateSpatialChannels()
{
	CVector3 forward = m_ListenerForward;
	const float32 forwardLength = forward.Length();
	if (!(forwardLength > 0.0f))
	{
		forward = CVector3(0.0f, 0.0f, -1.0f);
	}
	else
	{
		forward = forward / forwardLength;
	}

	CVector3 right = forward.Cross(CVector3(0.0f, 1.0f, 0.0f));
	float32 rightLength = right.Length();
	if (!(rightLength > 0.0001f))
	{
		right = forward.Cross(CVector3(0.0f, 0.0f, 1.0f));
		rightLength = right.Length();
	}

	if (!(rightLength > 0.0f))
	{
		right = CVector3(1.0f, 0.0f, 0.0f);
	}
	else
	{
		right = right / rightLength;
	}

	float32 attenuation = s_audioSpatialAttenuation.GetFloat();
	if (!(attenuation > 0.0f))
	{
		attenuation = 0.0f;
	}

	const float32 panScale = CMaths::PI * 0.25f;
	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		if (!m_ChannelSpatial[i] || !m_Channels[i].m_IsActive)
		{
			m_ChannelSpatialLeft[i] = 1.0f;
			m_ChannelSpatialRight[i] = 1.0f;

			continue;
		}

		const CVector3 relative =
			m_ChannelPositions[i] - m_ListenerPosition;
		const float32 distance = relative.Length();
		if (!(distance >= 0.0f))
		{
			m_ChannelSpatialLeft[i] = 1.0f;
			m_ChannelSpatialRight[i] = 1.0f;

			continue;
		}

		const float32 distanceGain = 1.0f / (1.0f + distance * attenuation);
		float32 pan = 0.0f;
		if (distance > 0.0f)
		{
			pan = (relative / distance).Dot(right);
			if (!(pan == pan))
			{
				pan = 0.0f;
			}
			else if (pan < -1.0f)
			{
				pan = -1.0f;
			}
			else if (pan > 1.0f)
			{
				pan = 1.0f;
			}
		}

		const float32 angle = (pan + 1.0f) * panScale;
		m_ChannelSpatialLeft[i] = distanceGain * cosf(angle);
		m_ChannelSpatialRight[i] = distanceGain * sinf(angle);
	}
}

void CAudioMixer::Mix(float32* pOutput, uint32 frameCount)
{
	ProcessCommands();

	const uint32 sampleCount = frameCount * s_AudioOutputChannelCount;
	memset(pOutput, 0, sampleCount * sizeof(float32));

	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		MixerChannel_t& channel = m_MixerChannels[i];
		if (!channel.m_IsPlaying || m_ChannelPaused[i])
		{
			continue;
		}

		const uint32 decodedEnd = m_Sounds[channel.m_SoundIndex].m_DecodedEnd;
		__sync_synchronize();

		const bool isPlaying = MixChannel(
			channel,
			decodedEnd,
			m_ChannelVolume[i] * m_BusVolumes[channel.m_Bus],
			m_ChannelLooping[i],
			m_ChannelPitch[i],
			m_ChannelSpatialLeft[i],
			m_ChannelSpatialRight[i],
			pOutput,
			frameCount);

		__sync_synchronize();
		m_ChannelFrames[i] = uint32(channel.m_Position >> 32);
		if (!isPlaying)
		{
			StopChannel(i);
		}
	}

	const float32 masterVolume = m_MasterVolume;
	for (uint32 i = 0; i < sampleCount; ++i)
	{
		const float32 sample = pOutput[i] * masterVolume;
		pOutput[i] = sample > 1.0f ? 1.0f : (sample < -1.0f ? -1.0f : sample);
	}
}

SoundSlot_t* CAudioMixer::FindSoundSlot(SoundHandle hSound)
{
	const uint32 soundIndex = GetHandleIndex(hSound);
	if (soundIndex >= s_AudioMaxSounds)
	{
		return CF_NULL;
	}

	SoundSlot_t& slot = m_Sounds[soundIndex];
	if (slot.m_State == SoundState_t::Free || slot.m_IsUnloadRequested
		|| slot.m_Generation != GetHandleGeneration(hSound))
	{
		return CF_NULL;
	}

	__sync_synchronize();

	return &slot;
}

const ChannelSlot_t* CAudioMixer::GetChannelSlot(
	SoundInstanceHandle hInstance) const
{
	const uint32 channelIndex = GetHandleIndex(hInstance);
	if (channelIndex >= s_AudioMaxChannels)
	{
		return CF_NULL;
	}

	const ChannelSlot_t& slot = m_Channels[channelIndex];
	if (!slot.m_IsActive
		|| slot.m_Generation != GetHandleGeneration(hInstance))
	{
		return CF_NULL;
	}

	return &slot;
}

uint32 CAudioMixer::ReserveSound(const char* pPath)
{
	const size_t length = strlen(pPath);
	if (length >= s_AudioMaxPath)
	{
		Error("[CAudioMixer] Path too long: %s\n", pPath);

		return s_AudioMaxSounds;
	}

	for (uint32 i = 0; i < s_AudioMaxSounds; ++i)
	{
		SoundSlot_t& slot = m_Sounds[i];
		if (slot.m_State != SoundState_t::Free)
		{
			continue;
		}

		memcpy(slot.m_Path, pPath, length + 1);
		slot.m_IsUnloadRequested = false;
		slot.m_Bus = 0;
		slot.m_State = SoundState_t::Loading;

		return i;
	}

	Error("[CAudioMixer] No free sound slot for %s\n", pPath);

	return s_AudioMaxSounds;
}

void CAudioMixer::DecodeSound(SoundSlot_t& slot, uint32 frameCount)
{
	Sound_t& sound = slot.m_Sound;
	uint32 end = slot.m_DecodedEnd;
	uint32 last = end + frameCount;
	if (last > sound.m_FrameCount)
	{
		last = sound.m_FrameCount;
	}

	const uint32 bufferMask = slot.m_RingFrameCount - 1;
	while (end < last)
	{
		const uint32 offset = end & bufferMask;
		uint32 count = last - end < s_AudioDecodeChunk
			? last - end
			: s_AudioDecodeChunk;
		if (slot.m_RingFrameCount > 0 && count > slot.m_RingFrameCount - offset)
		{
			count = slot.m_RingFrameCount - offset;
		}

		int16* pSamples = sound.m_pSamples + offset * sound.m_ChannelCount;
		const uint32 decoded = DecodeVorbis(
			slot.m_pDecoder,
			pSamples,
			sound.m_ChannelCount,
			count);
		if (decoded == 0)
		{
			if (slot.m_ZeroDecodes < 4)
			{
				slot.m_ZeroDecodes++;

				break;
			}

			const uint32 remaining = slot.m_RingFrameCount > 0
				? count
				: sound.m_FrameCount - end;
			memset(
				pSamples,
				0,
				remaining * sound.m_ChannelCount * sizeof(int16));
			end += remaining;

			continue;
		}

		slot.m_ZeroDecodes = 0;
		end += decoded;
	}

	__sync_synchronize();
	slot.m_DecodedEnd = end;

	if (end == sound.m_FrameCount && slot.m_RingFrameCount == 0)
	{
		CloseVorbis(slot.m_pDecoder);
		slot.m_pDecoder = CF_NULL;
		CUtlMemory::Free(slot.m_pData);
		slot.m_pData = CF_NULL;
	}
}

void CAudioMixer::PrefillSound(
	SoundSlot_t& slot,
	uint32 startFrame,
	uint32 frameCount)
{
	if (!slot.m_pDecoder)
	{
		return;
	}

	uint32 frame = startFrame;
	if (IsSeekNeeded(slot, frame))
	{
		if (!SeekVorbis(slot.m_pDecoder, frame))
		{
			Warning(
				"[CAudioMixer] Vorbis seek failed, "
				"starting from the beginning\n");
			SeekVorbis(slot.m_pDecoder, 0);
			slot.m_UnseekableFrame = frame;
			frame = 0;
		}

		slot.m_DecodeStart = frame;
		slot.m_DecodedEnd = frame;
	}

	const uint32 end = GetPrefillEnd(slot.m_Sound, frame, frameCount);
	slot.m_ZeroDecodes = 0;
	while (slot.m_DecodedEnd < end)
	{
		DecodeSound(slot, end - slot.m_DecodedEnd);
	}
}

void CAudioMixer::ReleaseSound(SoundSlot_t& slot)
{
	if (slot.m_pDecoder)
	{
		CloseVorbis(slot.m_pDecoder);
		slot.m_pDecoder = CF_NULL;
	}

	CUtlMemory::Free(slot.m_pData);
	slot.m_pData = CF_NULL;
	CUtlMemory::Free(slot.m_Sound.m_pSamples);
	slot.m_Sound = Sound_t();
	slot.m_RingFrameCount = 0;
	slot.m_DecodeStart = 0;
	slot.m_DecodedEnd = 0;
	slot.m_UnseekableFrame = 0;
}

void CAudioMixer::FreeSound(SoundSlot_t& slot)
{
	ReleaseSound(slot);
	slot.m_IsUnloadRequested = false;
	slot.m_Generation++;
	slot.m_State = SoundState_t::Free;
}

bool CAudioMixer::LoadSlot(SoundSlot_t& slot)
{
	uint32 size = 0;
	slot.m_pData = ReadSoundFile(slot.m_Path, size);
	if (!slot.m_pData)
	{
		Error("[CAudioMixer] Failed to read %s\n", slot.m_Path);

		return false;
	}

	slot.m_pDecoder = OpenVorbis(slot.m_pData, size, slot.m_Sound);
	if (!slot.m_pDecoder)
	{
		Error("[CAudioMixer] Failed to decode %s\n", slot.m_Path);
		ReleaseSound(slot);

		return false;
	}

	Sound_t& sound = slot.m_Sound;
	uint32 bufferFrameCount = sound.m_FrameCount;
	slot.m_RingFrameCount = 0;
	if (sound.m_FrameCount > sound.m_SampleRate * s_AudioStreamThreshold)
	{
		slot.m_RingFrameCount = 1;
		while (slot.m_RingFrameCount
			< sound.m_SampleRate * s_AudioStreamBuffer)
		{
			slot.m_RingFrameCount <<= 1;
		}

		bufferFrameCount = slot.m_RingFrameCount;
	}

	const uint32 sampleCount = bufferFrameCount * sound.m_ChannelCount;
	sound.m_pSamples = static_cast<int16*>(
		CUtlMemory::Alloc(sampleCount * sizeof(int16)));
	if (!sound.m_pSamples)
	{
		Error(
			"[CAudioMixer] Failed to allocate %u samples for %s\n",
			sampleCount,
			slot.m_Path);
		ReleaseSound(slot);

		return false;
	}

	slot.m_DecodeStart = 0;
	slot.m_DecodedEnd = 0;
	slot.m_ZeroDecodes = 0;
	if (slot.m_RingFrameCount == 0)
	{
		DecodeSound(slot, sound.m_SampleRate / 2);
	}

	return true;
}

void CAudioMixer::RunJob(void* pContext, uint32 soundIndex)
{
	CAudioMixer* pMixer = static_cast<CAudioMixer*>(pContext);
	SoundSlot_t& slot = pMixer->m_Sounds[soundIndex];

	const bool isPrefill = slot.m_State == SoundState_t::Prefilling;
	const bool isLoaded = isPrefill
		|| (!slot.m_IsUnloadRequested && pMixer->LoadSlot(slot));
	if (isLoaded && !slot.m_IsUnloadRequested)
	{
		const uint32 startFrame = isPrefill ? slot.m_PrefillFrame : 0;
		pMixer->PrefillSound(
			slot,
			startFrame,
			slot.m_Sound.m_SampleRate * s_AudioDecodeLead);
	}

	__sync_synchronize();
	slot.m_State = isLoaded ? SoundState_t::Loaded : SoundState_t::Failed;
}

void CAudioMixer::PushPrefill(uint32 soundIndex, uint32 startFrame)
{
	SoundSlot_t& slot = m_Sounds[soundIndex];
	slot.m_PrefillFrame = startFrame;
	slot.m_State = SoundState_t::Prefilling;
	if (!m_Loader.Push(soundIndex))
	{
		RunJob(this, soundIndex);
	}
}

void CAudioMixer::CancelPendingChannels(uint32 soundIndex)
{
	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		ChannelSlot_t& channel = m_Channels[i];
		if (channel.m_IsPending && channel.m_SoundIndex == soundIndex)
		{
			DeactivateChannel(channel);
		}
	}
}

bool CAudioMixer::PushStop(uint32 channelIndex)
{
	AudioCommand_t command;
	memset(&command, 0, sizeof(command));
	command.m_Type = AudioCommandType_t::Stop;
	command.m_ChannelIndex = channelIndex;

	return m_Commands.Push(command);
}

bool CAudioMixer::StopStream(uint32 soundIndex, bool& outIsStopping)
{
	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		ChannelSlot_t& channel = m_Channels[i];
		if (!channel.m_IsActive || channel.m_SoundIndex != soundIndex)
		{
			continue;
		}

		if (channel.m_IsPending)
		{
			DeactivateChannel(channel);
		}
		else
		{
			if (!PushStop(i))
			{
				return false;
			}

			outIsStopping = true;
		}
	}

	return true;
}

bool CAudioMixer::IsSoundMixing(uint32 soundIndex) const
{
	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		const ChannelSlot_t& channel = m_Channels[i];
		if (channel.m_IsActive && !channel.m_IsPending
			&& channel.m_SoundIndex == soundIndex)
		{
			return true;
		}
	}

	return false;
}

bool CAudioMixer::PrepareChannel(uint32 channelIndex)
{
	const uint32 soundIndex = m_Channels[channelIndex].m_SoundIndex;
	SoundSlot_t& slot = m_Sounds[soundIndex];
	const uint32 sampleRate = slot.m_Sound.m_SampleRate;

	if (slot.m_RingFrameCount == 0)
	{
		PrefillSound(slot, m_ChannelFrames[channelIndex], sampleRate / 2);

		return true;
	}

	if (IsSoundMixing(soundIndex))
	{
		return false;
	}

	if (m_ChannelFrames[channelIndex] == slot.m_UnseekableFrame)
	{
		m_ChannelFrames[channelIndex] = 0;
	}

	const uint32 startFrame = m_ChannelFrames[channelIndex];
	if (IsPrefilled(slot, startFrame, sampleRate * s_AudioDecodeLead))
	{
		return true;
	}

	PushPrefill(soundIndex, startFrame);

	return false;
}

bool CAudioMixer::StartChannel(uint32 channelIndex)
{
	const uint32 soundIndex = m_Channels[channelIndex].m_SoundIndex;
	const SoundSlot_t& slot = m_Sounds[soundIndex];
	const Sound_t& sound = slot.m_Sound;

	AudioCommand_t command;
	command.m_pSamples = sound.m_pSamples;
	command.m_Step = (uint64(sound.m_SampleRate) << 32) / s_AudioSampleRate;
	command.m_FrameCount = sound.m_FrameCount;
	command.m_BufferMask = slot.m_RingFrameCount - 1;
	command.m_StartFrame = m_ChannelFrames[channelIndex];
	command.m_SoundIndex = soundIndex;
	command.m_ChannelIndex = channelIndex;
	command.m_ChannelCount = sound.m_ChannelCount;
	command.m_Bus = slot.m_Bus;
	command.m_Type = AudioCommandType_t::Play;

	return m_Commands.Push(command);
}

void CAudioMixer::UpdatePendingChannels()
{
	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		ChannelSlot_t& channel = m_Channels[i];
		if (!channel.m_IsActive || !channel.m_IsPending)
		{
			continue;
		}

		const SoundSlot_t& slot = m_Sounds[channel.m_SoundIndex];
		const uint8 state = slot.m_State;
		if (state == SoundState_t::Loading
			|| state == SoundState_t::Prefilling)
		{
			continue;
		}

		if (state != SoundState_t::Loaded)
		{
			DeactivateChannel(channel);

			continue;
		}

		__sync_synchronize();
		if (channel.m_IsAwaitingLoad)
		{
			channel.m_IsAwaitingLoad = false;
			channel.m_SampleRate = slot.m_Sound.m_SampleRate;
			m_ChannelFrames[i] =
				GetStartFrame(slot.m_Sound, channel.m_StartSeconds);
		}

		if (PrepareChannel(i) && StartChannel(i))
		{
			channel.m_IsPending = false;
		}
	}
}

bool CAudioMixer::MixChannel(
	MixerChannel_t& channel,
	uint32 decodedEnd,
	float32 volume,
	bool isLooping,
	float32 pitch,
	float32 spatialLeft,
	float32 spatialRight,
	float32* pOutput,
	uint32 frameCount)
{
	const float32 sampleScale = volume / 32768.0f;
	const uint64 step = pitch == 1.0f
		? channel.m_Step
		: uint64(float64(channel.m_Step) * float64(pitch));
	const float32 fractionScale = 1.0f / 4294967296.0f;
	const uint64 endPosition = uint64(channel.m_FrameCount) << 32;
	const uint32 lastFrame = channel.m_FrameCount - 1;
	const uint32 bufferMask = channel.m_BufferMask;
	const int16* pSamples = channel.m_pSamples;
	uint64 position = channel.m_Position;
	const bool isStreaming = bufferMask != 0xFFFFFFFFu;

	for (uint32 i = 0; i < frameCount; ++i)
	{
		if (position >= endPosition)
		{
			if (!isLooping || isStreaming || channel.m_FrameCount == 0)
			{
				channel.m_Position = position;

				return false;
			}

			position %= endPosition;
		}

		const uint32 frame = uint32(position >> 32);
		const uint32 nextFrame = frame < lastFrame ? frame + 1 : frame;
		if (nextFrame >= decodedEnd)
		{
			channel.m_Position = position;

			return true;
		}

		const float32 fraction =
			float32(uint32(position & 0xFFFFFFFF)) * fractionScale;
		const uint32 index = frame & bufferMask;
		const uint32 nextIndex = nextFrame & bufferMask;

		float32 left;
		float32 right;
		if (channel.m_ChannelCount == 1)
		{
			const float32 a = float32(pSamples[index]);
			const float32 b = float32(pSamples[nextIndex]);
			left = (a + (b - a) * fraction) * sampleScale;
			right = left;
		}
		else
		{
			const float32 aLeft = float32(pSamples[index * 2]);
			const float32 aRight = float32(pSamples[index * 2 + 1]);
			const float32 bLeft = float32(pSamples[nextIndex * 2]);
			const float32 bRight = float32(pSamples[nextIndex * 2 + 1]);
			left = (aLeft + (bLeft - aLeft) * fraction) * sampleScale;
			right = (aRight + (bRight - aRight) * fraction) * sampleScale;
		}

		pOutput[i * 2] += left * spatialLeft;
		pOutput[i * 2 + 1] += right * spatialRight;
		position += step;
	}

	channel.m_Position = position;

	return true;
}

void CAudioMixer::StopChannel(uint32 channelIndex)
{
	m_MixerChannels[channelIndex].m_IsPlaying = false;

	AudioEvent_t event;
	event.m_Index = channelIndex;
	event.m_Type = AudioEventType_t::ChannelFinished;
	m_Events.Push(event);
}

void CAudioMixer::ProcessCommands()
{
	AudioCommand_t command;
	while (m_Commands.Pop(command))
	{
		if (command.m_Type == AudioCommandType_t::Play)
		{
			MixerChannel_t& channel = m_MixerChannels[command.m_ChannelIndex];
			channel.m_pSamples = command.m_pSamples;
			channel.m_Position = uint64(command.m_StartFrame) << 32;
			channel.m_Step = command.m_Step;
			channel.m_FrameCount = command.m_FrameCount;
			channel.m_BufferMask = command.m_BufferMask;
			channel.m_SoundIndex = command.m_SoundIndex;
			channel.m_ChannelCount = command.m_ChannelCount;
			channel.m_Bus = command.m_Bus;
			channel.m_IsPlaying = true;
		}
		else if (command.m_Type == AudioCommandType_t::Stop)
		{
			if (m_MixerChannels[command.m_ChannelIndex].m_IsPlaying)
			{
				StopChannel(command.m_ChannelIndex);
			}
		}
		else
		{
			for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
			{
				MixerChannel_t& channel = m_MixerChannels[i];
				if (channel.m_IsPlaying
					&& channel.m_SoundIndex == command.m_SoundIndex)
				{
					StopChannel(i);
				}
			}

			AudioEvent_t event;
			event.m_Index = command.m_SoundIndex;
			event.m_Type = AudioEventType_t::SoundReleased;
			m_Events.Push(event);
		}
	}
}