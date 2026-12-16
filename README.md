# codefury
<img src="media/codefury.png" height="180"/>

### A C++ game engine for PlayStation 3 and Linux.

codefury is a C++ game engine targeting PlayStation 3 (GCM) and Linux (x86_64, OpenGL). codefury provides an entity-component architecture, Filamented PBR, glTF 2.0 model import, and Wren scripting. Rendering is provided by [gcmgl](https://github.com/Index-Software/gcmgl), mathematics by [mathsfury](https://github.com/Index-Software/mathsfury), and scripting by [wren](https://github.com/wren-lang/wren) with [wrenbind](https://github.com/Index-Software/wrenbind).

## Requirements

##### Core dependencies:

- [gcmgl](https://github.com/Index-Software/gcmgl)
- [mathsfury](https://github.com/Index-Software/mathsfury)
- [wren](https://github.com/wren-lang/wren)
- [wrenbind](https://github.com/Index-Software/wrenbind)

##### PS3 build dependencies:

- [ps3toolchain](http://github.com/ps3dev/ps3toolchain)
- [PSL1GHT](http://github.com/ps3dev/PSL1GHT)
- [NVIDIA Cg Toolkit](https://developer.nvidia.com/cg-toolkit-download)
- [ImageMagick](https://imagemagick.org)

##### Linux build dependencies:

- [glad](https://github.com/Dav1dde/glad)
- [SIMDe](https://github.com/simd-everywhere/simde) (optional, for SSE path)
- [Slang](https://github.com/shader-slang/slang)

## Features

- OpenGL 3.2 (Linux, x86_64), GCM (PlayStation 3) support
- [Slang](https://github.com/shader-slang/slang) and Cg shaders
- [Filamented](https://gitlab.com/s-ilent/filamented) PBR
- Directional and point-light shadows
- Entity-component architecture
- glTF 2.0 support, textures and materials
- Scene system
- Terrain system
- Cubemap and equirectangular skybox support
- UI
- [MSDF](https://github.com/Chlumsky/msdf-atlas-gen) text rendering
- [Wren](https://github.com/wren-lang/wren) scripting
- Audio playback

## Usage

Template:

```cpp
#include "app/App.h"
#include "window/Window.h"
#include "utils/UtlMemory.h"
#include <new>

class CTemplateApp : public CApp
{
public:
	void GetWindowConfig(WindowConfig_t& windowConfig)
	{
		windowConfig.m_Width = 1600;
		windowConfig.m_Height = 900;
		windowConfig.m_Title = "Template";
	}

	bool Init(IRenderer*, const WindowConfig_t&)
	{
		return true;
	}

	bool Update(IRenderer*, float32)
	{
		return true;
	}
};

CApp* CreateApp()
{
	void* pAppMemory = CUtlMemory::Alloc(sizeof(CTemplateApp));
	if (pAppMemory)
	{
		return new(pAppMemory) CTemplateApp();
	}

	return CF_NULL;
}

void DestroyApp(CApp* pApp)
{
	if (pApp)
	{
		pApp->~CApp();
		CUtlMemory::Free(pApp);
	}
}
```

Demo:

```wren
import "engine/renderer/shader" for CShader
import "engine/renderer/material" for CMaterial
import "engine/ecs/entity_registry" for CEntityRegistry
import "engine/renderer/mesh_builder" for CMeshBuilder, FaceOrientation_t
import "engine/scene/scene" for CScene
import "engine/renderer/renderer" for IRenderer
import "engine/input/controllers/free_camera" for CFreeCamera
import "engine/renderer/ui" for CUI, Anchor_t
import "engine/debug/debug" for CDebug
import "engine/color" for CColor
import "engine/maths/vector3" for CVector3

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
      CVector3.new(0.0, -1.0, 0.0))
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
      CVector3.new(0.0, -0.2, 0.0))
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
      CVector3.new(3.0, 0.0, 0.0))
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
  }

  update(dt) {
    _freeCamera.update(_cameraTransform, dt)
    _camera.setPerspective(45.0, IRenderer.getAspectRatio(), 0.1, 2000.0)

    CScene.render()
  }
}
```

## Build

Install required build dependencies:

- Fedora:
```bash
sudo dnf install cmake gcc-c++ glfw-devel mesa-libGL-devel pkgconf-pkg-config ImageMagick libasan libubsan
```

Build using the provided scripts:

- Linux (x86_64):
```bash
./tools/build_linux_x86_64.sh
```
- PlayStation 3:
```bash
./tools/build_ps3.sh
```

## Examples

Build scripts prompt for an example to build: `Template` or `Demo`, and for the build type: `Release` or `Debug`.

- Template
![Template](media/Template.png)
- Demo
![Demo](media/Demo.png)

## License
codefury is licensed under the [MIT License](LICENSE).