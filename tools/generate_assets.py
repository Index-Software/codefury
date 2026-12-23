#!/usr/bin/env python3
from collections.abc import Callable
import contextlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
from urllib.parse import unquote, urlparse

from generate_ibl import is_outdated

MODEL_SUFFIXES = (".glb", ".gltf")
TEXTURE_SUFFIXES = (".png", ".jpg", ".jpeg", ".dds")
MATERIAL_SOURCE_SUFFIX = ".mat.json"
SCENE_SOURCE_SUFFIX = ".scene.json"
UI_SOURCE_SUFFIX = ".ui.json"
TERRAIN_SOURCE_SUFFIX = ".terrain.json"
SCATTER_SOURCE_SUFFIX = ".scat.json"
ENVIRONMENT_SOURCE_PARTS = ("textures", "environment")
OUTPUT_SUFFIXES = (".mdl", ".tex", ".mat", ".scene", ".terw", ".scat", ".ui")
TERRAIN_REGION_SUFFIX = ".ter"
TERRAIN_REGION_PATTERN = re.compile(r"(.+)_[0-9]+_[0-9]+\.ter")
ASSET_OPTIONS = (
    "format",
    "srgb",
    "linear",
    "mips",
    "maxLod",
    "wrap",
    "alphaCoverage",
    "normalMap",
)
FORMAT_VALUES = ("auto", "argb8", "bc1", "bc3")
WRAP_VALUES = ("repeat", "mirror", "clamp")
MODEL_OPTIONS = (
    "lods",
    "lodScreenSizes",
    "lodMode",
    "tangents",
    "windWeights",
    "mergeMaterialPrimitives",
    "stripSkinning",
    "stripMorphs",
)
LOD_MODE_VALUES = ("attributes", "prune", "sloppy", "foliage")
ENVIRONMENT_EQUIRECT_SUFFIXES = (".png", ".jpg", ".jpeg")
ENVIRONMENT_FACE_SIZE = 1024
ENVIRONMENT_MAX_LOD = 1
SCATTER_MAGIC = b"SCAT"
SCATTER_VERSION = 1
SCATTER_MAX_INSTANCES = 1048576


def is_environment_equirect(relative: Path) -> bool:
    return (
        relative.suffix.lower() in ENVIRONMENT_EQUIRECT_SUFFIXES
        and relative.parent.parts[-2:] == ENVIRONMENT_SOURCE_PARTS
    )


