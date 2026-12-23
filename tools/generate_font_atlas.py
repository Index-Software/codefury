#!/usr/bin/env python3
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from convert_font_atlas import convert

PROJECT_ROOT = Path(__file__).resolve().parents[1]
FONTS_DIR = PROJECT_ROOT / "content" / "engine" / "assets" / "fonts"

FONT_SPECS = (
    ("Roboto-Regular.ttf", "font_atlas"),
    ("LiberationMono-Regular.ttf", "font_atlas_mono"),
)

ATLAS_SIZE = 48
ATLAS_DIMENSIONS = (512, 512)
DISTANCE_RANGE = 12
OUTER_PADDING = 4


def find_generator() -> str | None:
    from_env = os.environ.get("MSDF_ATLAS_GEN")
    if from_env:
        return from_env

    tools_generator = PROJECT_ROOT / "tools" / "msdf-atlas-gen" / "msdf-atlas-gen"
    if tools_generator.is_file():
        return str(tools_generator)

    return shutil.which("msdf-atlas-gen")


def _generate_font(generator: str, font_name: str, atlas_name: str) -> int:
    font_path = FONTS_DIR / font_name
    atlas_path = FONTS_DIR / f"{atlas_name}.png"
    metrics_path = FONTS_DIR / f"{atlas_name}.metrics"

    with tempfile.TemporaryDirectory() as temp_dir:
        json_path = Path(temp_dir) / f"{atlas_name}.json"

        command = [
            generator,
            "-font", str(font_path),
            "-type", "mtsdf",
            "-format", "png",
            "-dimensions", str(ATLAS_DIMENSIONS[0]), str(ATLAS_DIMENSIONS[1]),
            "-size", str(ATLAS_SIZE),
            "-pxrange", str(DISTANCE_RANGE),
            "-outerpxpadding", str(OUTER_PADDING),
            "-yorigin", "top",
            "-imageout", str(atlas_path),
            "-json", str(json_path),
        ]

        print(" ".join(command))
        result = subprocess.run(command)
        if result.returncode != 0:
            print(f"[ERROR] The atlas generator failed for {font_name}.")

            return result.returncode

        return convert(json_path, metrics_path)


def generate() -> int:
    generator = find_generator()
    if not generator:
        print(
            "[ERROR] msdf-atlas-gen not found, run tools/build_msdf_atlas_gen.sh "
            "or set MSDF_ATLAS_GEN.",
        )

        return 1

    for font_name, atlas_name in FONT_SPECS:
        result = _generate_font(generator, font_name, atlas_name)
        if result != 0:
            return result

    return 0


if __name__ == "__main__":
    sys.exit(generate())