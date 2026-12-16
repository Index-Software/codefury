import "engine/renderer/shader" for CShader
import "engine/renderer/material" for CMaterial
import "engine/ecs/entity_registry" for CEntityRegistry
import "engine/renderer/mesh_builder" for CMeshBuilder, FaceOrientation_t
import "engine/scene/scene" for CScene
import "engine/renderer/renderer" for IRenderer
import "engine/input/controllers/free_camera" for CFreeCamera
import "engine/debug/debug" for CDebug
import "engine/color" for CColor
import "engine/maths/vector3" for CVector3
import "engine/maths/vector3d" for CVector3d
import "engine/renderer/ui/widgets/ui_manager" for CUIManager

class App {
  construct new() {
    _camera = 0
    _cameraTransform = 0
    _freeCamera = 0
  }

  init() {
    var litShader = CShader.new()
    litShader.createFromSource("lighting/Lit")

    var gridShader = CShader.new()
    gridShader.createFromSource("Grid")

    if (!CScene.loadScene("assets/scenes/demo.scene")) {
      System.print("warning: failed to load assets/scenes/demo.scene")
    }

    var floorMaterial = CMaterial.new()
    floorMaterial.setShader(gridShader)
    floorMaterial.setFloat("Smoothness", 0.1)
    floorMaterial.setFloat("Metallic", 0.0)

    var floorEntity = CEntityRegistry.createEntity(
      "Floor",
      CVector3d.new(0.0, -1.0, 0.0))
    var floorMesh = CMeshBuilder.createPlane(
      floorMaterial,
      250.0,
      CColor.new(0.055, 0.055, 0.055, 1.0),
      FaceOrientation_t.Outwards,
      1)
    CEntityRegistry.addComponent(floorEntity, floorMesh)
    CScene.addEntity(floorEntity)

    var defaultMaterial = CMaterial.new()
    defaultMaterial.setShader(litShader)
    defaultMaterial.setFloat("Smoothness", 0.5)
    defaultMaterial.setFloat("Metallic", 0.0)

    var sphereEntity = CEntityRegistry.createEntity(
      "Sphere",
      CVector3d.new(0.0, -0.2, 0.0))
    var sphereMesh = CMeshBuilder.createSphere(
      defaultMaterial,
      0.8,
      16,
      32,
      CColor.new(0.85, 0.42, 0.38, 1.0),
      FaceOrientation_t.Outwards)
    CEntityRegistry.addComponent(sphereEntity, sphereMesh)
    CScene.addEntity(sphereEntity)

    var cubeEntity = CEntityRegistry.createEntity(
      "Cube",
      CVector3d.new(3.0, 0.0, 0.0))
    var cubeMesh = CMeshBuilder.createCube(
      defaultMaterial,
      1.0,
      CColor.new(0.38, 0.62, 0.68, 1.0),
      FaceOrientation_t.Outwards,
      1)
    CEntityRegistry.addComponent(cubeEntity, cubeMesh)
    CScene.addEntity(cubeEntity)

    var cameraEntity = CEntityRegistry.findEntityByName("Camera")
    _camera = CEntityRegistry.getComponent(cameraEntity, "CCamera")
    _cameraTransform = CEntityRegistry.getComponent(
      cameraEntity,
      "CTransform")

    _freeCamera = CFreeCamera.new()
    _freeCamera.setFromTransform(_cameraTransform)

    var sphereLabel = CUIManager.loadLayout(
      "assets/ui/sphere_label.ui")
    CUIManager.showLayout(sphereLabel)

    var cubeLabel = CUIManager.loadLayout(
      "assets/ui/cube_label.ui")
    CUIManager.showLayout(cubeLabel)
  }

  update(dt) {
    _freeCamera.update(_cameraTransform, dt)
    _camera.setPerspective(45.0, IRenderer.getAspectRatio(), 0.1, 2000.0)
  }
}