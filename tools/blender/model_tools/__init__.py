# Copyright the Index Software contributors
# SPDX-License-Identifier: GPL-3.0-or-later
bl_info = {
    "name": "Model Export Tools",
    "author": "Index Software contributors",
    "version": (1, 0, 0),
    "blender": (4, 2, 0),
    "location": "File > Export > Model Export Tools",
    "description": "Export a GLB model source and check it with mdlgen",
    "category": "Import-Export",
}


def menu_func_export(self: object, context: object) -> None:
    self.layout.operator("export_scene.model_tools", text="Model Export Tools (.glb)")


def register() -> None:
    import bpy

    from .export import get_addon_classes

    classes = get_addon_classes()
    if not classes:
        raise RuntimeError("bpy is not available")

    for addon_class in classes:
        bpy.utils.register_class(addon_class)

    bpy.types.TOPBAR_MT_file_export.append(menu_func_export)


def unregister() -> None:
    import bpy

    from .export import get_addon_classes

    bpy.types.TOPBAR_MT_file_export.remove(menu_func_export)
    for addon_class in reversed(get_addon_classes()):
        bpy.utils.unregister_class(addon_class)
