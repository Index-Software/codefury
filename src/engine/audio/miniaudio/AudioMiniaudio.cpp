//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#include "AudioMiniaudio.h"
#include "utils/UtlMemory.h"
#include "dbg.h"
#include <new>

CAudioMiniaudio::CAudioMiniaudio() :
	m_IsDeviceInitialized(false)
{
}

CAudioMiniaudio::~CAudioMiniaudio()
{
	Shutdown();
}

int32 CAudioMiniaudio::Init()
{
	m_Mixer.Init();

	ma_device_config config = ma_device_config_init(ma_device_type_playback);
	config.playback.format = ma_format_f32;
	config.playback.channels = s_AudioOutputChannelCount;
	config.sampleRate = s_AudioSampleRate;
	config.dataCallback = DataCallback;
	config.pUserData = this;

	if (ma_device_init(CF_NULL, &config, &m_Device) != MA_SUCCESS)
	{
		Error("[CAudioMiniaudio] Failed to initialize device\n");

		return 0;
	}

	m_IsDeviceInitialized = true;

	if (ma_device_start(&m_Device) != MA_SUCCESS)
	{
		Error("[CAudioMiniaudio] Failed to start device\n");

		Shutdown();

		return 0;
	}

	return 1;
}

void CAudioMiniaudio::Shutdown()
{
	if (m_IsDeviceInitialized)
	{
		ma_device_uninit(&m_Device);
		m_IsDeviceInitialized = false;
	}

	m_Mixer.Shutdown();
}

void CAudioMiniaudio::Update()
{
	m_Mixer.Update();
}

SoundHandle CAudioMiniaudio::LoadSound(const char* pPath)
{
	return m_Mixer.LoadSound(pPath);
}

SoundHandle CAudioMiniaudio::LoadSoundAsync(const char* pPath)
{
	return m_Mixer.LoadSoundAsync(pPath);
}

int32 CAudioMiniaudio::GetSoundLoadState(SoundHandle hSound)
{
	return m_Mixer.GetSoundLoadState(hSound);
}

void CAudioMiniaudio::UnloadSound(SoundHandle hSound)
{
	m_Mixer.UnloadSound(hSound);
}

SoundInstanceHandle CAudioMiniaudio::PlaySound(SoundHandle hSound)
{
	return m_Mixer.PlaySound(hSound, 0.0);
}

SoundInstanceHandle CAudioMiniaudio::PlaySoundAt(
	SoundHandle hSound,
	float64 seconds)
{
	return m_Mixer.PlaySound(hSound, seconds);
}

void CAudioMiniaudio::StopSound(SoundInstanceHandle hInstance)
{
	m_Mixer.StopSound(hInstance);
}

bool CAudioMiniaudio::IsSoundPlaying(SoundInstanceHandle hInstance)
{
	return m_Mixer.IsSoundPlaying(hInstance);
}

float64 CAudioMiniaudio::GetSoundTime(SoundInstanceHandle hInstance)
{
	return m_Mixer.GetSoundTime(hInstance);
}

void CAudioMiniaudio::SetSoundPaused(
	SoundInstanceHandle hInstance,
	bool isPaused)
{
	m_Mixer.SetSoundPaused(hInstance, isPaused);
}

void CAudioMiniaudio::SetSoundVolume(
	SoundInstanceHandle hInstance,
	float32 volume)
{
	m_Mixer.SetSoundVolume(hInstance, volume);
}

void CAudioMiniaudio::SetMasterVolume(float32 volume)
{
	m_Mixer.SetMasterVolume(volume);
}

float32 CAudioMiniaudio::GetMasterVolume()
{
	return m_Mixer.GetMasterVolume();
}

void CAudioMiniaudio::SetBusVolume(int32 bus, float32 volume)
{
	m_Mixer.SetBusVolume(bus, volume);
}

float32 CAudioMiniaudio::GetBusVolume(int32 bus)
{
	return m_Mixer.GetBusVolume(bus);
}

void CAudioMiniaudio::SetSoundBus(SoundHandle hSound, int32 bus)
{
	m_Mixer.SetSoundBus(hSound, bus);
}

int32 CAudioMiniaudio::GetSoundBus(SoundHandle hSound)
{
	return m_Mixer.GetSoundBus(hSound);
}

void CAudioMiniaudio::SetSoundLooping(SoundInstanceHandle hInstance, bool isLooping)
{
	m_Mixer.SetSoundLooping(hInstance, isLooping);
}

bool CAudioMiniaudio::GetSoundLooping(SoundInstanceHandle hInstance)
{
	return m_Mixer.GetSoundLooping(hInstance);
}

void CAudioMiniaudio::SetListenerPosition(const CVector3& position)
{
	m_Mixer.SetListenerPosition(position);
}

CVector3 CAudioMiniaudio::GetListenerPosition()
{
	return m_Mixer.GetListenerPosition();
}

void CAudioMiniaudio::SetListenerForward(const CVector3& forward)
{
	m_Mixer.SetListenerForward(forward);
}

CVector3 CAudioMiniaudio::GetListenerForward()
{
	return m_Mixer.GetListenerForward();
}

void CAudioMiniaudio::SetSoundPosition(
	SoundInstanceHandle hInstance,
	const CVector3& position)
{
	m_Mixer.SetSoundPosition(hInstance, position);
}

CVector3 CAudioMiniaudio::GetSoundPosition(SoundInstanceHandle hInstance)
{
	return m_Mixer.GetSoundPosition(hInstance);
}

void CAudioMiniaudio::SetSoundPitch(SoundInstanceHandle hInstance, float32 pitch)
{
	m_Mixer.SetSoundPitch(hInstance, pitch);
}

float32 CAudioMiniaudio::GetSoundPitch(SoundInstanceHandle hInstance)
{
	return m_Mixer.GetSoundPitch(hInstance);
}

void CAudioMiniaudio::DataCallback(
	ma_device* pDevice,
	void* pOutput,
	const void* pInput,
	ma_uint32 frameCount)
{
	CAudioMiniaudio* pAudio =
		static_cast<CAudioMiniaudio*>(pDevice->pUserData);
	pAudio->m_Mixer.Mix(static_cast<float32*>(pOutput), frameCount);
}

IAudio* CreateAudio()
{
	void* pMemory = CUtlMemory::Alloc(sizeof(CAudioMiniaudio));
	if (pMemory)
	{
		return new(pMemory) CAudioMiniaudio();
	}

	return CF_NULL;
}