#!/usr/bin/env python3
import argparse
from collections.abc import Callable
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import uuid

from generate_assets import (
    MATERIAL_SOURCE_SUFFIX,
    MODEL_SUFFIXES,
    SCATTER_SOURCE_SUFFIX,
    SCENE_SOURCE_SUFFIX,
    TERRAIN_SOURCE_SUFFIX,
    TEXTURE_SUFFIXES,
    UI_SOURCE_SUFFIX,
    GenerateAssets,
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
MODEL_SOURCE_SUFFIXES = MODEL_SUFFIXES + (".bin",)
ASSET_DATABASE_MAGIC = b"ASDB"
ASSET_DATABASE_VERSION = 1
ASSET_TYPE_MODEL = 0
ASSET_TYPE_TEXTURE = 1
ASSET_TYPE_MATERIAL = 2
ASSET_TYPE_TERRAIN = 3
ASSET_TYPE_SCATTER_DATA = 4
ASSET_TYPE_BY_SUFFIX = {
    ".glb": ASSET_TYPE_MODEL,
    ".gltf": ASSET_TYPE_MODEL,
    ".png": ASSET_TYPE_TEXTURE,
    ".jpg": ASSET_TYPE_TEXTURE,
    ".jpeg": ASSET_TYPE_TEXTURE,
    ".dds": ASSET_TYPE_TEXTURE,
}
GUID_PATTERN = re.compile(r"[0-9a-f]{32}")


def _make_ignore(
    ignore_scenes: bool,
    ignore_textures: bool,
) -> Callable[[str, list[str]], set[str]]:
    def ignore(directory: str, names: list[str]) -> set[str]:
        current = Path(directory)
        ignored = set()
        for name in names:
            path = current / name
            if path.is_dir() and name.lower().endswith(".terrain"):
                ignored.add(name)

                continue
            if not path.is_file():
                continue
            if path.name.lower().endswith(".meta.json"):
                ignored.add(name)
                continue
            if ignore_scenes and path.name.lower().endswith(SCENE_SOURCE_SUFFIX):
                ignored.add(name)
                continue
            if path.name.lower().endswith(MATERIAL_SOURCE_SUFFIX):
                ignored.add(name)
                continue
            if path.name.lower().endswith(SCATTER_SOURCE_SUFFIX):
                ignored.add(name)
                continue
            if path.name.lower().endswith(UI_SOURCE_SUFFIX):
                ignored.add(name)
                continue
            if path.name.lower().endswith(TERRAIN_SOURCE_SUFFIX):
                ignored.add(name)
                continue
            suffix = path.suffix.lower()
            if suffix in MODEL_SOURCE_SUFFIXES:
                ignored.add(name)
            elif ignore_textures and suffix in TEXTURE_SUFFIXES:
                ignored.add(name)

        return ignored

    return ignore


def _get_asset_type(path: Path) -> int | None:
    name = path.name.lower()
    if name.endswith(".meta.json") or name == "assets.json":
        return None
    if any(part.lower().endswith(".terrain") for part in path.parent.parts):
        return None
    if name.endswith(TERRAIN_SOURCE_SUFFIX):
        return ASSET_TYPE_TERRAIN
    if name.endswith(MATERIAL_SOURCE_SUFFIX):
        return ASSET_TYPE_MATERIAL
    if name.endswith(SCATTER_SOURCE_SUFFIX):
        return ASSET_TYPE_SCATTER_DATA

    return ASSET_TYPE_BY_SUFFIX.get(path.suffix.lower())


def _get_runtime_path(asset_type: int, relative_path: str) -> str:
    lower_path = relative_path.lower()
    if asset_type == ASSET_TYPE_MODEL:
        if lower_path.endswith(".glb"):
            return "assets/" + relative_path[:-4] + ".mdl"

        if lower_path.endswith(".gltf"):
            return "assets/" + relative_path[:-5] + ".mdl"
    elif asset_type == ASSET_TYPE_MATERIAL:
        if lower_path.endswith(MATERIAL_SOURCE_SUFFIX):
            return (
                "assets/"
                + relative_path[: -len(MATERIAL_SOURCE_SUFFIX)]
                + ".mat"
            )
    elif asset_type == ASSET_TYPE_SCATTER_DATA:
        if lower_path.endswith(SCATTER_SOURCE_SUFFIX):
            return (
                "assets/"
                + relative_path[: -len(SCATTER_SOURCE_SUFFIX)]
                + ".scat"
            )
    elif asset_type == ASSET_TYPE_TERRAIN:
        if lower_path.endswith(TERRAIN_SOURCE_SUFFIX):
            return (
                "assets/"
                + relative_path[: -len(TERRAIN_SOURCE_SUFFIX)]
                + ".terw"
            )

    return "assets/" + relative_path


def _parse_guid(value: object) -> bytes | None:
    if (
        not isinstance(value, str)
        or GUID_PATTERN.fullmatch(value) is None
        or value == "0" * 32
    ):
        return None

    return bytes.fromhex(value)


def _read_or_create_guid(path: Path) -> bytes | None:
    sidecar = path.with_name(path.name + ".meta.json")
    if sidecar.is_file():
        try:
            document = json.loads(sidecar.read_text(encoding="utf-8"))
        except (OSError, ValueError) as error:
            print(f"[ERROR] Invalid asset sidecar {sidecar}: {error}")

            return None

        guid = _parse_guid(
            document.get("guid") if isinstance(document, dict) else None
        )
        if guid is None:
            print(f"[ERROR] Invalid guid in asset sidecar {sidecar}")

            return None

        return guid
    else:
        guid = uuid.uuid4().hex
        try:
            sidecar.write_text(
                json.dumps({"guid": guid}) + "\n",
                encoding="utf-8",
            )
        except OSError as error:
            print(f"[ERROR] Failed to write asset sidecar {sidecar}: {error}")

            return None

    return bytes.fromhex(guid)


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
        outputs = [
            fonts_dir / "font_atlas.png",
            fonts_dir / "font_atlas.metrics",
            fonts_dir / "font_atlas_mono.png",
            fonts_dir / "font_atlas_mono.metrics",
        ]
        inputs = [
            fonts_dir / "Roboto-Regular.ttf",
            fonts_dir / "LiberationMono-Regular.ttf",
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
            )
            for directory in self._extra_asset_dirs
        )

    def _generate_asset_database(self) -> bool:
        entries: list[tuple[bytes, int, str]] = []
        seen: dict[bytes, Path] = {}
        for directory in self._extra_asset_dirs:
            if not directory.is_dir():
                continue

            for path in sorted(directory.rglob("*")):
                if not path.is_file():
                    continue

                asset_type = _get_asset_type(path)
                if asset_type is None:
                    continue

                guid = _read_or_create_guid(path)
                if guid is None:
                    return False

                first = seen.get(guid)
                if first is not None:
                    print(
                        f"[ERROR] Duplicate asset guid {guid.hex()} "
                        f"for {first} and {path}"
                    )

                    return False

                seen[guid] = path
                relative = path.relative_to(directory).as_posix()
                entries.append(
                    (guid, asset_type, _get_runtime_path(asset_type, relative))
                )

        entries.sort(key=lambda entry: entry[0])
        data = bytearray(ASSET_DATABASE_MAGIC)
        data += struct.pack("<II", ASSET_DATABASE_VERSION, len(entries))
        for guid, asset_type, asset_path in entries:
            path_bytes = asset_path.encode("utf-8")
            if not 1 <= len(path_bytes) <= 1023:
                print(
                    f"[ERROR] Invalid asset path length "
                    f"{len(path_bytes)} bytes: {asset_path}"
                )

                return False

            data += guid
            data += struct.pack("<BH", asset_type, len(path_bytes))
            data += path_bytes

        output_path = self._output_dir / "assets" / "assets.db"
        try:
            output_path.parent.mkdir(parents=True, exist_ok=True)
            output_path.write_bytes(bytes(data))
        except OSError as error:
            print(f"[ERROR] Failed to write asset database {output_path}: {error}")

            return False

        return True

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
                _make_ignore(True, True),
            ),
            (self._build_dir / "assets", Path("assets"), _make_ignore(False, False)),
            (
                self._build_dir / "imported",
                Path("assets"),
                _make_ignore(False, False),
            ),
            (
                content_dir / "engine" / "scripts",
                Path("scripts") / "engine",
                None,
            ),
            (content_dir / "scripts", Path("scripts"), None),
        ]

        copies.extend(
            (directory, Path("assets"), _make_ignore(True, True))
            for directory in self._extra_asset_dirs
        )

        for src, dst, ignore in copies:
            if src.is_dir():
                shutil.copytree(
                    src,
                    self._output_dir / dst,
                    dirs_exist_ok=True,
                    ignore=ignore,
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

        if not self._generate_asset_database():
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