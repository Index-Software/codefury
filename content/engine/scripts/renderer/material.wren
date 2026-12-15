foreign class CMaterial {
  foreign construct new()

  foreign static loadFromFile(path)

  foreign setShaderName(shaderName)
  foreign setShader(shader)
  foreign getShader
  foreign setTexture(texture)
  foreign setTexture(slot, texture)
  foreign getTexture
  foreign setRenderQueue(queue)
  foreign getRenderQueue
  foreign getAlphaBlending
  foreign setBlendEnabled(isEnabled)
  foreign setAdditive(isAdditive)
  foreign getHandle

  foreign setFloat(name, value)
  foreign getFloat(name, fallback)
  foreign flushProperties()
  foreign clone()

  foreign getProperties
}