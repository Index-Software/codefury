# Copyright the Index Software contributors
# SPDX-License-Identifier: GPL-3.0-or-later
from collections.abc import Iterable, Sequence
from pathlib import Path
import re
import subprocess
import tempfile

try:
    import bpy
    from bpy.props import BoolProperty, StringProperty
    from bpy.types import AddonPreferences, Operator
except ImportError:
    bpy = None
    BoolProperty = None
    StringProperty = None
    AddonPreferences = object
    Operator = object

EXPECTED_FORMAT_VERSION = 1
LOG_TEXT_NAME = "model_tools log"
_MODEL_SUFFIXES = (".glb", ".gltf", ".blend", ".mdl")


def build_export_arguments(
    filepath: Path | str,
    use_selection: bool = False,
    apply_modifiers: bool = True,
) -> dict[str, object]:
    return {
        "filepath": str(filepath),
        "export_format": "GLB",
        "use_selection": bool(use_selection),
        "export_apply": bool(apply_modifiers),
        "export_yup": True,
    }


def find_mdlgen(engine_dir: Path | str | None) -> Path | None:
    if engine_dir is None or not str(engine_dir).strip():
        return None

    root = Path(engine_dir)
    for name in ("mdlgen", "mdlgen.exe"):
        candidate = root / "build" / "tools" / name
        if candidate.is_file():
            return candidate

    return None


def parse_mdlgen_version(output: str) -> tuple[int, int]:
    tool_match = re.search(r"(?m)^mdlgen[ \t]+(\d+)[ \t]*$", output)
    model_match = re.search(r"(?m)^model[ \t]+(\d+)[ \t]*$", output)
    if tool_match is None or model_match is None:
        raise ValueError(f"could not parse mdlgen --version output: {output!r}")

    return int(tool_match.group(1)), int(model_match.group(1))


def check_version_compatible(
    tool_version: int,
    format_version: int,
    expected_format_version: int = EXPECTED_FORMAT_VERSION,
) -> bool:
    return int(format_version) == int(expected_format_version)


def get_mdlgen_version(mdlgen_path: Path | str) -> tuple[int, int]:
    result = subprocess.run(
        [str(mdlgen_path), "--version"],
        capture_output=True,
        text=True,
        errors="replace",
        check=False,
    )
    if result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        raise RuntimeError(f"mdlgen --version failed ({result.returncode}): {detail}")

    return parse_mdlgen_version(result.stdout)


def run_mdlgen(
    mdlgen_path: Path | str,
    glb_path: Path | str,
    mdl_path: Path | str,
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(mdlgen_path), str(glb_path), str(mdl_path)],
        capture_output=True,
        text=True,
        errors="replace",
        check=False,
    )


def parse_mdlgen_output(output: str) -> dict[str, int] | None:
    match = re.search(
        r":\s*(\d+)\s+vertices,\s*(\d+)\s+indices,\s*"
        r"(\d+)\s+submeshes,\s*(\d+)\s+materials",
        output,
    )
    if match is None:
        return None

    return {
        "vertices": int(match.group(1)),
        "indices": int(match.group(2)),
        "submeshes": int(match.group(3)),
        "materials": int(match.group(4)),
    }


def sanitize_model_name(raw: str | Path) -> str:
    name = str(raw).strip()
    if not name:
        raise ValueError("model name is empty")

    if "/" in name or "\\" in name or "\x00" in name:
        raise ValueError(f"invalid model name {raw!r}: path separators are not allowed")

    lowered = name.lower()
    for suffix in _MODEL_SUFFIXES:
        if lowered.endswith(suffix):
            name = name[: -len(suffix)]
            break

    name = name.strip()
    if not name or name in {".", ".."}:
        raise ValueError(f"invalid model name {raw!r}")

    return name


def resolve_export_name(
    name_override: str,
    blend_filepath: Path | str | None,
    active_object_name: str | None,
) -> str:
    if name_override and str(name_override).strip():
        return sanitize_model_name(name_override)

    if blend_filepath:
        stem = Path(blend_filepath).stem
        if stem.strip():
            return sanitize_model_name(stem)

    if active_object_name and str(active_object_name).strip():
        return sanitize_model_name(active_object_name)

    raise ValueError(
        "no export name: set a name, save the blend file, or select an object"
    )


def build_glb_path(content_dir: Path | str, raw_name: str) -> Path:
    models_dir = Path(content_dir) / "assets" / "models"
    return models_dir / f"{sanitize_model_name(raw_name)}.glb"


def build_mdl_path(glb_path: Path | str) -> Path:
    return Path(glb_path).with_suffix(".mdl")


