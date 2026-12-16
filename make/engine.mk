ifeq ($(strip $(ENGINE)),)
ENGINE := .
endif
SOURCES := $(ENGINE)/src/app $(ENGINE)/src/engine $(ENGINE)/src/engine/config $(ENGINE)/src/engine/ecs $(ENGINE)/src/engine/ecs/components \
            $(ENGINE)/src/engine/scene \
            $(ENGINE)/src/engine/scene/collections \
            $(ENGINE)/src/engine/terrain \
            $(ENGINE)/src/engine/input $(ENGINE)/src/engine/input/ps3 $(ENGINE)/src/engine/input/controllers \
            $(ENGINE)/src/engine/audio $(ENGINE)/src/engine/audio/ps3 \
            $(ENGINE)/src/engine/thread $(ENGINE)/src/engine/thread/ps3 \
            $(ENGINE)/src/engine/renderer $(ENGINE)/src/engine/renderer/shader $(ENGINE)/src/engine/renderer/material \
            $(ENGINE)/src/engine/renderer/texture $(ENGINE)/src/engine/renderer/text \
            $(ENGINE)/src/engine/renderer/ibl $(ENGINE)/src/engine/renderer/model \
            $(ENGINE)/src/engine/renderer/ui $(ENGINE)/src/engine/renderer/ui/widgets $(ENGINE)/src/engine/renderer/passes \
            $(ENGINE)/src/engine/utils $(ENGINE)/src/engine/debug $(ENGINE)/src/engine/wren $(ENGINE)/src/engine/wren/wrenbind \
            $(ENGINE)/src/engine/display $(ENGINE)/src/engine/application \
            $(ENGINE)/thirdparty/mathsfury \
            $(ENGINE)/thirdparty/gcmgl/src \
            $(ENGINE)/thirdparty/gcmgl/src/renderer $(ENGINE)/thirdparty/gcmgl/src/renderer/gcm \
            $(ENGINE)/thirdparty/gcmgl/src/renderer/gcm/spu \
            $(ENGINE)/thirdparty/gcmgl/src/window $(ENGINE)/thirdparty/gcmgl/src/window/ps3 \
            $(ENGINE)/thirdparty/gcmgl/thirdparty/rsxutil \
            $(ENGINE)/thirdparty/gcmgl/src/utils \
            $(ENGINE)/thirdparty/gcmgl/thirdparty/OffsetAllocator \
            $(ENGINE)/thirdparty/wren/src/vm $(ENGINE)/thirdparty/wrenbind/src
INCLUDES := $(ENGINE) $(ENGINE)/src $(ENGINE)/src/engine $(ENGINE)/public \
            $(ENGINE)/thirdparty/gcmgl/public $(ENGINE)/thirdparty/gcmgl/public/utils $(ENGINE)/thirdparty/gcmgl/src \
            $(ENGINE)/thirdparty $(ENGINE)/thirdparty/gcmgl/thirdparty $(ENGINE)/thirdparty/mathsfury \
            $(ENGINE)/thirdparty/gcmgl/src/renderer/gcm/spu \
            $(ENGINE)/thirdparty/wrenbind $(ENGINE)/thirdparty/wrenbind/include \
            $(ENGINE)/thirdparty/wren/src/include
CFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CFILES := $(filter-out SPUBatchTransformJob.c,$(CFILES))
CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
CPPFILES := $(filter-out GLRenderer.cpp GLBatchRenderer.cpp WindowGLFW.cpp imgui.cpp imgui_demo.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp imgui_impl_glfw.cpp imgui_impl_opengl2.cpp Main.cpp offsetAllocatorTests.cpp,$(CPPFILES))