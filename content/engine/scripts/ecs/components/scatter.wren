foreign class CScatter {
  foreign construct new(model)

  foreign setMaterial(material)

  foreign setMaterial(index, material)

  foreign addInstance(position, yaw, scale)

  foreign clearInstances()

  foreign loadInstanceData(path)

  foreign setSeed(seed)

  foreign getSeed

  foreign setDensity(density)

  foreign getDensity

  foreign setSize(size)

  foreign getSize

  foreign setMinScale(minScale)

  foreign getMinScale

  foreign setMaxScale(maxScale)

  foreign getMaxScale

  foreign setRandomYaw(randomYaw)

  foreign getRandomYaw

  foreign setMaxSlopeDegrees(maxSlopeDegrees)

  foreign getMaxSlopeDegrees

  foreign setAlignToGround(alignToGround)

  foreign getAlignToGround

  foreign setHeightOffset(heightOffset)

  foreign getHeightOffset

  foreign addExclusion(x, z, radius)

  foreign clearExclusions()

  foreign getInstanceCount

  foreign getChunkCount

  foreign setChunkSize(chunkSize)

  foreign getChunkSize

  foreign setMaxInstances(maxInstances)

  foreign getMaxInstances

  foreign setDrawDistance(drawDistance)

  foreign getDrawDistance

  foreign setLodBias(lodBias)

  foreign getLodBias

  foreign setCastShadows(castShadows)

  foreign getCastShadows
}