foreign class CVector3d {
  foreign construct new(x, y, z)

  foreign x
  foreign y
  foreign z

  foreign length
  foreign lengthSq
  foreign distance(other)
  foreign distanceSq(other)
  foreign dot(other)

  foreign add(other)
  foreign subtract(other)
  foreign multiplyScalar(s)
  foreign divideScalar(s)
  foreign equals(other)
  foreign notEquals(other)
  foreign toVector3
}