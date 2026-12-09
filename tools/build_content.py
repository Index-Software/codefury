#!/usr/bin/env python3
import argparse
from collections.abc import Callable
from pathlib import Path
import shutil
import subprocess
import sys

from generate_assets import (
    ENVIRONMENT_SOURCE_PARTS,
    MATERIAL_SOURCE_SUFFIX,
    TEXTURE_SUFFIXES,
    GenerateAssets,
    is_environment_image,
)
from generate_font_atlas import find_generator, generate
from generate_ibl import GenerateEnvironment, is_outdated

PLATFORM_SHADER_DIRS = {"linux": "glsl", "ps3": "cg"}
PLATFORM_OUTPUT_DIRS = {"linux": "bin/linux-x86_64", "ps3": "bin/ps3/USRDIR"}
SHADER_SOURCE_SUFFIXES = (
    ".slang",
    ".slangh",
    ".cginc",
    ".vcg",
    ".fcg",
    ".h",
    ".hlsl",
    ".py",
)
MODEL_SOURCE_SUFFIXES = (".glb", ".gltf", ".bin")


def _is_environment_directory(directory: Path, src_root: Path) -> bool:
    relative = directory.relative_to(src_root)

    return relative.parts[-2:] == ENVIRONMENT_SOURCE_PARTS


def _make_source_ignore(
    src_root: Path,
) -> Callable[[str, list[str]], set[str]]:
    def ignore(directory: str, names: list[str]) -> set[str]:
        current = Path(directory)
        is_environment = _is_environment_directory(current, src_root)
        ignored = set()
        for name in names:
            path = current / name
            if not path.is_file():
                continue
            if path.name.lower().endswith(MATERIAL_SOURCE_SUFFIX):
                ignored.add(name)
                continue
            suffix = path.suffix.lower()
            if suffix in MODEL_SOURCE_SUFFIXES:
                ignored.add(name)
            elif suffix in TEXTURE_SUFFIXES and not is_environment:
                ignored.add(name)

        return ignored

    return ignore


def _make_generated_ignore(
    src_root: Path,
) -> Callable[[str, list[str]], set[str]]:
    def ignore(directory: str, names: list[str]) -> set[str]:
        current = Path(directory)
        is_environment = _is_environment_directory(current, src_root)
        ignored = set()
        for name in names:
            path = current / name
            if not path.is_file():
                continue
            if path.name.lower().endswith(MATERIAL_SOURCE_SUFFIX):
                ignored.add(name)
                continue
            suffix = path.suffix.lower()
            if suffix in MODEL_SOURCE_SUFFIXES:
                ignored.add(name)
            elif is_environment and suffix == ".tex":
                ignored.add(name)

        return ignored

    return ignore


