#!/usr/bin/env python3
from collections.abc import Callable
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from urllib.parse import unquote, urlparse

from generate_ibl import is_outdated

MODEL_SUFFIXES = (".glb", ".gltf")
TEXTURE_SUFFIXES = (".png", ".jpg", ".jpeg", ".dds")
ASSET_OPTIONS = ("format", "srgb", "mips", "maxLod", "wrap")
FORMAT_VALUES = ("auto", "argb8", "bc1", "bc3")
WRAP_VALUES = ("repeat", "mirror", "clamp")


class GenerateAssets:
    def __init__(self, project_root: Path) -> None:
        self._project_root: Path = project_root
        self._engine_dir: Path = project_root / "src" / "engine"
        self._model_dir: Path = self._engine_dir / "renderer" / "model"
        self._texture_dir: Path = self._engine_dir / "renderer" / "texture"
        self._mdlgen_dir: Path = project_root / "tools" / "mdlgen"
        self._texgen_dir: Path = project_root / "tools" / "texgen"
        self._meshoptimizer_dir: Path = (
            project_root / "thirdparty" / "meshoptimizer" / "src"
        )
        self._gcmgl_utils_dir: Path = (
            project_root / "thirdparty" / "gcmgl" / "src" / "utils"
        )
        self._gcmgl_renderer_dir: Path = (
            project_root / "thirdparty" / "gcmgl" / "src" / "renderer"
        )
        self._rgbcx_dir: Path = project_root / "thirdparty" / "rgbcx"
        self._stb_dir: Path = project_root / "thirdparty" / "stb"
        self._mdlgen_path: Path = project_root / "build" / "tools" / "mdlgen"
        self._texgen_path: Path = project_root / "build" / "tools" / "texgen"

    def _get_mdlgen_sources(self) -> list[Path]:
        return [
            *sorted(self._mdlgen_dir.glob("*.cpp")),
            self._model_dir / "ModelSerializer.cpp",
            self._project_root
            / "thirdparty"
            / "mathsfury"
            / "Vector3.cpp",
            self._engine_dir / "debug" / "Dbg.cpp",
            self._engine_dir / "config" / "ConsoleLog.cpp",
            self._engine_dir
            / "thread"
            / "pthread"
            / "ThreadMutexPthread.cpp",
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
            self._engine_dir / "utils" / "ByteStream.h",
            self._gcmgl_utils_dir / "FixedString.h",
            self._gcmgl_utils_dir / "UtlVector.h",
            self._gcmgl_utils_dir / "UtlMemory.h",
            Path(__file__).resolve(),
        ]

    def _get_texgen_sources(self) -> list[Path]:
        return [
            *sorted(self._texgen_dir.glob("*.cpp")),
            self._texture_dir / "TextureSerializer.cpp",
            self._texture_dir / "ColorSpace.cpp",
            self._engine_dir / "debug" / "Dbg.cpp",
            self._engine_dir / "config" / "ConsoleLog.cpp",
            self._engine_dir
            / "thread"
            / "pthread"
            / "ThreadMutexPthread.cpp",
        ]

    def _get_texgen_inputs(self) -> list[Path]:
        return [
            *self._get_texgen_sources(),
            *sorted(self._texgen_dir.glob("*.h")),
            self._texture_dir / "TextureData.h",
            self._texture_dir / "TextureSerializer.h",
            self._texture_dir / "ColorSpace.h",
            self._engine_dir / "utils" / "ByteStream.h",
            self._gcmgl_renderer_dir / "TextureLayout.h",
            self._gcmgl_utils_dir / "FixedString.h",
            self._gcmgl_utils_dir / "UtlVector.h",
            self._gcmgl_utils_dir / "UtlMemory.h",
            self._rgbcx_dir / "rgbcx.h",
            self._stb_dir / "stb_image.h",
            Path(__file__).resolve(),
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
            "thirdparty/mathsfury",
            "thirdparty/gcmgl/public",
            "thirdparty/gcmgl/src",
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
    ) -> tuple[Path | None, dict[str, dict]]:
        assets_path = src_dir / "assets.json"
        if not assets_path.is_file():
            return None, {}

        try:
            document = json.loads(assets_path.read_text(encoding="utf-8"))
        except (OSError, ValueError) as error:
            raise ValueError(f"failed to read assets.json: {error}") from error
        if not isinstance(document, dict):
            raise ValueError("assets.json must contain an object")

        unknown = sorted(set(document) - {"textures"})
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
            if not (src_dir / name).is_file() or (
                (src_dir / name).suffix.lower() not in TEXTURE_SUFFIXES
            ):
                raise ValueError(f"{name} is not a texture in this directory")

        return assets_path, textures

    @staticmethod
    def _texture_arguments(options: dict) -> list[str]:
        arguments = []
        if "format" in options:
            arguments.append(f"--format={options['format']}")
        if "srgb" in options:
            arguments.append(f"--srgb={'on' if options['srgb'] else 'off'}")
        if "mips" in options:
            arguments.append(f"--mips={options['mips']}")
        if "maxLod" in options:
            arguments.append(f"--max-lod={options['maxLod']}")
        if "wrap" in options:
            arguments.append(f"--wrap={options['wrap']}")

        return arguments

    def generate_directory(
        self,
        src_dir: Path,
        dst_dir: Path,
        skip_source: Callable[[Path], bool] | None = None,
    ) -> bool:
        if not src_dir.is_dir():
            return True

        sources = sorted(
            path
            for path in src_dir.rglob("*")
            if path.is_file()
            and path.suffix.lower() in MODEL_SUFFIXES + TEXTURE_SUFFIXES
        )
        try:
            assets_path, texture_options = self._load_texture_options(src_dir)
        except ValueError as error:
            print(f"[ERROR] {src_dir / 'assets.json'}: {error}")

            return False

        for source in sources:
            relative = source.relative_to(src_dir)
            if skip_source is not None and skip_source(relative):
                continue
            if source.suffix.lower() in MODEL_SUFFIXES:
                output = dst_dir / relative.with_suffix(".mdl")
                tool_path = self._mdlgen_path
                extra_arguments = []
                inputs = self._get_source_inputs(source)
            else:
                output = dst_dir / relative.with_suffix(".tex")
                tool_path = self._texgen_path
                extra_arguments = self._texture_arguments(
                    texture_options.get(
                        str(relative),
                        {},
                    )
                )
                inputs = [source, self._texgen_path]
                if assets_path:
                    inputs.append(assets_path)

            if all(path.is_file() for path in inputs) and not is_outdated(
                [output],
                inputs,
            ):
                continue

            output.parent.mkdir(parents=True, exist_ok=True)
            temporary = output.with_suffix(output.suffix + ".tmp")
            temporary.unlink(missing_ok=True)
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

            temporary.replace(output)
            print(result.stdout, end="")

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
                "texgen",
                self._texgen_path,
                self._get_texgen_sources(),
                self._get_texgen_inputs(),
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
