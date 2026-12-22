cmake_minimum_required(VERSION 3.10...3.30)

project(codefury CXX)

enable_language(C)

set(CODEFURY_STANDALONE OFF)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
	set(CODEFURY_STANDALONE ON)
endif()

if(NOT DEFINED CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O0 -g")
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O0 -g")
elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2")
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2")
endif()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/../obj/linux-x86_64)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/../obj/linux-x86_64)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/../bin/linux-x86_64)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -frtti")
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(GCMGL_STATS "Renderer stats" ON)

if(GCMGL_STATS)
	add_definitions(-DGCMGL_STATS)
endif()

set(ENGINE_SRCS
	src/engine/scene/Scene.cpp
	src/engine/scene/collections/CLightCollection.cpp
	src/engine/scene/collections/CSkyboxCollection.cpp
	src/engine/scene/collections/CMeshCollection.cpp
	src/engine/scene/collections/CScatterCollection.cpp
	src/engine/scene/collections/CTerrainCollection.cpp
	src/engine/scene/collections/CVolumeCollection.cpp
	src/engine/scene/SceneSerializer.cpp
	src/engine/scene/SceneData.cpp
	src/engine/scene/SceneComponentRegistry.cpp
	src/engine/terrain/TerrainSerializer.cpp
	src/engine/terrain/TerrainGeometry.cpp
	src/engine/terrain/CTerrainData.cpp
	src/engine/terrain/CTerrain.cpp
	src/engine/renderer/RenderQueue.cpp
	src/engine/config/ConfigVar.cpp
	src/engine/config/ConCommand.cpp
	src/engine/config/Console.cpp
	src/engine/config/ConsoleLog.cpp
	src/engine/ecs/EntityRegistry.cpp
	src/engine/ecs/Entity.cpp
	src/engine/ecs/components/Mesh.cpp
	src/engine/ecs/components/ModelLoad.cpp
	src/engine/ecs/components/Scatter.cpp
	src/engine/ecs/components/ScatterSerializer.cpp
	src/engine/ecs/components/ScatterPlacement.cpp
	src/engine/ecs/components/TerrainScatterSurface.cpp
	src/engine/ecs/components/Camera.cpp
	src/engine/ecs/components/Transform.cpp
	src/engine/ecs/components/Light.cpp
	src/engine/ecs/components/Volume.cpp
	src/engine/input/InputManager.cpp
	src/engine/input/InputActions.cpp
	src/engine/input/controllers/FreeCamera.cpp
	src/engine/audio/AudioManager.cpp
	src/engine/audio/AudioMixer.cpp
	src/engine/audio/AudioLoader.cpp
	src/engine/audio/Vorbis.cpp
	src/engine/audio/STBVorbis.c
	src/engine/renderer/material/Material.cpp
	src/engine/renderer/material/MaterialCache.cpp
	src/engine/renderer/material/MaterialSerializer.cpp
	src/engine/renderer/texture/ColorSpace.cpp
	src/engine/renderer/texture/Texture.cpp
	src/engine/renderer/texture/TextureCache.cpp
	src/engine/renderer/texture/TextureSerializer.cpp
	src/engine/renderer/ibl/Cubemap.cpp
	src/engine/renderer/ibl/EnvironmentFaces.cpp
	src/engine/renderer/ibl/CubemapUtils.cpp
	src/engine/renderer/ibl/CubemapIBL.cpp
	src/engine/renderer/ibl/CubemapSH.cpp
	src/engine/renderer/ibl/EnvironmentPrefilter.cpp
	src/engine/renderer/ibl/EnvironmentSerializer.cpp
	src/engine/renderer/ibl/EnvironmentLighting.cpp
	src/engine/renderer/CFrustum.cpp
	src/engine/renderer/DrawCommand.cpp
	src/engine/renderer/DrawContext.cpp
	src/engine/renderer/InstancedDrawList.cpp
	src/engine/renderer/ShadowResources.cpp
	src/engine/renderer/ShadowCache.cpp
	src/engine/renderer/shader/Shader.cpp
	src/engine/renderer/Skybox.cpp
	src/engine/renderer/MeshBuilder.cpp
	src/engine/renderer/model/Model.cpp
	src/engine/renderer/model/ModelCache.cpp
	src/engine/renderer/model/ModelSerializer.cpp
	src/engine/renderer/DepthDrawList.cpp
	src/engine/renderer/passes/MainLightShadowPass.cpp
	src/engine/renderer/passes/PointLightShadowPass.cpp
	src/engine/renderer/passes/ForwardBasePass.cpp
	src/engine/renderer/passes/ForwardAddPass.cpp
	src/engine/renderer/passes/WorldAnchoredPass.cpp
	src/engine/renderer/passes/AmbientOcclusionPass.cpp
	src/engine/renderer/passes/FXAAPass.cpp
	src/engine/renderer/passes/SMAAPass.cpp
	src/engine/renderer/ui/UIRenderer.cpp
	src/engine/renderer/ui/UIBatch.cpp
	src/engine/renderer/ui/widgets/Widget.cpp
	src/engine/renderer/ui/widgets/FrameWidget.cpp
	src/engine/renderer/ui/widgets/TextWidget.cpp
	src/engine/renderer/ui/widgets/ButtonWidget.cpp
	src/engine/renderer/ui/widgets/ImageWidget.cpp
	src/engine/renderer/ui/widgets/UIManager.cpp
	src/engine/renderer/ui/UILayoutSerializer.cpp
	src/engine/renderer/BatchPool.cpp
	src/engine/renderer/ConstantBuffers.cpp
	src/engine/renderer/text/Font.cpp
	src/engine/renderer/text/TextRenderer.cpp
	thirdparty/gcmgl/src/utils/Utils.cpp
	src/engine/utils/AssetDatabase.cpp
	src/engine/utils/RadixSort.cpp
	src/engine/utils/FileUtils.cpp
	src/engine/utils/StringUtils.cpp
	src/engine/utils/UniqueID.cpp
	src/engine/utils/KeyValueLine.cpp
	thirdparty/gcmgl/src/utils/Time.cpp
	thirdparty/gcmgl/src/utils/Dbg.cpp
	src/engine/debug/Debug.cpp
	src/engine/debug/Profiler.cpp
	src/engine/debug/ConsoleScreen.cpp
	src/engine/debug/Logging.cpp
	thirdparty/mathsfury/Maths.cpp
	thirdparty/mathsfury/Vector2.cpp
	thirdparty/mathsfury/Vector3.cpp
	thirdparty/mathsfury/Vector3d.cpp
	thirdparty/mathsfury/Vector4.cpp
	thirdparty/mathsfury/Matrix4.cpp
	thirdparty/mathsfury/Quaternion.cpp
	thirdparty/gcmgl/src/renderer/Renderer.cpp
	thirdparty/gcmgl/src/renderer/BatchRenderer.cpp
	thirdparty/gcmgl/src/window/WindowManager.cpp
	thirdparty/gcmgl/src/utils/Color.cpp
	thirdparty/wren/src/vm/wren_vm.c
	thirdparty/wren/src/vm/wren_compiler.c
	thirdparty/wren/src/vm/wren_core.c
	thirdparty/wren/src/vm/wren_primitive.c
	thirdparty/wren/src/vm/wren_utils.c
	thirdparty/wren/src/vm/wren_value.c
	thirdparty/wren/src/vm/wren_debug.c
)

