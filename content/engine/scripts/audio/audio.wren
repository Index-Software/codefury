class IAudio {
  foreign static loadSound(path)
  foreign static loadSoundAsync(path)
  foreign static getSoundLoadState(sound)
  foreign static unloadSound(sound)
  foreign static playSound(sound)
  foreign static playSoundAt(sound, seconds)
  foreign static stopSound(instance)
  foreign static isSoundPlaying(instance)
  foreign static getSoundTime(instance)
  foreign static setSoundPaused(instance, isPaused)
  foreign static setSoundVolume(instance, volume)
  foreign static setMasterVolume(volume)
  foreign static getMasterVolume()
  foreign static setBusVolume(bus, volume)
  foreign static getBusVolume(bus)
  foreign static setSoundBus(sound, bus)
  foreign static getSoundBus(sound)
  foreign static setSoundLooping(instance, isLooping)
  foreign static getSoundLooping(instance)
  foreign static setListenerPosition(position)
  foreign static getListenerPosition()
  foreign static setListenerForward(forward)
  foreign static getListenerForward()
  foreign static setSoundPosition(instance, position)
  foreign static getSoundPosition(instance)
  foreign static setSoundPitch(instance, pitch)
  foreign static getSoundPitch(instance)
}

class SoundLoadState_t {
  foreign static Unloaded
  foreign static Loading
  foreign static Loaded
  foreign static Failed
}