class GenerateAssets:
    def __init__(self, project_root: Path) -> None:
        self._project_root: Path = project_root
        self._engine_dir: Path = project_root / "src" / "engine"
        self._common_dir: Path = project_root / "tools" / "common"
        self._model_dir: Path = self._engine_dir / "renderer" / "model"
        self._material_dir: Path = self._engine_dir / "renderer" / "material"
        self._texture_dir: Path = self._engine_dir / "renderer" / "texture"
        self._ibl_dir: Path = self._engine_dir / "renderer" / "ibl"
        self._mdlgen_dir: Path = project_root / "tools" / "mdlgen"
        self._matgen_dir: Path = project_root / "tools" / "matgen"
        self._scenegen_dir: Path = project_root / "tools" / "scenegen"
        self._scene_dir: Path = self._engine_dir / "scene"
        self._texgen_dir: Path = project_root / "tools" / "texgen"
        self._terragen_dir: Path = project_root / "tools" / "terragen"
        self._uigen_dir: Path = project_root / "tools" / "uigen"
        self._ui_dir: Path = self._engine_dir / "renderer" / "ui"
        self._terrain_dir: Path = self._engine_dir / "terrain"
        self._meshoptimizer_dir: Path = (
            project_root / "thirdparty" / "meshoptimizer" / "src"
        )
        self._gcmgl_utils_dir: Path = (
            project_root / "thirdparty" / "gcmgl" / "public" / "utils"
        )
        self._gcmgl_renderer_dir: Path = (
            project_root / "thirdparty" / "gcmgl" / "public" / "renderer"
        )
        self._rgbcx_dir: Path = project_root / "thirdparty" / "rgbcx"
        self._stb_dir: Path = project_root / "thirdparty" / "stb"
        self._yyjson_dir: Path = project_root / "thirdparty" / "yyjson"
        self._mdlgen_path: Path = project_root / "build" / "tools" / "mdlgen"
        self._matgen_path: Path = project_root / "build" / "tools" / "matgen"
        self._scenegen_path: Path = project_root / "build" / "tools" / "scenegen"
        self._texgen_path: Path = project_root / "build" / "tools" / "texgen"
        self._terragen_path: Path = project_root / "build" / "tools" / "terragen"
        self._uigen_path: Path = project_root / "build" / "tools" / "uigen"
        self._output_owners: dict[Path, tuple[Path, Path]] = {}

    def _get_support_sources(self) -> list[Path]:
        return [
            self._project_root
            / "thirdparty"
            / "gcmgl"
            / "src"
            / "utils"
            / "Dbg.cpp",
            self._engine_dir / "config" / "ConsoleLog.cpp",
            self._engine_dir / "thread" / "pthread" / "ThreadMutexPthread.cpp",
        ]

    def _get_support_inputs(self) -> list[Path]:
        return [
            self._common_dir / "FileIO.h",
            self._engine_dir / "utils" / "ByteStream.h",
            self._gcmgl_utils_dir / "FixedString.h",
            self._gcmgl_utils_dir / "UtlVector.h",
            self._gcmgl_utils_dir / "UtlMemory.h",
            Path(__file__).resolve(),
        ]

    def _get_mdlgen_sources(self) -> list[Path]:
        return [
            *sorted(self._mdlgen_dir.glob("*.cpp")),
            self._model_dir / "ModelSerializer.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3d.cpp",
            *self._get_support_sources(),
            *sorted(self._meshoptimizer_dir.glob("*.cpp")),
        ]

    def _get_mdlgen_inputs(self) -> list[Path]:
        return [
            *self._get_mdlgen_sources(),
            *sorted(self._mdlgen_dir.glob("*.h")),
            *sorted(self._model_dir.glob("*.h")),
            *sorted(self._meshoptimizer_dir.glob("*.h")),
            self._project_root / "thirdparty" / "cgltf" / "cgltf.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3d.h",
            *self._get_support_inputs(),
        ]

    def _get_matgen_sources(self) -> list[Path]:
        return [
            *sorted(self._matgen_dir.glob("*.cpp")),
            self._material_dir / "MaterialSerializer.cpp",
            self._yyjson_dir / "yyjson.c",
            *self._get_support_sources(),
        ]

    def _get_matgen_inputs(self) -> list[Path]:
        return [
            *self._get_matgen_sources(),
            *sorted(self._matgen_dir.glob("*.h")),
            self._material_dir / "MaterialData.h",
            self._material_dir / "MaterialSerializer.h",
            self._engine_dir / "renderer" / "RenderQueue.h",
            self._common_dir / "JSONUtils.h",
            self._yyjson_dir / "yyjson.h",
            self._project_root / "thirdparty" / "wrenbind" / "include" / "WrenBind.h",
            *self._get_support_inputs(),
        ]

    @staticmethod
    def _is_material_source(path: Path) -> bool:
        return path.name.lower().endswith(MATERIAL_SOURCE_SUFFIX)

    @staticmethod
    def _is_scene_source(path: Path) -> bool:
        return path.name.lower().endswith(SCENE_SOURCE_SUFFIX)

    @staticmethod
    def _is_terrain_source(path: Path) -> bool:
        return path.name.lower().endswith(TERRAIN_SOURCE_SUFFIX)

    @staticmethod
    def _is_scatter_source(path: Path) -> bool:
        return path.name.lower().endswith(SCATTER_SOURCE_SUFFIX)

    @staticmethod
    def _is_ui_source(path: Path) -> bool:
        return path.name.lower().endswith(UI_SOURCE_SUFFIX)

    @staticmethod
    def _is_under_terrain_folder(relative: Path) -> bool:
        return any(
            part.lower().endswith(".terrain")
            for part in relative.parent.parts
        )

    def _get_scenegen_sources(self) -> list[Path]:
        return [
            *sorted(self._scenegen_dir.glob("*.cpp")),
            self._scene_dir / "SceneSerializer.cpp",
            self._scene_dir / "SceneData.cpp",
            self._yyjson_dir / "yyjson.c",
            *self._get_support_sources(),
        ]

    def _get_scenegen_inputs(self) -> list[Path]:
        return [
            *self._get_scenegen_sources(),
            *sorted(self._scenegen_dir.glob("*.h")),
            self._common_dir / "FileIO.h",
            self._common_dir / "JSONUtils.h",
            self._scene_dir / "SceneSerializer.h",
            self._scene_dir / "SceneData.h",
            self._scene_dir / "SceneValue.h",
            self._engine_dir / "utils" / "AssetDatabase.h",
            self._engine_dir / "utils" / "ByteStream.h",
            self._gcmgl_utils_dir / "FixedString.h",
            self._gcmgl_utils_dir / "UtlVector.h",
            self._yyjson_dir / "yyjson.h",
            *self._get_support_inputs(),
        ]

    def _get_uigen_sources(self) -> list[Path]:
        return [
            *sorted(self._uigen_dir.glob("*.cpp")),
            self._ui_dir / "UILayoutSerializer.cpp",
            self._yyjson_dir / "yyjson.c",
            *self._get_support_sources(),
        ]

    def _get_uigen_inputs(self) -> list[Path]:
        return [
            *self._get_uigen_sources(),
            *sorted(self._uigen_dir.glob("*.h")),
            self._common_dir / "FileIO.h",
            self._common_dir / "JSONUtils.h",
            self._ui_dir / "UILayoutSerializer.h",
            self._ui_dir / "UILayoutData.h",
            self._engine_dir / "utils" / "AssetDatabase.h",
            self._engine_dir / "utils" / "ByteStream.h",
            self._gcmgl_utils_dir / "FixedString.h",
            self._gcmgl_utils_dir / "UtlVector.h",
            self._yyjson_dir / "yyjson.h",
            *self._get_support_inputs(),
        ]

    def _get_texgen_sources(self) -> list[Path]:
        return [
            *sorted(self._texgen_dir.glob("*.cpp")),
            self._texture_dir / "TextureSerializer.cpp",
            self._texture_dir / "ColorSpace.cpp",
            self._ibl_dir / "EnvironmentFaces.cpp",
            self._ibl_dir / "Cubemap.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3d.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Maths.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Matrix4.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Vector4.cpp",
            self._common_dir / "TextureEncode.cpp",
            *self._get_support_sources(),
        ]

    def _get_texgen_inputs(self) -> list[Path]:
        return [
            *self._get_texgen_sources(),
            *sorted(self._texgen_dir.glob("*.h")),
            self._texture_dir / "TextureData.h",
            self._texture_dir / "TextureSerializer.h",
            self._texture_dir / "ColorSpace.h",
            self._common_dir / "TextureEncode.h",
            self._ibl_dir / "EnvironmentFaces.h",
            self._ibl_dir / "Cubemap.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3d.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector4.h",
            self._project_root / "thirdparty" / "mathsfury" / "Matrix4.h",
            self._project_root / "thirdparty" / "mathsfury" / "Maths.h",
            self._gcmgl_renderer_dir / "TextureLayout.h",
            self._rgbcx_dir / "rgbcx.h",
            self._stb_dir / "stb_image.h",
            *self._get_support_inputs(),
        ]

    def _get_terragen_sources(self) -> list[Path]:
        return [
            *sorted(self._terragen_dir.glob("*.cpp")),
            self._terrain_dir / "TerrainSerializer.cpp",
            self._texture_dir / "TextureSerializer.cpp",
            self._texture_dir / "ColorSpace.cpp",
            self._common_dir / "TextureEncode.cpp",
            self._yyjson_dir / "yyjson.c",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3d.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Maths.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Matrix4.cpp",
            self._project_root / "thirdparty" / "mathsfury" / "Vector4.cpp",
            *self._get_support_sources(),
        ]

    def _get_terragen_inputs(self) -> list[Path]:
        return [
            *self._get_terragen_sources(),
            *sorted(self._terragen_dir.glob("*.h")),
            self._terrain_dir / "TerrainData.h",
            self._terrain_dir / "TerrainSerializer.h",
            self._texture_dir / "TextureData.h",
            self._texture_dir / "TextureSerializer.h",
            self._texture_dir / "ColorSpace.h",
            self._common_dir / "TextureEncode.h",
            self._common_dir / "JSONUtils.h",
            self._gcmgl_renderer_dir / "TextureLayout.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3d.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector4.h",
            self._project_root / "thirdparty" / "mathsfury" / "Matrix4.h",
            self._project_root / "thirdparty" / "mathsfury" / "Maths.h",
            self._engine_dir / "utils" / "AssetDatabase.h",
            self._rgbcx_dir / "rgbcx.h",
            self._stb_dir / "stb_image.h",
            self._yyjson_dir / "yyjson.h",
            *self._get_support_inputs(),
        ]

    def _build_tool(self, name: str, tool_path: Path, sources: list[Path]) -> bool:
        compiler = (
            os.environ.get("HOST_CXX") or shutil.which("c++") or shutil.which("g++")
        )
        if not compiler:
            print("[ERROR] No host C++ compiler found, set HOST_CXX")

            return False

        include_dirs = [
            ".",
            "public",
            "src",
            "src/engine",
            "thirdparty",
            "thirdparty/simde",
            "thirdparty/gcmgl/public",
            "thirdparty/gcmgl/src",
            "thirdparty/mathsfury",
            "thirdparty/wrenbind/include",
        ]
        command = [
            compiler,
            "-std=gnu++17",
            "-O2",
            *(f"-I{self._project_root / directory}" for directory in include_dirs),
            *(str(source) for source in sources),
            "-o",
            str(tool_path),
            "-lm",
            "-lpthread",
        ]

        tool_path.parent.mkdir(parents=True, exist_ok=True)
        result = subprocess.run(command, capture_output=True, text=True)
        if result.returncode != 0:
            print(f"[ERROR] Failed to build {name}")
            print(result.stdout + result.stderr)

            return False

        return True

    def _get_source_inputs(self, source: Path) -> list[Path]:
        inputs = [source, self._mdlgen_path]
        if source.suffix.lower() != ".gltf":
            return inputs

        try:
            document = json.loads(source.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return inputs

        for buffer in document.get("buffers", []):
            uri = buffer.get("uri")
            if not uri:
                continue

            parsed = urlparse(uri)
            if parsed.scheme or parsed.netloc:
                continue

            inputs.append(source.parent / unquote(parsed.path))

        return inputs

    def _load_texture_options(
        self,
        src_dir: Path,
    ) -> tuple[Path | None, dict[str, dict], dict[str, dict]]:
        assets_path = src_dir / "assets.json"
        if not assets_path.is_file():
            return None, {}, {}

        try:
            document = json.loads(assets_path.read_text(encoding="utf-8"))
        except (OSError, ValueError) as error:
            raise ValueError(f"failed to read assets.json: {error}") from error
        if not isinstance(document, dict):
            raise ValueError("assets.json must contain an object")

        unknown = sorted(set(document) - {"textures", "models"})
        if unknown:
            raise ValueError(f"unknown assets.json entries: {', '.join(unknown)}")

        textures = document.get("textures", {})
        if not isinstance(textures, dict):
            raise ValueError("assets.json textures must contain an object")

        for name, options in textures.items():
            if not isinstance(options, dict):
                raise ValueError(f"options for {name} must be an object")
            unknown = sorted(set(options) - set(ASSET_OPTIONS))
            if unknown:
                raise ValueError(
                    f"unknown options for {name}: {', '.join(unknown)}"
                )
            if "format" in options and (
                not isinstance(options["format"], str)
                or options["format"] not in FORMAT_VALUES
            ):
                raise ValueError(f"invalid format for {name}")
            if "srgb" in options and not isinstance(options["srgb"], bool):
                raise ValueError(f"invalid srgb for {name}")
            if "linear" in options and not isinstance(
                options["linear"], bool
            ):
                raise ValueError(f"invalid linear for {name}")
            if options.get("linear") is True and options.get("srgb") is True:
                raise ValueError(
                    f"linear texture must not be srgb for {name}"
                )
            if "mips" in options and (
                isinstance(options["mips"], bool)
                or options["mips"] not in ("full", 1)
            ):
                raise ValueError(f"invalid mips for {name}")
            if "maxLod" in options and (
                not isinstance(options["maxLod"], int)
                or isinstance(options["maxLod"], bool)
                or options["maxLod"] < 0
            ):
                raise ValueError(f"invalid maxLod for {name}")
            if "wrap" in options and (
                not isinstance(options["wrap"], str)
                or options["wrap"] not in WRAP_VALUES
            ):
                raise ValueError(f"invalid wrap for {name}")
            if "alphaCoverage" in options and (
                isinstance(options["alphaCoverage"], bool)
                or not isinstance(options["alphaCoverage"], (int, float))
                or not 0 < options["alphaCoverage"] < 1
            ):
                raise ValueError(f"invalid alphaCoverage for {name}")
            if "normalMap" in options and not isinstance(
                options["normalMap"], bool
            ):
                raise ValueError(f"invalid normalMap for {name}")
            if options.get("normalMap") is True:
                if options.get("srgb") is True:
                    raise ValueError(
                        f"normalMap texture must not be srgb for {name}"
                    )
                if options.get("format") == "bc1":
                    raise ValueError(
                        f"normalMap texture must not use bc1 for {name}"
                    )
                if "alphaCoverage" in options:
                    raise ValueError(
                        "normalMap texture must not use "
                        f"alphaCoverage for {name}"
                    )
            if not (src_dir / name).is_file() or (
                (src_dir / name).suffix.lower() not in TEXTURE_SUFFIXES
            ):
                raise ValueError(f"{name} is not a texture in this directory")

        models = document.get("models", {})
        if not isinstance(models, dict):
            raise ValueError("assets.json models must contain an object")

        for name, options in models.items():
            if not isinstance(options, dict):
                raise ValueError(f"options for {name} must be an object")
            unknown = sorted(set(options) - set(MODEL_OPTIONS))
            if unknown:
                raise ValueError(
                    f"unknown options for {name}: {', '.join(unknown)}"
                )
            if "lods" in options:
                lods = options["lods"]
                if (
                    not isinstance(lods, list)
                    or not lods
                    or len(lods) > 7
                    or any(
                        isinstance(value, bool)
                        or not isinstance(value, (int, float))
                        or not 0 < value < 1
                        for value in lods
                    )
                    or any(
                        lods[index] >= lods[index - 1]
                        for index in range(1, len(lods))
                    )
                ):
                    raise ValueError(f"invalid lods for {name}")
            if "lodScreenSizes" in options:
                if "lods" not in options:
                    raise ValueError(f"lodScreenSizes requires lods for {name}")
                sizes = options["lodScreenSizes"]
                if (
                    not isinstance(sizes, list)
                    or len(sizes) != len(options["lods"])
                    or any(
                        isinstance(value, bool)
                        or not isinstance(value, (int, float))
                        or not 0 < value < 1
                        for value in sizes
                    )
                    or any(
                        sizes[index] >= sizes[index - 1]
                        for index in range(1, len(sizes))
                    )
                ):
                    raise ValueError(f"invalid lodScreenSizes for {name}")
            if "lodMode" in options and (
                not isinstance(options["lodMode"], str)
                or options["lodMode"] not in LOD_MODE_VALUES
            ):
                raise ValueError(f"invalid lodMode for {name}")
            if "tangents" in options and not isinstance(
                options["tangents"], bool
            ):
                raise ValueError(f"invalid tangents for {name}")
            if "windWeights" in options and not isinstance(
                options["windWeights"], bool
            ):
                raise ValueError(f"invalid windWeights for {name}")
            if "mergeMaterialPrimitives" in options and not isinstance(
                options["mergeMaterialPrimitives"], bool
            ):
                raise ValueError(
                    f"invalid mergeMaterialPrimitives for {name}"
                )
            if "stripSkinning" in options and not isinstance(
                options["stripSkinning"], bool
            ):
                raise ValueError(f"invalid stripSkinning for {name}")
            if "stripMorphs" in options and not isinstance(
                options["stripMorphs"], bool
            ):
                raise ValueError(f"invalid stripMorphs for {name}")
            if not (src_dir / name).is_file() or (
                (src_dir / name).suffix.lower() not in MODEL_SUFFIXES
            ):
                raise ValueError(f"{name} is not a model in this directory")

        return assets_path, textures, models

    @staticmethod
    def _texture_arguments(options: dict) -> list[str]:
        arguments = []
        if "format" in options:
            arguments.append(f"--format={options['format']}")
        if "srgb" in options:
            arguments.append(f"--srgb={'on' if options['srgb'] else 'off'}")
        if options.get("linear") is True:
            arguments.append("--linear")
        if "mips" in options:
            arguments.append(f"--mips={options['mips']}")
        if "maxLod" in options:
            arguments.append(f"--max-lod={options['maxLod']}")
        if "wrap" in options:
            arguments.append(f"--wrap={options['wrap']}")
        if "alphaCoverage" in options:
            arguments.append(f"--alpha-coverage={options['alphaCoverage']}")
        if options.get("normalMap") is True:
            arguments.append("--normal-map")

        return arguments

    @staticmethod
    def _model_arguments(options: dict) -> list[str]:
        arguments = []
        if "lods" in options:
            values = ",".join(repr(value) for value in options["lods"])
            arguments.append(f"--lods={values}")
        if "lodScreenSizes" in options:
            values = ",".join(
                repr(value) for value in options["lodScreenSizes"]
            )
            arguments.append(f"--lod-screen-sizes={values}")
        if "lodMode" in options:
            arguments.append(f"--lod-mode={options['lodMode']}")
        if options.get("tangents") is True:
            arguments.append("--tangents")
        if options.get("windWeights") is True:
            arguments.append("--wind-weights")
        if options.get("mergeMaterialPrimitives") is True:
            arguments.append("--merge-material-primitives")
        if options.get("stripSkinning") is True:
            arguments.append("--strip-skinning")
        if options.get("stripMorphs") is True:
            arguments.append("--strip-morphs")

        return arguments

    @staticmethod
    def _compile_scatter(source: Path, output: Path) -> bool:
        try:
            document = json.loads(source.read_text(encoding="utf-8"))
        except (OSError, ValueError) as error:
            print(f"[ERROR] {source}: failed to read scatter data: {error}")

            return False

        if not isinstance(document, dict):
            print(f"[ERROR] {source}: scatter data must contain an object")

            return False

        unknown = sorted(set(document) - {"instances"})
        if unknown:
            print(
                f"[ERROR] {source}: "
                f"unknown scatter data entries: {', '.join(unknown)}"
            )

            return False

        instances = document.get("instances")
        if not isinstance(instances, list):
            print(f"[ERROR] {source}: scatter instances must contain a list")

            return False

        if len(instances) > SCATTER_MAX_INSTANCES:
            print(
                f"[ERROR] {source}: scatter instances must contain "
                f"at most {SCATTER_MAX_INSTANCES} entries"
            )

            return False

        data = bytearray(
            struct.pack(
                "<4sII",
                SCATTER_MAGIC,
                SCATTER_VERSION,
                len(instances),
            )
        )
        for index, instance in enumerate(instances):
            if (
                not isinstance(instance, list)
                or len(instance) != 5
                or any(
                    isinstance(value, bool)
                    or not isinstance(value, (int, float))
                    or not math.isfinite(value)
                    for value in instance
                )
            ):
                print(
                    f"[ERROR] {source}: scatter instance {index} "
                    "must contain 5 finite numbers"
                )

                return False

            data += struct.pack("<5f", *instance)

        try:
            output.write_bytes(bytes(data))
        except OSError as error:
            print(f"[ERROR] {source}: failed to write scatter data: {error}")

            return False

        return True

    @staticmethod
    def _get_output_path(relative: Path, dst_dir: Path) -> Path:
        if GenerateAssets._is_material_source(relative):
            return dst_dir / relative.with_suffix("").with_suffix(".mat")
        if GenerateAssets._is_scene_source(relative):
            return dst_dir / relative.with_suffix("").with_suffix(".scene")
        if GenerateAssets._is_ui_source(relative):
            return dst_dir / relative.with_suffix("").with_suffix(".ui")
        if GenerateAssets._is_terrain_source(relative):
            return dst_dir / relative.with_suffix("").with_suffix(".terw")
        if GenerateAssets._is_scatter_source(relative):
            return dst_dir / relative.with_suffix("").with_suffix(".scat")
        if relative.suffix.lower() in MODEL_SUFFIXES:
            return dst_dir / relative.with_suffix(".mdl")

        return dst_dir / relative.with_suffix(".tex")

    def _plan_outputs(
        self,
        src_dir: Path,
        dst_dir: Path,
        skip_source: Callable[[Path], bool] | None,
    ) -> list[tuple[Path, Path, Path]]:
        planned = []
        for source in sorted(src_dir.rglob("*")):
            if not source.is_file() or not (
                source.suffix.lower() in MODEL_SUFFIXES + TEXTURE_SUFFIXES
                or self._is_material_source(source)
                or self._is_scene_source(source)
                or self._is_ui_source(source)
                or self._is_terrain_source(source)
                or self._is_scatter_source(source)
            ):
                continue

            relative = source.relative_to(src_dir)
            if self._is_under_terrain_folder(relative):
                continue

            if skip_source is not None and skip_source(relative):
                continue

            planned.append((source, relative, self._get_output_path(relative, dst_dir)))

        return planned

    def _claim_outputs(
        self,
        src_dir: Path,
        planned: list[tuple[Path, Path, Path]],
    ) -> bool:
        root = Path(os.path.abspath(src_dir))
        claimed: dict[Path, Path] = {}
        for source, _, output in planned:
            key = Path(os.path.abspath(output))
            first = claimed.get(key)
            if first is None:
                owner = self._output_owners.get(key)
                if owner is not None and owner[0] != root and owner[1].is_file():
                    first = owner[1]
            if first is not None:
                print(f"[ERROR] {first} and {source} both generate {output}")

                return False

            claimed[key] = source

        for key, source in claimed.items():
            self._output_owners[key] = (root, source)

        return True

    @staticmethod
    def _has_all_inputs(inputs: list[Path]) -> bool:
        return all(os.path.isfile(path) for path in inputs)

    def _get_material_inputs(self, source: Path, content_root: Path) -> list[Path]:
        inputs = [source, self._matgen_path]
        try:
            document = json.loads(source.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return inputs

        textures = document.get("textures") if isinstance(document, dict) else None
        if not isinstance(textures, dict):
            return inputs

        inputs.extend(
            content_root / path
            for path in textures.values()
            if isinstance(path, str) and path
        )

        return inputs

    def _get_terrain_inputs(self, source: Path) -> list[Path]:
        inputs = [source, self._terragen_path]
        try:
            document = json.loads(source.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return inputs

        if not isinstance(document, dict):
            return inputs

        for key in ("height", "baseColor", "materialMask"):
            section = document.get(key)
            if not isinstance(section, dict):
                continue

            file_value = section.get("file")
            if isinstance(file_value, str) and file_value:
                inputs.append(source.parent / file_value)

                continue

            tiles = section.get("tiles")
            grid = section.get("grid")
            if (
                not isinstance(tiles, str)
                or not tiles
                or not isinstance(grid, list)
                or len(grid) != 2
                or any(
                    not isinstance(value, int)
                    or isinstance(value, bool)
                    or value <= 0
                    for value in grid
                )
            ):
                continue

            for tile_y in range(grid[1]):
                for tile_x in range(grid[0]):
                    expanded = tiles.replace("{x}", str(tile_x)).replace(
                        "{y}",
                        str(tile_y),
                    )
                    inputs.append(source.parent / expanded)

        return inputs

    @staticmethod
    def _prune_outputs(dst_dir: Path, expected: set[Path]) -> None:
        if not dst_dir.is_dir():
            return

        for path in list(dst_dir.rglob("*")):
            if not path.is_file():
                continue

            if path.suffix == TERRAIN_REGION_SUFFIX:
                match = TERRAIN_REGION_PATTERN.fullmatch(path.name)
                world = (
                    path.with_name(match.group(1) + ".terw") if match else None
                )
                if world is None or Path(os.path.abspath(world)) not in expected:
                    path.unlink()
            elif (
                path.suffix in OUTPUT_SUFFIXES
                and Path(os.path.abspath(path)) not in expected
            ):
                path.unlink()

        directories = sorted(
            (path for path in dst_dir.rglob("*") if path.is_dir()),
            key=lambda path: len(path.parts),
            reverse=True,
        )
        for directory in directories:
            with contextlib.suppress(OSError):
                directory.rmdir()

    def generate_directory(
        self,
        src_dir: Path,
        dst_dir: Path,
        skip_source: Callable[[Path], bool] | None = None,
        prune_outputs: bool = False,
    ) -> bool:
        if not src_dir.is_dir():
            return True

        try:
            assets_path, texture_options, model_options = (
                self._load_texture_options(src_dir)
            )
        except ValueError as error:
            print(f"[ERROR] {src_dir / 'assets.json'}: {error}")

            return False

        planned = self._plan_outputs(src_dir, dst_dir, skip_source)
        if not self._claim_outputs(src_dir, planned):
            return False

        for source, relative, output in planned:
            if self._is_scatter_source(source):
                inputs = [source, Path(__file__).resolve()]
            elif self._is_terrain_source(source):
                tool_path = self._terragen_path
                extra_arguments = []
                inputs = self._get_terrain_inputs(source)
            elif self._is_scene_source(source):
                tool_path = self._scenegen_path
                extra_arguments = []
                inputs = [source, self._scenegen_path]
            elif self._is_ui_source(source):
                tool_path = self._uigen_path
                assets_db = dst_dir / "assets.db"
                if assets_db.is_file():
                    extra_arguments = [f"--assets-db={assets_db}"]
                    inputs = [source, self._uigen_path, assets_db]
                else:
                    extra_arguments = []
                    inputs = [source, self._uigen_path]
            elif self._is_material_source(source):
                tool_path = self._matgen_path
                extra_arguments = [f"--content-root={src_dir}"]
                inputs = self._get_material_inputs(source, src_dir)
            elif source.suffix.lower() in MODEL_SUFFIXES:
                tool_path = self._mdlgen_path
                options = model_options.get(str(relative), {})
                extra_arguments = self._model_arguments(options)
                inputs = self._get_source_inputs(source)
                if assets_path:
                    inputs.append(assets_path)
            else:
                tool_path = self._texgen_path
                options = texture_options.get(str(relative), {})
                extra_arguments = self._texture_arguments(options)
                if is_environment_equirect(relative):
                    extra_arguments.append(f"--equirect={ENVIRONMENT_FACE_SIZE}")
                    if "maxLod" not in options and options.get("mips") != 1:
                        extra_arguments.append(f"--max-lod={ENVIRONMENT_MAX_LOD}")
                inputs = [source, self._texgen_path]
                if assets_path:
                    inputs.append(assets_path)

            if self._has_all_inputs(inputs) and not is_outdated(
                [output],
                inputs,
            ):
                continue

            output.parent.mkdir(parents=True, exist_ok=True)
            temporary = output.with_suffix(output.suffix + ".tmp")
            temporary.unlink(missing_ok=True)
            if self._is_scatter_source(source):
                if not self._compile_scatter(source, temporary):
                    temporary.unlink(missing_ok=True)
                    print(f"[ERROR] Failed to generate {source}")

                    return False
            else:
                result = subprocess.run(
                    [str(tool_path), str(source), str(temporary), *extra_arguments],
                    capture_output=True,
                    text=True,
                )
                if result.returncode != 0:
                    temporary.unlink(missing_ok=True)
                    print(f"[ERROR] Failed to generate {source}")
                    print(result.stdout + result.stderr)

                    return False

                print(result.stdout, end="")

            temporary.replace(output)

        if prune_outputs:
            self._prune_outputs(
                dst_dir,
                {Path(os.path.abspath(output)) for _, _, output in planned},
            )

        return True

    def run(self) -> bool:
        tools = (
            (
                "mdlgen",
                self._mdlgen_path,
                self._get_mdlgen_sources(),
                self._get_mdlgen_inputs(),
            ),
            (
                "matgen",
                self._matgen_path,
                self._get_matgen_sources(),
                self._get_matgen_inputs(),
            ),
            (
                "texgen",
                self._texgen_path,
                self._get_texgen_sources(),
                self._get_texgen_inputs(),
            ),
            (
                "scenegen",
                self._scenegen_path,
                self._get_scenegen_sources(),
                self._get_scenegen_inputs(),
            ),
            (
                "terragen",
                self._terragen_path,
                self._get_terragen_sources(),
                self._get_terragen_inputs(),
            ),
            (
                "uigen",
                self._uigen_path,
                self._get_uigen_sources(),
                self._get_uigen_inputs(),
            ),
        )
        for name, tool_path, sources, inputs in tools:
            if not is_outdated([tool_path], inputs):
                continue

            print(f"Building {name}...")
            if not self._build_tool(name, tool_path, sources):
                return False

        if not self.generate_directory(
            self._project_root / "content" / "engine" / "assets",
            self._project_root / "build" / "imported",
            prune_outputs=True,
        ):
            return False

        print("Asset generation completed")

        return True


def main() -> int:
    project_root = Path(__file__).resolve().parent.parent
    generate_assets = GenerateAssets(project_root)

    return 0 if generate_assets.run() else 1


if __name__ == "__main__":
    sys.exit(main())