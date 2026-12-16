//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef AUDIO_H
#define AUDIO_H

#pragma once

#include "platform.h"
#include "mathsfury/Vector3.h"
#include "WrenBind.h"

typedef uint32 SoundHandle;
typedef uint32 SoundInstanceHandle;

class IAudio : public CWrenBindSingleton<IAudio>
{
	WREN_SINGLETON_DECL()
public:
	IAudio()
	{
		Set(this);
	}

	virtual ~IAudio()
	{
	}

	virtual int32 Init() = 0;
	virtual void Shutdown() = 0;
	virtual void Update() = 0;

	virtual SoundHandle LoadSound(const char* pPath)
		WREN_BIND_SINGLETON("loadSound(_)", s_pAudio) = 0;
	virtual SoundHandle LoadSoundAsync(const char* pPath)
		WREN_BIND_SINGLETON("loadSoundAsync(_)", s_pAudio) = 0;
	virtual int32 GetSoundLoadState(SoundHandle hSound)
		WREN_BIND_SINGLETON("getSoundLoadState(_)", s_pAudio) = 0;
	virtual void UnloadSound(SoundHandle hSound)
		WREN_BIND_SINGLETON("unloadSound(_)", s_pAudio) = 0;
	virtual SoundInstanceHandle PlaySound(SoundHandle hSound)
		WREN_BIND_SINGLETON("playSound(_)", s_pAudio) = 0;
	virtual SoundInstanceHandle PlaySoundAt(SoundHandle hSound, float64 seconds)
		WREN_BIND_SINGLETON("playSoundAt(_,_)", s_pAudio) = 0;
	virtual void StopSound(SoundInstanceHandle hInstance)
		WREN_BIND_SINGLETON("stopSound(_)", s_pAudio) = 0;
	virtual bool IsSoundPlaying(SoundInstanceHandle hInstance)
		WREN_BIND_SINGLETON("isSoundPlaying(_)", s_pAudio) = 0;
	virtual float64 GetSoundTime(SoundInstanceHandle hInstance)
		WREN_BIND_SINGLETON("getSoundTime(_)", s_pAudio) = 0;
	virtual void SetSoundPaused(SoundInstanceHandle hInstance, bool isPaused)
		WREN_BIND_SINGLETON("setSoundPaused(_,_)", s_pAudio) = 0;
	virtual void SetSoundVolume(SoundInstanceHandle hInstance, float32 volume)
		WREN_BIND_SINGLETON("setSoundVolume(_,_)", s_pAudio) = 0;
	virtual void SetMasterVolume(float32 volume)
		WREN_BIND_SINGLETON("setMasterVolume(_)", s_pAudio) = 0;
	virtual float32 GetMasterVolume()
		WREN_BIND_SINGLETON("getMasterVolume()", s_pAudio) = 0;
	virtual void SetBusVolume(int32 bus, float32 volume)
		WREN_BIND_SINGLETON("setBusVolume(_,_)", s_pAudio) = 0;
	virtual float32 GetBusVolume(int32 bus)
		WREN_BIND_SINGLETON("getBusVolume(_)", s_pAudio) = 0;
	virtual void SetSoundBus(SoundHandle hSound, int32 bus)
		WREN_BIND_SINGLETON("setSoundBus(_,_)", s_pAudio) = 0;
	virtual int32 GetSoundBus(SoundHandle hSound)
		WREN_BIND_SINGLETON("getSoundBus(_)", s_pAudio) = 0;
	virtual void SetSoundLooping(SoundInstanceHandle hInstance, bool isLooping)
		WREN_BIND_SINGLETON("setSoundLooping(_,_)", s_pAudio) = 0;
	virtual bool GetSoundLooping(SoundInstanceHandle hInstance)
		WREN_BIND_SINGLETON("getSoundLooping(_)", s_pAudio) = 0;
	virtual void SetListenerPosition(const CVector3& position)
		WREN_BIND_SINGLETON("setListenerPosition(_)", s_pAudio) = 0;
	virtual CVector3 GetListenerPosition()
		WREN_BIND_SINGLETON("getListenerPosition()", s_pAudio) = 0;
	virtual void SetListenerForward(const CVector3& forward)
		WREN_BIND_SINGLETON("setListenerForward(_)", s_pAudio) = 0;
	virtual CVector3 GetListenerForward()
		WREN_BIND_SINGLETON("getListenerForward()", s_pAudio) = 0;
	virtual void SetSoundPosition(
		SoundInstanceHandle hInstance,
		const CVector3& position)
		WREN_BIND_SINGLETON("setSoundPosition(_,_)", s_pAudio) = 0;
	virtual CVector3 GetSoundPosition(SoundInstanceHandle hInstance)
		WREN_BIND_SINGLETON("getSoundPosition(_)", s_pAudio) = 0;
	virtual void SetSoundPitch(SoundInstanceHandle hInstance, float32 pitch)
		WREN_BIND_SINGLETON("setSoundPitch(_,_)", s_pAudio) = 0;
	virtual float32 GetSoundPitch(SoundInstanceHandle hInstance)
		WREN_BIND_SINGLETON("getSoundPitch(_)", s_pAudio) = 0;
};

IAudio* CreateAudio();

#endif // AUDIO_H