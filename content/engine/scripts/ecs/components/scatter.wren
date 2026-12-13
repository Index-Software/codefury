foreign class CScatter {
  foreign construct new(model)

  foreign setMaterial(material)

  foreign setMaterial(index, material)

  foreign addInstance(position, yaw, scale)

  foreign clearInstances()

  foreign getInstanceCount

  foreign getChunkCount

  foreign setChunkSize(chunkSize)

  foreign getChunkSize

  foreign setCastShadows(castShadows)

  foreign getCastShadows
}