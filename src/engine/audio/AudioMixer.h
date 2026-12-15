//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef AUDIO_MIXER_H
#define AUDIO_MIXER_H

#pragma once

#include "audio/Audio.h"
#include "audio/AudioLoader.h"
#include "audio/AudioQueue.h"
#include "audio/Sound.h"
#include "mathsfury/Vector3.h"
#include <string.h>

static const uint32 s_AudioSampleRate = 48000;
static const uint32 s_AudioOutputChannelCount = 2;
static const uint32 s_AudioMaxSounds = 128;
static const uint32 s_AudioMaxChannels = 32;
static const uint32 s_AudioMaxPath = 256;
static const uint32 s_AudioCommandCount = 256;
static const uint32 s_AudioEventCount = 256;
static const uint32 s_AudioDecodeChunk = 4096;
static const uint32 s_AudioDecodeLead = 2;
static const uint32 s_AudioStreamThreshold = 10;
static const uint32 s_AudioStreamBuffer = 4;
static const uint32 s_AudioBusCount = 4;

struct stb_vorbis;

struct AudioCommandType_t
{
	enum Enum
	{
		Play,
		Stop,
		StopSound
	};
};

struct AudioCommand_t
{
	const int16* m_pSamples;
	uint64 m_Step;
	uint32 m_FrameCount;
	uint32 m_BufferMask;
	uint32 m_StartFrame;
	uint32 m_SoundIndex;
	uint32 m_ChannelIndex;
	uint16 m_ChannelCount;
	uint8 m_Bus;
	uint8 m_Type;
};

struct AudioEventType_t
{
	enum Enum
	{
		ChannelFinished,
		SoundReleased
	};
};

struct AudioEvent_t
{
	uint32 m_Index;
	uint8 m_Type;
};

struct SoundState_t
{
	enum Enum
	{
		Free,
		Loading,
		Loaded,
		Prefilling,
		Failed,
		Unloading
	};
};

struct SoundSlot_t
{
	char m_Path[s_AudioMaxPath];
	Sound_t m_Sound;
	stb_vorbis* m_pDecoder;
	uint8* m_pData;
	uint32 m_RingFrameCount;
	uint32 m_DecodeStart;
	volatile uint32 m_DecodedEnd;
	uint32 m_PrefillFrame;
	uint32 m_UnseekableFrame;
	uint16 m_Generation;
	volatile uint8 m_State;
	uint8 m_ZeroDecodes;
	volatile bool m_IsUnloadRequested;
	uint8 m_Bus;

	SoundSlot_t() :
		m_pDecoder(CF_NULL),
		m_pData(CF_NULL),
		m_RingFrameCount(0),
		m_DecodeStart(0),
		m_DecodedEnd(0),
		m_PrefillFrame(0),
		m_UnseekableFrame(0),
		m_Generation(0),
		m_State(SoundState_t::Free),
		m_ZeroDecodes(0),
		m_IsUnloadRequested(false),
		m_Bus(0)
	{
		memset(m_Path, 0, sizeof(m_Path));
	}
};

struct ChannelSlot_t
{
	float64 m_StartSeconds;
	uint32 m_SampleRate;
	uint32 m_SoundIndex;
	uint16 m_Generation;
	bool m_IsActive;
	bool m_IsPending;
	bool m_IsAwaitingLoad;
};

struct MixerChannel_t
{
	const int16* m_pSamples;
	uint64 m_Position;
	uint64 m_Step;
	uint32 m_FrameCount;
	uint32 m_BufferMask;
	uint32 m_SoundIndex;
	uint16 m_ChannelCount;
	uint8 m_Bus;
	bool m_IsPlaying;
};

class CAudioMixer
{
public:
	CAudioMixer();
	~CAudioMixer();

	void Init();
	void Shutdown();