def collect_exportable_objects(
    objects: Iterable[object],
    selected_objects: Iterable[object],
    use_selection: bool,
) -> list[object]:
    candidates = list(selected_objects) if use_selection else list(objects)
    return [obj for obj in candidates if getattr(obj, "type", None) == "MESH"]


def find_armature_problem(objects: Iterable[object]) -> str | None:
    for obj in objects:
        if getattr(obj, "type", None) == "ARMATURE":
            return str(getattr(obj, "name", "<unnamed>"))

        modifiers = getattr(obj, "modifiers", None) or []
        for modifier in modifiers:
            if getattr(modifier, "type", None) == "ARMATURE":
                return str(getattr(obj, "name", "<unnamed>"))

    return None


def find_non_principled_materials(objects: Iterable[object]) -> list[str]:
    names: list[str] = []
    seen: set[str] = set()
    for obj in objects:
        materials = getattr(getattr(obj, "data", None), "materials", None) or []
        for material in materials:
            if material is None:
                continue

            name = str(getattr(material, "name", "<unnamed>"))
            if name in seen:
                continue

            seen.add(name)
            nodes = getattr(getattr(material, "node_tree", None), "nodes", None) or []
            has_principled = any(
                getattr(node, "type", None) == "BSDF_PRINCIPLED" for node in nodes
            )
            if not has_principled:
                names.append(name)

    return names


def write_log_text_block(context: object, text: str) -> None:
    texts = context.blend_data.texts
    block = texts.get(LOG_TEXT_NAME)
    if block is None:
        block = texts.new(LOG_TEXT_NAME)

    block.clear()
    block.write(text)


def get_addon_classes() -> tuple[type, ...]:
    if bpy is None:
        return ()

    return (ModelToolsPreferences, ExportModelOperator)


