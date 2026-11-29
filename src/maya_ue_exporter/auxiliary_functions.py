"""Helpers shared by multiple exporter sections."""

import os
import re
from contextlib import contextmanager

from maya import cmds, mel


# File naming
_INVALID_FILE_CHARS_RE = re.compile(r'[<>:"/\\|?*]')


def validate_name_component(value, label):
    """Validate one user-controlled filename component and return it."""
    value = value.strip()
    if not value:
        raise ValueError("{} is required.".format(label))
    if _INVALID_FILE_CHARS_RE.search(value):
        raise ValueError("{} contains an invalid filename character.".format(label))
    if value.endswith((".", " ")):
        raise ValueError("{} cannot end with a dot or space.".format(label))
    return value


def output_directory(value):
    if not value.strip():
        raise ValueError("Output Folder is required.")
    return os.path.normpath(value.strip())


# Scene queries
def scene_path():
    path = cmds.file(query=True, sceneName=True)
    return os.path.normcase(os.path.abspath(path)) if path else ""


def mesh_transforms_below(node):
    if cmds.nodeType(node) == "mesh":
        return [node.rsplit("|", 1)[0]]
    shapes = cmds.ls(node, dag=True, type="mesh", noIntermediate=True, long=True, allPaths=True) or []
    return list(dict.fromkeys(shape.rsplit("|", 1)[0] for shape in shapes if shape.startswith(node + "|")))


# FBX settings and file writing
_PRESERVED_SETTINGS = (
    "FBXExportAnimationOnly",
    "FBXExportBakeComplexAnimation",
    "FBXExportBakeComplexStart",
    "FBXExportBakeComplexEnd",
    "FBXExportBakeComplexStep",
    "FBXExportBakeResampleAnimation",
    "FBXExportSkins",
    "FBXExportShapes",
    "FBXExportConstraints",
    "FBXExportCameras",
    "FBXExportLights",
    "FBXExportInputConnections",
    "FBXExportIncludeChildren",
    "FBXExportEmbeddedTextures",
    "FBXExportSmoothingGroups",
)

_ANIMATION_PROPERTY = "Export|IncludeGrp|Animation"


@contextmanager
def export_settings():
    _ensure_fbx_plugin()
    with _preserve_export_state():
        _prepare_common_options()
        yield


def _ensure_fbx_plugin():
    if not cmds.pluginInfo("fbxmaya", query=True, loaded=True):
        cmds.loadPlugin("fbxmaya")


@contextmanager
def _preserve_export_state():
    original_selection = cmds.ls(selection=True, long=True) or []
    saved_options = []
    saved_animation_enabled = mel.eval(
        "FBXProperty {} -q;".format(_ANIMATION_PROPERTY)
    )
    for command in _PRESERVED_SETTINGS:
        try:
            saved_options.append(
                (command, mel.eval(f"{command} -q;"))
            )
        except RuntimeError:
            pass

    try:
        yield
    finally:
        try:
            set_animation_enabled(saved_animation_enabled)
        except RuntimeError:
            pass
        for set_command, value in reversed(saved_options):
            try:
                set_option(set_command, value)
            except RuntimeError:
                pass
        cmds.select(clear=True)
        if original_selection:
            cmds.select(original_selection, replace=True, noExpand=True)


def _prepare_common_options():
    set_option("FBXExportConstraints", False)
    set_option("FBXExportCameras", False)
    set_option("FBXExportLights", False)
    set_option("FBXExportEmbeddedTextures", False)
    set_option("FBXExportIncludeChildren", False)


def set_animation_enabled(value):
    mel.eval(
        "FBXProperty {} -v {};".format(_ANIMATION_PROPERTY, _mel_value(value))
    )


def set_option(command, value):
    mel.eval("{} -v {};".format(command, _mel_value(value)))


def _mel_value(value):
    if isinstance(value, bool):
        return "true" if value else "false"
    return str(value)


def export_selected(output_path, nodes):
    if not nodes:
        raise ValueError("There are no nodes to export.")
    output_directory = os.path.dirname(output_path)
    if not os.path.isdir(output_directory):
        os.makedirs(output_directory)

    temporary_path = _temporary_fbx_path(output_path)
    if os.path.exists(temporary_path):
        os.remove(temporary_path)

    try:
        cmds.select(clear=True)
        cmds.select(nodes, replace=True, noExpand=True)
        mel_path = temporary_path.replace("\\", "/").replace('"', '\\"')
        mel.eval('FBXExport -f "{}" -s;'.format(mel_path))
        if not os.path.isfile(temporary_path) or os.path.getsize(temporary_path) == 0:
            raise RuntimeError("Maya did not create a valid FBX file.")
        os.replace(temporary_path, output_path)
    finally:
        if os.path.exists(temporary_path):
            os.remove(temporary_path)


def _temporary_fbx_path(output_path):
    stem, extension = os.path.splitext(output_path)
    return "{}.tmp{}".format(stem, extension or ".fbx")