class BuildContent:
    def __init__(
        self,
        project_root: Path,
        platform: str,
        output_dir: Path,
        extra_shader_dirs: list[Path],
        extra_asset_dirs: list[Path],
    ) -> None:
        self._project_root: Path = project_root
        self._platform: str = platform
        self._output_dir: Path = output_dir
        self._extra_shader_dirs: list[Path] = extra_shader_dirs
        self._extra_asset_dirs: list[Path] = extra_asset_dirs
        self._build_dir: Path = project_root / "build"

    def _compile_shaders(self) -> bool:
        shaders_dir = self._project_root / "shaders"
        stamp = self._build_dir / "shaders" / "shaders.stamp"
        sources = [
            path
            for directory in [shaders_dir, *self._extra_shader_dirs]
            for path in directory.rglob("*")
            if path.suffix in SHADER_SOURCE_SUFFIXES
        ]

        sources += [
            path
            for path in (
                self._project_root / "tools/cgcomp/cgcomp",
                self._project_root / "thirdparty/gcmgl/tools/cgcomp/cgcomp",
            )
            if path.is_file()
        ]

        extra_dirs = "\n".join(str(directory) for directory in self._extra_shader_dirs)
        is_same_dirs = stamp.is_file() and stamp.read_text() == extra_dirs
        if is_same_dirs and not is_outdated([stamp], sources):
            return True

        if not is_same_dirs:
            shutil.rmtree(self._build_dir / "shaders" / "cg", ignore_errors=True)
            shutil.rmtree(self._build_dir / "shaders" / "glsl", ignore_errors=True)

        stamp.unlink(missing_ok=True)

        print("Compiling shaders...", flush=True)
        command = [sys.executable, str(shaders_dir / "compile_shaders.py")]
        for directory in self._extra_shader_dirs:
            command += ["--shaders", str(directory)]

        result = subprocess.run(command, cwd=self._project_root)
        if result.returncode != 0:
            print("[ERROR] Shader compilation failed")

            return False

        stamp.write_text(extra_dirs)

        return True

    def _generate_fonts(self) -> bool:
        if find_generator() is None:
            return True

        tools_dir = self._project_root / "tools"
        fonts_dir = self._project_root / "content" / "engine" / "assets" / "fonts"
        outputs = [fonts_dir / "font_atlas.png", fonts_dir / "font_atlas.metrics"]
        inputs = [
            fonts_dir / "Roboto-Regular.ttf",
            tools_dir / "generate_font_atlas.py",
            tools_dir / "convert_font_atlas.py",
        ]

        if not is_outdated(outputs, inputs):
            return True

        print("Generating the font atlas...")

        return generate() == 0

    def _bake_environment(self) -> bool:
        return GenerateEnvironment(self._project_root).run()

    def _bake_extra_environments(self) -> bool:
        environment_path = Path("textures") / "environment"
        generate_environment = GenerateEnvironment(self._project_root)

        return all(
            generate_environment.generate_environments(
                directory / environment_path,
                self._output_dir / "assets" / environment_path,
            )
            for directory in self._extra_asset_dirs
        )

    def _generate_extra_assets(self, generate_assets: GenerateAssets) -> bool:
        return all(
            generate_assets.generate_directory(
                directory,
                self._output_dir / "assets",
                is_environment_image,
            )
            for directory in self._extra_asset_dirs
        )

    def _stage(self) -> None:
        print("Staging content...")
        shader_dir = PLATFORM_SHADER_DIRS[self._platform]
        content_dir = self._project_root / "content"
        copies = [
            (
                self._build_dir / "shaders" / shader_dir,
                Path("shaders") / shader_dir,
                None,
            ),
            (
                content_dir / "engine" / "assets",
                Path("assets"),
                _make_source_ignore,
            ),
            (self._build_dir / "assets", Path("assets"), _make_generated_ignore),
            (self._build_dir / "imported", Path("assets"), _make_generated_ignore),
            (
                content_dir / "engine" / "scripts",
                Path("scripts") / "engine",
                None,
            ),
            (content_dir / "scripts", Path("scripts"), None),
        ]

        copies.extend(
            (directory, Path("assets"), _make_source_ignore)
            for directory in self._extra_asset_dirs
        )

        for src, dst, make_ignore in copies:
            if src.is_dir():
                shutil.copytree(
                    src,
                    self._output_dir / dst,
                    dirs_exist_ok=True,
                    ignore=make_ignore(src) if make_ignore else None,
                )

    def run(self) -> bool:
        if not self._compile_shaders():
            return False

        if not self._generate_fonts():
            return False

        if not self._bake_environment():
            return False

        generate_assets = GenerateAssets(self._project_root)
        if not generate_assets.run():
            return False

        self._stage()
        if not self._bake_extra_environments():
            return False

        if not self._generate_extra_assets(generate_assets):
            return False

        print("Content build completed")

        return True


def main() -> int:
    project_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--platform",
        choices=sorted(PLATFORM_SHADER_DIRS),
        required=True,
    )
    parser.add_argument("--output", type=Path)
    parser.add_argument("--shaders", type=Path, action="append", default=[])
    parser.add_argument("--assets", type=Path, action="append", default=[])
    args = parser.parse_args()

    default_output_dir = project_root / "build" / PLATFORM_OUTPUT_DIRS[args.platform]
    output_dir = args.output or default_output_dir
    build_content = BuildContent(
        project_root,
        args.platform,
        output_dir.resolve(),
        [directory.resolve() for directory in args.shaders],
        [directory.resolve() for directory in args.assets],
    )

    return 0 if build_content.run() else 1


if __name__ == "__main__":
    sys.exit(main())
