class CScene {
  foreign static addEntity(id)
  foreign static removeEntity(id)
  foreign static clear()
  foreign static contains(id)
  foreign static loadScene(path)

  foreign static setSkybox(skybox)
  foreign static getSkybox

  foreign static setMainCamera(entity)

  foreign static getMainCamera

  foreign static update()

  foreign static render()
}