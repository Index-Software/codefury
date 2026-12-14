foreign class CTransform {
  foreign construct new()

  foreign getMatrix

  foreign getWorldMatrix

  foreign getRelativeWorldMatrix(origin)

  foreign getWorldPosition

  foreign getForward

  foreign getUp

  foreign getRight

  foreign getPosition

  foreign setPosition(position)

  foreign getRotation

  foreign setRotation(rotation)

  foreign getScale

  foreign setScale(scale)

  foreign lookAt(target)
  foreign lookAt(target, up)
}