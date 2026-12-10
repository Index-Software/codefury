class TextureWrapMode_t {
  foreign static Repeat
  foreign static MirroredRepeat
  foreign static ClampToEdge
}

foreign class CTexture {
  foreign construct new()

  foreign static loadFromFile(path)
  foreign static loadAsync(path)

  foreign loadFromFile(filename)
  foreign loadFromFileAsync(filename)
  foreign createFromMemory(width, height, pixelData)
  foreign createFromCubeMemory(size, faces)
  foreign createCubemapFromEquirect(filename, faceSize)

  foreign setWrapMode(mode)

  foreign getWrapMode

  foreign setMipmapEnabled(isEnabled)

  foreign getMipmapEnabled

  foreign setAnisoLevel(anisoLevel)

  foreign getAnisoLevel

  foreign getLoadState

  foreign getHandle

  foreign getWidth

  foreign getHeight

  foreign getData
}