	SoundHandle LoadSound(const char* pPath);
	SoundHandle LoadSoundAsync(const char* pPath);
	SoundLoadState_t::Enum GetSoundLoadState(SoundHandle hSound);
	void UnloadSound(SoundHandle hSound);
	SoundInstanceHandle PlaySound(SoundHandle hSound, float64 seconds);
	void StopSound(SoundInstanceHandle hInstance);
	bool IsSoundPlaying(SoundInstanceHandle hInstance) const;
	float64 GetSoundTime(SoundInstanceHandle hInstance) const;
	void SetSoundPaused(SoundInstanceHandle hInstance, bool isPaused);
	void SetSoundVolume(SoundInstanceHandle hInstance, float32 volume);
	void SetMasterVolume(float32 volume);
	float32 GetMasterVolume();
	void SetBusVolume(int32 bus, float32 volume);
	float32 GetBusVolume(int32 bus);
	void SetSoundBus(SoundHandle hSound, int32 bus);
	int32 GetSoundBus(SoundHandle hSound);
	void SetSoundLooping(SoundInstanceHandle hInstance, bool isLooping);
	bool GetSoundLooping(SoundInstanceHandle hInstance);
	void SetListenerPosition(const CVector3& position);
	CVector3 GetListenerPosition();
	void SetListenerForward(const CVector3& forward);
	CVector3 GetListenerForward();
	void SetSoundPosition(SoundInstanceHandle hInstance, const CVector3& position);
	CVector3 GetSoundPosition(SoundInstanceHandle hInstance);
	void SetSoundPitch(SoundInstanceHandle hInstance, float32 pitch);
	float32 GetSoundPitch(SoundInstanceHandle hInstance);
	void Update();

	void Mix(float32* pOutput, uint32 frameCount);
private:
	CAudioMixer(const CAudioMixer&);
	CAudioMixer& operator=(const CAudioMixer&);

	SoundSlot_t* FindSoundSlot(SoundHandle hSound);
	const ChannelSlot_t* GetChannelSlot(SoundInstanceHandle hInstance) const;
	uint32 ReserveSound(const char* pPath);
	void DecodeSound(SoundSlot_t& slot, uint32 frameCount);
	void PrefillSound(SoundSlot_t& slot, uint32 startFrame, uint32 frameCount);
	void ReleaseSound(SoundSlot_t& slot);
	void FreeSound(SoundSlot_t& slot);
	bool LoadSlot(SoundSlot_t& slot);
	static void RunJob(void* pContext, uint32 soundIndex);
	void PushPrefill(uint32 soundIndex, uint32 startFrame);
	void CancelPendingChannels(uint32 soundIndex);
	bool PushStop(uint32 channelIndex);
	bool StopStream(uint32 soundIndex, bool& outIsStopping);
	bool IsSoundMixing(uint32 soundIndex) const;
	bool PrepareChannel(uint32 channelIndex);
	bool StartChannel(uint32 channelIndex);
	void UpdatePendingChannels();
	bool MixChannel(
		MixerChannel_t& channel,
		uint32 decodedEnd,
		float32 volume,
		bool isLooping,
		float32 pitch,
		float32 spatialLeft,
		float32 spatialRight,
		float32* pOutput,
		uint32 frameCount);
	void StopChannel(uint32 channelIndex);
	void ProcessCommands();
	void UpdateSpatialChannels();

	CAudioQueue<AudioCommand_t, s_AudioCommandCount> m_Commands;
	SoundSlot_t m_Sounds[s_AudioMaxSounds];
	CAudioQueue<AudioEvent_t, s_AudioEventCount> m_Events;
	MixerChannel_t m_MixerChannels[s_AudioMaxChannels];
	ChannelSlot_t m_Channels[s_AudioMaxChannels];
	volatile uint32 m_ChannelFrames[s_AudioMaxChannels];
	volatile bool m_ChannelPaused[s_AudioMaxChannels];
	volatile float32 m_ChannelVolume[s_AudioMaxChannels];
	volatile float32 m_MasterVolume;
	volatile float32 m_BusVolumes[s_AudioBusCount];
	volatile bool m_ChannelLooping[s_AudioMaxChannels];
	volatile float32 m_ChannelPitch[s_AudioMaxChannels];
	volatile bool m_ChannelSpatial[s_AudioMaxChannels];
	volatile float32 m_ChannelSpatialLeft[s_AudioMaxChannels];
	volatile float32 m_ChannelSpatialRight[s_AudioMaxChannels];
	CVector3 m_ChannelPositions[s_AudioMaxChannels];
	CVector3 m_ListenerPosition;
	CVector3 m_ListenerForward;
	CAudioLoader m_Loader;
};

#endif // AUDIO_MIXER_H