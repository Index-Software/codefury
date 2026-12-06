#!/usr/bin/env python3
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from urllib.parse import unquote, urlparse

from generate_ibl import is_outdated

MODEL_SUFFIXES = (".glb", ".gltf")


class GenerateAssets:
    def __init__(self, project_root: Path) -> None:
        self._project_root: Path = project_root
        self._tool_dir: Path = project_root / "tools" / "assetimport"
        self._model_dir: Path = (
            project_root / "src" / "engine" / "renderer" / "model"
        )
        self._meshoptimizer_dir: Path = (
            project_root / "thirdparty" / "meshoptimizer" / "src"
        )
        self._gcmgl_utils_dir: Path = (
            project_root / "thirdparty" / "gcmgl" / "src" / "utils"
        )
        self._tool_path: Path = project_root / "build" / "tools" / "assetimport"

    def _get_tool_sources(self) -> list[Path]:
        return [
            *sorted(self._tool_dir.glob("*.cpp")),
            self._model_dir / "ModelSerializer.cpp",
            self._project_root
            / "thirdparty"
            / "mathsfury"
            / "Vector3.cpp",
            self._project_root / "src" / "engine" / "debug" / "Dbg.cpp",
            self._project_root / "src" / "engine" / "config" / "ConsoleLog.cpp",
            self._project_root
            / "src"
            / "engine"
            / "thread"
            / "pthread"
            / "ThreadMutexPthread.cpp",
            *sorted(self._meshoptimizer_dir.glob("*.cpp")),
        ]

    def _get_tool_inputs(self) -> list[Path]:
        return [
            *self._get_tool_sources(),
            *sorted(self._tool_dir.glob("*.h")),
            *sorted(self._model_dir.glob("*.h")),
            *sorted(self._meshoptimizer_dir.glob("*.h")),
            self._project_root / "thirdparty" / "cgltf" / "cgltf.h",
            self._project_root / "thirdparty" / "mathsfury" / "Vector3.h",
            self._project_root / "src" / "engine" / "utils" / "ByteStream.h",
            self._gcmgl_utils_dir / "FixedString.h",
            self._gcmgl_utils_dir / "UtlVector.h",
            self._gcmgl_utils_dir / "UtlMemory.h",
            Path(__file__).resolve(),
        ]

    def _build_tool(self) -> bool:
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
            *(str(source) for source in self._get_tool_sources()),
            "-o",
            str(self._tool_path),
            "-lm",
            "-lpthread",
        ]

        self._tool_path.parent.mkdir(parents=True, exist_ok=True)
        result = subprocess.run(command, capture_output=True, text=True)
        if result.returncode != 0:
            print("[ERROR] Failed to build assetimport")
            print(result.stdout + result.stderr)

            return False

        return True

    def _get_source_inputs(self, source: Path) -> list[Path]:
        inputs = [source, self._tool_path]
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

    def import_directory(self, src_dir: Path, dst_dir: Path) -> bool:
        if not src_dir.is_dir():
            return True

        sources = sorted(
            path
            for path in src_dir.rglob("*")
            if path.is_file() and path.suffix.lower() in MODEL_SUFFIXES
        )
        for source in sources:
            output = dst_dir / source.relative_to(src_dir).with_suffix(".mdl")
            inputs = self._get_source_inputs(source)
            if all(path.is_file() for path in inputs) and not is_outdated(
                [output],
                inputs,
            ):
                continue

            output.parent.mkdir(parents=True, exist_ok=True)
            temporary = output.with_suffix(".mdl.tmp")
            temporary.unlink(missing_ok=True)
            result = subprocess.run(
                [str(self._tool_path), "model", str(source), str(temporary)],
                capture_output=True,
                text=True,
            )
            if result.returncode != 0:
                temporary.unlink(missing_ok=True)
                print(f"[ERROR] Failed to import {source}")
                print(result.stdout + result.stderr)

                return False

            temporary.replace(output)
            print(result.stdout, end="")

        return True

    def run(self) -> bool:
        if is_outdated([self._tool_path], self._get_tool_inputs()):
            print("Building assetimport...")
            if not self._build_tool():
                return False

        if not self.import_directory(
            self._project_root / "content" / "engine" / "assets",
            self._project_root / "build" / "imported",
        ):
            return False

        print("Asset import completed")

        return True


def main() -> int:
    project_root = Path(__file__).resolve().parent.parent
    generate_assets = GenerateAssets(project_root)

    return 0 if generate_assets.run() else 1


if __name__ == "__main__":
    sys.exit(main())