if bpy is not None:

    class ModelToolsPreferences(AddonPreferences):
        bl_idname = __package__ or "model_tools"
        engine_dir: StringProperty(
            name="Engine folder",
            subtype="DIR_PATH",
            default="",
        )
        content_dir: StringProperty(
            name="Content folder",
            subtype="DIR_PATH",
            default="",
        )

        def draw(self, context: object) -> None:
            layout = self.layout
            layout.prop(self, "engine_dir")
            layout.prop(self, "content_dir")

    class ExportModelOperator(Operator):
        bl_idname = "export_scene.model_tools"
        bl_label = "Export Model"
        bl_description = "Export a GLB model source and check it with mdlgen"
        bl_options = {"REGISTER"}

        name: StringProperty(
            name="Name",
            description="Model name (default: blend file name)",
            default="",
        )
        use_selection: BoolProperty(
            name="Selected Only",
            default=False,
        )
        apply_modifiers: BoolProperty(
            name="Apply Modifiers",
            default=True,
        )

        def invoke(self, context: object, event: object) -> set[str]:
            if getattr(context, "window", None) is not None:
                return context.window_manager.invoke_props_dialog(self, event)

            return self.execute(context)

        def draw(self, context: object) -> None:
            layout = self.layout
            layout.prop(self, "name")
            layout.prop(self, "use_selection")
            layout.prop(self, "apply_modifiers")

        def _finish(
            self,
            context: object,
            log_lines: Sequence[str],
            status: set[str],
            report_type: str,
            message: str,
        ) -> set[str]:
            self.report({report_type}, message)
            write_log_text_block(context, "\n".join(log_lines) + "\n")

            return status

        def execute(self, context: object) -> set[str]:
            log_lines: list[str] = []
            package = __package__ or "model_tools"
            try:
                preferences = context.preferences.addons[package].preferences
            except (KeyError, AttributeError):
                preferences = None

            engine_dir = getattr(preferences, "engine_dir", "") if preferences else ""
            content_dir = getattr(preferences, "content_dir", "") if preferences else ""
            if not str(engine_dir).strip() or not str(content_dir).strip():
                log_lines.append(
                    "Engine and content folders must be set in the add-on preferences."
                )
                return self._finish(
                    context,
                    log_lines,
                    {"CANCELLED"},
                    "ERROR",
                    "Set the engine and content folders in the Model Export Tools "
                    "preferences",
                )

            scene_objects = list(context.scene.objects)
            selected_objects = list(context.selected_objects)
            candidates = selected_objects if self.use_selection else scene_objects
            armature_problem = find_armature_problem(candidates)
            if armature_problem is not None:
                message = f"Armature or skinning is not supported: {armature_problem}"
                log_lines.append(message)
                return self._finish(context, log_lines, {"CANCELLED"}, "ERROR", message)

            exportables = collect_exportable_objects(
                scene_objects,
                selected_objects,
                bool(self.use_selection),
            )
            if not exportables:
                message = "Nothing exportable: no mesh objects"
                if self.use_selection:
                    message += " are selected"
                log_lines.append(message)
                return self._finish(context, log_lines, {"CANCELLED"}, "ERROR", message)

            material_warnings = find_non_principled_materials(exportables)
            for material_name in material_warnings:
                log_lines.append(
                    f"Warning: material {material_name} has no Principled "
                    "BSDF base color"
                )

            active = context.active_object
            active_name = getattr(active, "name", None) if active is not None else None
            try:
                model_name = resolve_export_name(
                    self.name,
                    getattr(context.blend_data, "filepath", ""),
                    active_name,
                )
                glb_path = build_glb_path(content_dir, model_name)
            except ValueError as error:
                log_lines.append(str(error))
                return self._finish(
                    context, log_lines, {"CANCELLED"}, "ERROR", str(error)
                )

            log_lines.append(f"Exporting GLB: {glb_path}")
            arguments = build_export_arguments(
                glb_path,
                use_selection=bool(self.use_selection),
                apply_modifiers=bool(self.apply_modifiers),
            )
            try:
                glb_path.parent.mkdir(parents=True, exist_ok=True)
                result = bpy.ops.export_scene.gltf(**arguments)
            except (AttributeError, OSError, RuntimeError, TypeError) as error:
                message = f"GLB export failed: {error}"
                log_lines.append(message)
                return self._finish(context, log_lines, {"CANCELLED"}, "ERROR", message)
            if "CANCELLED" in result or not glb_path.is_file():
                message = f"GLB export failed or was cancelled: {glb_path}"
                log_lines.append(message)
                return self._finish(context, log_lines, {"CANCELLED"}, "ERROR", message)

            mdlgen_path = find_mdlgen(engine_dir)
            if mdlgen_path is None:
                expected = Path(engine_dir) / "build" / "tools" / "mdlgen"
                message = (
                    f"mdlgen not found at {expected}. Build it from the engine "
                    "checkout: tools/generate_assets.py builds build/tools/mdlgen"
                )
                log_lines.append(message)
                return self._finish(context, log_lines, {"CANCELLED"}, "ERROR", message)

            try:
                tool_version, format_version = get_mdlgen_version(mdlgen_path)
            except (OSError, RuntimeError, ValueError) as error:
                log_lines.append(str(error))
                return self._finish(
                    context, log_lines, {"CANCELLED"}, "ERROR", str(error)
                )

            log_lines.append(f"mdlgen {tool_version}, model format {format_version}")
            if not check_version_compatible(tool_version, format_version):
                message = (
                    f"mdlgen format version {format_version} is not compatible with "
                    f"expected format version {EXPECTED_FORMAT_VERSION}"
                )
                log_lines.append(message)
                return self._finish(context, log_lines, {"CANCELLED"}, "ERROR", message)

            temp_path: Path | None = None
            try:
                with tempfile.NamedTemporaryFile(
                    dir=str(glb_path.parent),
                    prefix=f"{glb_path.stem}.",
                    suffix=".mdl",
                    delete=False,
                ) as temporary:
                    temp_path = Path(temporary.name)

                log_lines.append(f"Running: mdlgen {glb_path} {temp_path}")
                try:
                    completed = run_mdlgen(mdlgen_path, glb_path, temp_path)
                except OSError as error:
                    log_lines.append(str(error))
                    return self._finish(
                        context,
                        log_lines,
                        {"CANCELLED"},
                        "ERROR",
                        f"Failed to run mdlgen: {error}",
                    )

                if completed.stdout.strip():
                    log_lines.append(completed.stdout.strip())
                if completed.stderr.strip():
                    log_lines.append(completed.stderr.strip())

                if completed.returncode != 0:
                    detail = (completed.stderr or completed.stdout).strip()
                    first_line = detail.splitlines()[0] if detail else "no output"
                    message = f"mdlgen failed: {first_line}"
                    return self._finish(
                        context, log_lines, {"CANCELLED"}, "ERROR", message
                    )

                counts = parse_mdlgen_output(completed.stdout)
                if counts is not None:
                    message = (
                        f"Exported {glb_path.name}: {counts['vertices']} vertices, "
                        f"{counts['indices']} indices, "
                        f"{counts['submeshes']} submeshes, "
                        f"{counts['materials']} materials"
                    )
                elif completed.stdout.strip():
                    message = completed.stdout.strip().splitlines()[0]
                else:
                    message = f"Exported {glb_path.name}: mdlgen check passed"

                if material_warnings:
                    message += (
                        f" ({len(material_warnings)} material warning(s), see log)"
                    )

                return self._finish(context, log_lines, {"FINISHED"}, "INFO", message)
            finally:
                if temp_path is not None:
                    temp_path.unlink(missing_ok=True)
