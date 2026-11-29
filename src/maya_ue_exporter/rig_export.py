"""Export a skeletal mesh and rig."""

import os
from maya import cmds

from .auxiliary_functions import (
    export_selected, export_settings, output_directory, set_animation_enabled, set_option, validate_name_component,
)


def output_path(folder, name):
    directory = output_directory(folder)
    name = validate_name_component(name, "Name")
    return os.path.join(directory, f"{name}_Rig.fbx")


def export_rig(output_path, joints, mesh_transforms):
    """Export selected mesh and skeleton without baking animation."""
    if not mesh_transforms:
        raise ValueError("Capture at least one mesh for Rig export.")
    nodes = list(joints) + _mesh_export_nodes(mesh_transforms)

    with export_settings():
        set_animation_enabled(False)
        set_option("FBXExportAnimationOnly", False)
        set_option("FBXExportBakeComplexAnimation", False)
        set_option("FBXExportBakeResampleAnimation", False)
        set_option("FBXExportSkins", True)
        set_option("FBXExportShapes", True)
        set_option("FBXExportSmoothingGroups", True)
        set_option("FBXExportInputConnections", False)
        export_selected(output_path, nodes)


def _mesh_export_nodes(mesh_transforms):
    nodes = list(mesh_transforms)
    for transform in mesh_transforms:
        nodes.extend(
            cmds.listRelatives(
                transform,
                shapes=True,
                noIntermediate=True,
                fullPath=True,
                type="mesh",
            )
            or []
        )
    return nodes
