//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "audio/AudioMixer.h"
#include "audio/Vorbis.h"
#include "utils/UtlMemory.h"
#include "utils/Utils.h"
#include "dbg.h"
#include <stdio.h>
#include <string.h>

static const SoundHandle s_InvalidSoundHandle = 0;
static const SoundInstanceHandle s_InvalidSoundInstanceHandle = 0;

STATIC_ASSERT(
	s_AudioEventCount >= s_AudioMaxChannels + s_AudioMaxSounds);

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
	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		m_ChannelFrames[i] = 0;
		m_ChannelPaused[i] = false;
		m_ChannelVolume[i] = 1.0f;
	}
}

CAudioMixer::~CAudioMixer()
{
	Shutdown();
}

void CAudioMixer::Shutdown()
{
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
	uint32 slotIndex = s_AudioMaxSounds;
	for (uint32 i = 0; i < s_AudioMaxSounds; ++i)
	{
		if (m_Sounds[i].m_State == SoundState_t::Free)
		{
			slotIndex = i;

			break;
		}
	}

	if (slotIndex == s_AudioMaxSounds)
	{
		Error("[CAudioMixer] No free sound slot for %s\n", pPath);

		return s_InvalidSoundHandle;
	}

	SoundSlot_t& slot = m_Sounds[slotIndex];
	uint32 size = 0;
	slot.m_pData = ReadSoundFile(pPath, size);
	if (!slot.m_pData)
	{
		Error("[CAudioMixer] Failed to read %s\n", pPath);

		return s_InvalidSoundHandle;
	}

	slot.m_pDecoder = OpenVorbis(slot.m_pData, size, slot.m_Sound);
	if (!slot.m_pDecoder)
	{
		Error("[CAudioMixer] Failed to decode %s\n", pPath);
		CUtlMemory::Free(slot.m_pData);
		slot.m_pData = CF_NULL;

		return s_InvalidSoundHandle;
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
			pPath);

		ReleaseSound(slot);

		return s_InvalidSoundHandle;
	}

	slot.m_DecodeStart = 0;
	slot.m_DecodedEnd = 0;
	slot.m_ZeroDecodes = 0;
	if (slot.m_RingFrameCount == 0)
	{
		DecodeSound(slot, sound.m_SampleRate / 2);
	}

	slot.m_State = SoundState_t::Loaded;

	return MakeHandle(slotIndex, slot.m_Generation);
}

void CAudioMixer::UnloadSound(SoundHandle hSound)
{
	SoundSlot_t* pSlot = GetSoundSlot(hSound);
	if (!pSlot)
	{
		return;
	}

	AudioCommand_t command;
	memset(&command, 0, sizeof(command));
	command.m_Type = AudioCommandType_t::StopSound;
	command.m_SoundIndex = GetHandleIndex(hSound);
	if (!m_Commands.Push(command))
	{
		Warning("[CAudioMixer] Command queue full, sound not unloaded\n");

		return;
	}

	pSlot->m_State = SoundState_t::Unloading;

	for (uint32 i = 0; i < s_AudioMaxChannels; ++i)
	{
		ChannelSlot_t& channel = m_Channels[i];
		if (channel.m_IsPending && channel.m_SoundIndex == command.m_SoundIndex)
		{
			channel.m_IsActive = false;
			channel.m_IsPending = false;
		}
	}
}

SoundInstanceHandle CAudioMixer::PlaySound(SoundHandle hSound, float64 seconds)
{
	SoundSlot_t* pSlot = GetSoundSlot(hSound);
	if (!pSlot)
	{
		return s_InvalidSoundInstanceHandle;
	}

	const uint32 soundIndex = GetHandleIndex(hSound);
	bool isPending = false;
	if (pSlot->m_RingFrameCount > 0 && !StopStream(soundIndex, isPending))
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

	const Sound_t& sound = pSlot->m_Sound;
	uint32 startFrame = uint32(seconds * sound.m_SampleRate);
	if (seconds <= 0.0 || startFrame >= sound.m_FrameCount)
	{
		startFrame = 0;
	}

	ChannelSlot_t& channel = m_Channels[channelIndex];
	channel.m_SampleRate = sound.m_SampleRate;
	channel.m_SoundIndex = soundIndex;
	m_ChannelFrames[channelIndex] = startFrame;
	m_ChannelPaused[channelIndex] = false;
	m_ChannelVolume[channelIndex] = 1.0f;
	if (!isPending && !StartChannel(channelIndex))
	{
		Warning("[CAudioMixer] Command queue full, sound not played\n");

		return s_InvalidSoundInstanceHandle;
	}

	channel.m_Generation++;
	channel.m_IsActive = true;
	channel.m_IsPending = isPending;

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
		channel.m_IsActive = false;
		channel.m_IsPending = false;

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
	if (!pSlot)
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
			SoundSlot_t& slot = m_Sounds[event.m_Index];
			ReleaseSound(slot);
			slot.m_Generation++;
			slot.m_State = SoundState_t::Free;
		}
	}

	for (uint32 i = 0; i < s_AudioMaxSounds; ++i)
	{
		SoundSlot_t& slot = m_Sounds[i];
		if (slot.m_State != SoundState_t::Loaded || !slot.m_pDecoder)
		{
			continue;
		}

		uint32 target = slot.m_DecodedEnd + s_AudioDecodeChunk;
		uint32 consumed = slot.m_DecodeStart;
		uint32 pendingIndex = s_AudioMaxChannels;
		bool isMixing = false;
		for (uint32 j = 0; j < s_AudioMaxChannels; ++j)
		{
			if (!m_Channels[j].m_IsActive || m_Channels[j].m_SoundIndex != i)
			{
				continue;
			}

			if (m_Channels[j].m_IsPending)
			{
				pendingIndex = j;

				continue;
			}

			consumed = m_ChannelFrames[j];
			isMixing = true;

			const uint32 lead = consumed
				+ slot.m_Sound.m_SampleRate * s_AudioDecodeLead;
			target = lead > target ? lead : target;
		}

		if (pendingIndex != s_AudioMaxChannels)
		{
			if (!isMixing && StartChannel(pendingIndex))
			{
				m_Channels[pendingIndex].m_IsPending = false;
			}

			continue;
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
			m_ChannelVolume[i],
			pOutput,
			frameCount);

		__sync_synchronize();
		m_ChannelFrames[i] = uint32(channel.m_Position >> 32);
		if (!isPlaying)
		{
			StopChannel(i);
		}
	}

	for (uint32 i = 0; i < sampleCount; ++i)
	{
		const float32 sample = pOutput[i];
		pOutput[i] = sample > 1.0f ? 1.0f : (sample < -1.0f ? -1.0f : sample);
	}
}

