class AntialiasingMode_t {
  foreign static None
  foreign static FastApproximateAntialiasing
  foreign static SubpixelMorphologicalAntialiasing
}

foreign class CCamera {
  foreign construct new()

  foreign setPerspective(fov, aspect, nearPlane, farPlane)
  foreign setPosition(position)
  foreign lookAt(target, up)
  foreign setRotation(rotation)

  foreign getPosition

  foreign getTarget

  foreign getAspect

  foreign getFOV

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