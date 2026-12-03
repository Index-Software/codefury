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
}

class SoundLoadState_t {
  foreign static Unloaded
  foreign static Loading
  foreign static Loaded
  foreign static Failed
}