SoundSlot_t* CAudioMixer::GetSoundSlot(SoundHandle hSound)
{
	const uint32 soundIndex = GetHandleIndex(hSound);
	if (soundIndex >= s_AudioMaxSounds)
	{
		return CF_NULL;
	}

	SoundSlot_t& slot = m_Sounds[soundIndex];
	if (slot.m_State != SoundState_t::Loaded
		|| slot.m_Generation != GetHandleGeneration(hSound))
	{
		return CF_NULL;
	}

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

	if (end == sound.m_FrameCount && slot.m_DecodeStart == 0
		&& slot.m_RingFrameCount == 0)
	{
		CloseVorbis(slot.m_pDecoder);
		slot.m_pDecoder = CF_NULL;
		CUtlMemory::Free(slot.m_pData);
		slot.m_pData = CF_NULL;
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
			channel.m_IsActive = false;
			channel.m_IsPending = false;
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

bool CAudioMixer::StartChannel(uint32 channelIndex)
{
	const uint32 soundIndex = m_Channels[channelIndex].m_SoundIndex;
	SoundSlot_t& slot = m_Sounds[soundIndex];
	const Sound_t& sound = slot.m_Sound;
	uint32 startFrame = m_ChannelFrames[channelIndex];
	if (slot.m_pDecoder)
	{
		const bool needsSeek = slot.m_RingFrameCount > 0
			? startFrame != slot.m_DecodeStart
				|| slot.m_DecodedEnd - startFrame > slot.m_RingFrameCount
			: startFrame < slot.m_DecodeStart
				|| startFrame > slot.m_DecodedEnd;
		if (needsSeek)
		{
			if (!SeekVorbis(slot.m_pDecoder, startFrame))
			{
				Warning(
					"[CAudioMixer] Vorbis seek failed, "
					"starting from the beginning\n");
				SeekVorbis(slot.m_pDecoder, 0);
				startFrame = 0;
				m_ChannelFrames[channelIndex] = 0;
			}

			slot.m_DecodeStart = startFrame;
			slot.m_DecodedEnd = startFrame;
		}

		uint32 prefill = sound.m_SampleRate / 2;
		if (slot.m_RingFrameCount > 0)
		{
			const uint32 buffered = slot.m_DecodedEnd - startFrame;
			prefill = buffered < prefill ? prefill - buffered : 0;
		}

		slot.m_ZeroDecodes = 0;
		DecodeSound(slot, prefill);
	}

	AudioCommand_t command;
	command.m_pSamples = sound.m_pSamples;
	command.m_Step = (uint64(sound.m_SampleRate) << 32) / s_AudioSampleRate;
	command.m_FrameCount = sound.m_FrameCount;
	command.m_BufferMask = slot.m_RingFrameCount - 1;
	command.m_StartFrame = startFrame;
	command.m_SoundIndex = soundIndex;
	command.m_ChannelIndex = channelIndex;
	command.m_ChannelCount = sound.m_ChannelCount;
	command.m_Type = AudioCommandType_t::Play;

	return m_Commands.Push(command);
}

bool CAudioMixer::MixChannel(
	MixerChannel_t& channel,
	uint32 decodedEnd,
	float32 volume,
	float32* pOutput,
	uint32 frameCount)
{
	const float32 sampleScale = volume / 32768.0f;
	const float32 fractionScale = 1.0f / 4294967296.0f;
	const uint64 endPosition = uint64(channel.m_FrameCount) << 32;
	const uint32 lastFrame = channel.m_FrameCount - 1;
	const uint32 bufferMask = channel.m_BufferMask;
	const int16* pSamples = channel.m_pSamples;
	uint64 position = channel.m_Position;

	for (uint32 i = 0; i < frameCount; ++i)
	{
		if (position >= endPosition)
		{
			channel.m_Position = position;

			return false;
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

		pOutput[i * 2] += left;
		pOutput[i * 2 + 1] += right;
		position += channel.m_Step;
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