set(WREN_BIND_GEN ${CMAKE_CURRENT_SOURCE_DIR}/src/engine/wren/wrenbind/generated/WrenBindGenerated.cpp)
set(WREN_BIND_GEN_H ${CMAKE_CURRENT_SOURCE_DIR}/src/engine/wren/wrenbind/generated/WrenBindGenerated.h)

file(GLOB_RECURSE WREN_SCRIPT_INPUTS
	${CMAKE_CURRENT_SOURCE_DIR}/content/*.wren)

set(WREN_BIND_INPUTS_FILE ${CMAKE_CURRENT_SOURCE_DIR}/src/engine/wren/wrenbind/WrenBindInputs.txt)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${WREN_BIND_INPUTS_FILE})

set(WREN_BIND_INPUTS "")
file(STRINGS ${WREN_BIND_INPUTS_FILE} _wrenBindInputLines)
foreach(_wrenBindInputLine ${_wrenBindInputLines})
	if(_wrenBindInputLine)
		list(APPEND WREN_BIND_INPUTS ${CMAKE_CURRENT_SOURCE_DIR}/${_wrenBindInputLine})
	endif()
endforeach()

set(WREN_CODEGEN_INPUT_ARGS "")
foreach(_wrenInput ${WREN_BIND_INPUTS})
	list(APPEND WREN_CODEGEN_INPUT_ARGS --input "${_wrenInput}")
endforeach()

set(WREN_CODEGEN ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/wrenbind/generate_bindings.py)
set(WREN_CODEGEN_DEPS
	${WREN_CODEGEN}
	${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/wrenbind/binding_generator.py
	${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/wrenbind/bindtypes.py)

add_custom_command(
	OUTPUT ${WREN_BIND_GEN}
	OUTPUT ${WREN_BIND_GEN_H}
	COMMAND python3 ${WREN_CODEGEN}
		--wren-scripts ${CMAKE_CURRENT_SOURCE_DIR}/content
		${WREN_CODEGEN_INPUT_ARGS}
		--include ${CMAKE_CURRENT_SOURCE_DIR}
		--include ${CMAKE_CURRENT_SOURCE_DIR}/public
		--include ${CMAKE_CURRENT_SOURCE_DIR}/src
		--include ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
		--include ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty
		--include ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/gcmgl/src
		--include ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/gcmgl/public
		--include ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/mathsfury
		--include ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/simde
		--include ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wren/src/include
		--include ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/include
		--include ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/public
		--force-include wren/wrenbind/WrenBindArg.h
		--force-include wren/wrenbind/WrenBindAlloc.h
		--output ${WREN_BIND_GEN}
		--header-output ${WREN_BIND_GEN_H}
	DEPENDS
		${WREN_CODEGEN_DEPS}
		${WREN_BIND_INPUTS}
		${WREN_BIND_INPUTS_FILE}
		${WREN_SCRIPT_INPUTS}
	COMMENT "Generating Wren bindings..."
)

list(APPEND ENGINE_SRCS thirdparty/wrenbind/src/Runtime.cpp)
list(APPEND ENGINE_SRCS src/engine/display/CDisplay.cpp)
list(APPEND ENGINE_SRCS src/engine/application/Application.cpp)
list(APPEND ENGINE_SRCS thirdparty/wrenbind/src/Class.cpp)
list(APPEND ENGINE_SRCS src/engine/wren/wrenbind/WrenBindAlloc.cpp)
list(APPEND ENGINE_SRCS src/engine/wren/wrenbind/WrenForwarders.cpp)
list(APPEND ENGINE_SRCS src/engine/wren/WrenManager.cpp)
list(APPEND ENGINE_SRCS ${WREN_BIND_GEN})

set_source_files_properties(
	${WREN_BIND_GEN}
	PROPERTIES GENERATED TRUE
)

if(CODEFURY_STANDALONE)
	if(APP STREQUAL "Demo")
		list(APPEND ENGINE_SRCS src/app/examples/example_demo/Demo.cpp)
	else()
		list(APPEND ENGINE_SRCS src/app/examples/example_template/Template.cpp)
	endif()
endif()

if(BUILD_PS3)
	add_definitions(-DPLATFORM_PS3 -mcpu=cell)

	set(CMAKE_SYSTEM_NAME Generic)
	set(CMAKE_C_COMPILER "$ENV{PS3DEV}/bin/ppu-gcc")
	set(CMAKE_CXX_COMPILER "$ENV{PS3DEV}/bin/ppu-g++")
	set(CMAKE_FIND_ROOT_PATH "$ENV{PS3DEV}/ppu" "$ENV{PSL1GHT}")
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -mcpu=cell -maltivec")
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -mcpu=cell -maltivec")

	include_directories(
		$ENV{PSL1GHT}/include
		$ENV{PS3DEV}/ppu/include
		/rsxgl/include
		${CMAKE_CURRENT_SOURCE_DIR}
		${CMAKE_CURRENT_SOURCE_DIR}/public
		${CMAKE_CURRENT_SOURCE_DIR}/src
		${CMAKE_CURRENT_SOURCE_DIR}/src/engine
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/gcmgl/src
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/gcmgl/public
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/mathsfury
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wren/src/include
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/include
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/public
	)

	link_directories(
		$ENV{PSL1GHT}/lib
		$ENV{PS3DEV}/ppu/lib
		/rsxgl/lib
	)

	list(APPEND ENGINE_SRCS
		thirdparty/gcmgl/src/renderer/gcm/GCMRenderer.cpp
		thirdparty/gcmgl/src/renderer/gcm/GCMBatchRenderer.cpp
		thirdparty/gcmgl/src/renderer/gcm/spu/SPUBatchTransformManager.cpp
		thirdparty/gcmgl/src/window/ps3/WindowPS3.cpp
		src/engine/input/ps3/InputPS3.cpp
		src/engine/audio/ps3/AudioPS3.cpp
		src/engine/thread/ps3/ThreadPS3.cpp
		src/engine/thread/ps3/ThreadMutexPS3.cpp
		src/engine/thread/ps3/ThreadEventPS3.cpp
	)

	add_library(engine STATIC ${ENGINE_SRCS})

	target_compile_definitions(engine PRIVATE
		WREN_OPT_META=0
		WREN_OPT_RANDOM=0
	)

	target_include_directories(engine PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/include
		${CMAKE_CURRENT_SOURCE_DIR}/include/thirdparty
		${CMAKE_CURRENT_SOURCE_DIR}/src
		/rsxgl/include
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wren/src/include
	)

	target_link_libraries(engine
		GL
		EGL
		gcm_sys
		rsx
		psl1ght
		lv2
		m
		sysutil
		io
		audio
	)

	if(CODEFURY_STANDALONE)
		add_executable(codefury src/app/Main.cpp src/app/Engine.cpp)
		target_link_libraries(codefury PRIVATE -Wl,--whole-archive engine -Wl,--no-whole-archive)

		set_target_properties(codefury PROPERTIES
			SUFFIX ".elf"
			LINK_FLAGS "-Wl,-Map=codefury.map"
		)

		add_custom_target(content ALL
			COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/build_content.py
				--platform ps3
				--output ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
				--assets ${CMAKE_CURRENT_SOURCE_DIR}/content/engine/assets
			WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
			COMMENT "Building content"
		)
		add_dependencies(codefury content)
	endif()
else()
	if(CMAKE_BUILD_TYPE STREQUAL "Debug")
		add_compile_options(
			-fsanitize=address
			-fsanitize=undefined
			-fno-omit-frame-pointer
			-fno-optimize-sibling-calls)
		add_link_options(
			-fsanitize=address
			-fsanitize=undefined)
	endif()

	find_package(OpenGL REQUIRED)
	find_package(PkgConfig REQUIRED)
	pkg_check_modules(GLFW3 glfw3)
	if(NOT GLFW3_FOUND)
		message(FATAL_ERROR "Build failed, glfw3 not found")
	endif()

	if(NOT TARGET glad)
		add_library(glad STATIC thirdparty/glad/generated/src/gl.c)
		set_source_files_properties(thirdparty/glad/generated/src/gl.c PROPERTIES LANGUAGE C)

		target_include_directories(glad PUBLIC
			${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/glad/generated/include
			${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/glad/include
		)
	endif()

	list(APPEND ENGINE_SRCS
		thirdparty/gcmgl/src/renderer/gl/GLRenderer.cpp
		thirdparty/gcmgl/src/renderer/gl/GLBatchRenderer.cpp
		thirdparty/gcmgl/src/window/glfw/WindowGLFW.cpp
		src/engine/input/glfw/InputGLFW.cpp
		src/engine/audio/miniaudio/AudioMiniaudio.cpp
		src/engine/thread/pthread/ThreadPthread.cpp
		src/engine/thread/pthread/ThreadMutexPthread.cpp
		src/engine/thread/pthread/ThreadEventPthread.cpp
		thirdparty/miniaudio/miniaudio.c
	)

	add_library(engine STATIC ${ENGINE_SRCS})

	target_compile_definitions(engine PRIVATE
		WREN_OPT_META=0
		WREN_OPT_RANDOM=0
		MA_NO_DECODING
		MA_NO_ENCODING
		MA_NO_GENERATION
		MA_NO_RESOURCE_MANAGER
		MA_NO_NODE_GRAPH
		MA_NO_ENGINE
	)

	target_include_directories(engine PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}
		${CMAKE_CURRENT_SOURCE_DIR}/public
		${CMAKE_CURRENT_SOURCE_DIR}/src
		${CMAKE_CURRENT_SOURCE_DIR}/src/engine
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/gcmgl/src
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/gcmgl/public
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/mathsfury
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/simde
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wren/src/include
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/include
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/wrenbind/public
		${OPENGL_INCLUDE_DIR}
		${GLFW3_INCLUDE_DIRS}
	)

	target_link_libraries(engine PUBLIC
		OpenGL::GL
		${GLFW3_LIBRARIES}
		glad
		pthread
		m
		${CMAKE_DL_LIBS}
	)

	target_link_directories(engine PUBLIC ${GLFW3_LIBRARY_DIRS})

	if(CODEFURY_STANDALONE)
		add_executable(codefury src/app/Main.cpp src/app/Engine.cpp)
		target_link_libraries(codefury PRIVATE -Wl,--whole-archive engine -Wl,--no-whole-archive)

		add_custom_target(content ALL
			COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/build_content.py
				--platform linux
				--output ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
				--assets ${CMAKE_CURRENT_SOURCE_DIR}/content/engine/assets
			WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
			COMMENT "Building content"
		)
		add_dependencies(codefury content)
	endif()
endif()