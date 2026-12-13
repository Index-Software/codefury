class CScene {
  foreign static addEntity(id)
  foreign static removeEntity(id)
  foreign static clear()
  foreign static contains(id)
  foreign static loadScene(path)

  foreign static setSkybox(skybox)
  foreign static getSkybox()

  foreign static setFogColor(color)
  foreign static getFogColor()
  foreign static setFogDensity(density)
  foreign static getFogDensity()
  foreign static setFogHeightFalloff(heightFalloff)
  foreign static getFogHeightFalloff()
  foreign static setFogHeight(height)
  foreign static getFogHeight()
  foreign static setFogStartDistance(startDistance)
  foreign static getFogStartDistance()
  foreign static setFogMaxOpacity(maxOpacity)
  foreign static getFogMaxOpacity()

  foreign static setWindDirection(x, z)
  foreign static getWindDirectionX()
  foreign static getWindDirectionZ()
  foreign static setWindStrength(strength)
  foreign static getWindStrength()
  foreign static setWindSpeed(speed)
  foreign static getWindSpeed()

  foreign static setMainCamera(entity)

  foreign static getMainCamera()

  foreign static update()

  foreign static render()
}