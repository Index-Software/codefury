class AntialiasingMode_t {
  foreign static None
  foreign static FastApproximateAntialiasing
  foreign static SubpixelMorphologicalAntialiasing
}

foreign class CCamera {
  foreign construct new()

  foreign setPerspective(fov, aspect, nearPlane, farPlane)

  foreign getPosition

  foreign getAspect
  foreign setAspect(aspect)

  foreign getFOV
  foreign getNearPlane
  foreign getFarPlane

  foreign setAntialiasing(mode)

  foreign getAntialiasing

  foreign setMSAASampleCount(sampleCount)

  foreign getMSAASampleCount

  foreign setBackgroundColor(color)

  foreign getBackgroundColor

  foreign getViewMatrix
  foreign getProjectionMatrix
  foreign getViewProjectionMatrix
}