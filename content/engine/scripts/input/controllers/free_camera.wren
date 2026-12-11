foreign class CFreeCamera {
  foreign construct new()

  foreign update(transform, deltaTime)

  foreign setFromTransform(transform)
  foreign setPosition(position)
  foreign setRotation(rotation)
  foreign setSpeed(speed)

  foreign getPosition
  foreign getRotation
}