"""Store and resolve exporter settings for a saved Maya scene."""

import json
import os
import re
import tempfile

from maya import cmds
from .selection import CapturedSelection, group_optional_joints
from .auxiliary_functions import mesh_transforms_below, scene_path, validate_name_component


def default_save_path(captured_scene, name):
    scene = scene_path()
    if not scene:
        raise ValueError("Save the Maya scene before saving rig info.")
    if captured_scene and captured_scene != scene:
        raise ValueError("Capture the rig in the current scene first.")
    name = validate_name_component(name, "Name")
    return os.path.join(os.path.dirname(scene), name + ".rig-info.json")


def selected_paths_for_info():
    paths = []
    for node in cmds.ls(selection=True, objectsOnly=True, long=True) or []:
        if not node.startswith("|"):
            continue
        if cmds.nodeType(node) != "mesh":
            paths.append(node)
        paths.extend(mesh_transforms_below(node))
    return list(dict.fromkeys(paths))


def save(path, capture, profile, selected_paths, **settings):
    data = dict(settings, format=1, scene=scene_path(), selected_paths=selected_paths,
                joints=[describe(n) for n in capture.joints],
                meshes=[describe(n) for n in capture.mesh_transforms], profile=None)
    if profile is not None:
        indices = {node: i for i, node in enumerate(capture.joints)}
        data["profile"] = [indices[node] for node in profile]

    temp = tempfile.NamedTemporaryFile(mode="w", encoding="utf-8",
                                       dir=os.path.dirname(os.path.abspath(path)), delete=False)
    try:
        with temp as stream:
            json.dump(data, stream, ensure_ascii=False, indent=2)
        os.replace(temp.name, path)
    finally:
        if os.path.exists(temp.name):
            os.remove(temp.name)


def describe(node):
    if not cmds.objExists(node):
        raise ValueError("Missing captured node: " + node)
    return dict(path=node, uuid=cmds.ls(node, uuid=True)[0], reference=reference_id(node))


def load(path):
    with open(path, encoding="utf-8") as stream:
        data = json.load(stream)
    if data["format"] != 1 or not scene_path() or data["scene"] != scene_path():
        raise ValueError("Open the saved Maya scene for this info file.")
    validate_name_component(data["name"], "Name")
    for key in ("name", "sequence", "output"):
        if not isinstance(data[key], str):
            raise ValueError("Invalid " + key)
    for key, low, high in (("start", -1000000, 1000000), ("end", -1000000, 1000000),
                           ("version", 1, 2147483647)):
        if type(data[key]) is not int or not low <= data[key] <= high:
            raise ValueError("Invalid " + key)
    missing = []
    if "selected_paths" in data:
        paths = data["selected_paths"]
        if not isinstance(paths, list) or not all(isinstance(p, str) and p.startswith("|") for p in paths):
            raise ValueError("Invalid saved selection.")
        missing.extend(p for p in paths if p not in (cmds.ls(p, long=True) or []))
    resolved = {}
    for key in ("joints", "meshes"):
        nodes = []
        for record in data[key]:
            node = resolve(record, mesh=key == "meshes")
            if node is None:
                missing.append(record["path"])
            nodes.append(node)
        resolved[key] = nodes
    if missing:
        raise ValueError("Missing or ambiguous nodes:\n" + "\n".join(missing))
    joints = resolved["joints"]
    required, groups = group_optional_joints(joints)
    capture = CapturedSelection(joints, resolved["meshes"], required, groups)
    if not joints or not isinstance(data["groups"], list) or set(data["groups"]).difference(groups):
        raise ValueError("The saved IK/FK groups do not match the scene.")
    if not isinstance(data["exports"], list) or not all(isinstance(p, str) for p in data["exports"]):
        raise ValueError("Invalid export history.")
    profile = data["profile"]
    if profile is not None:
        if not isinstance(profile, list) or not all(type(i) is int and 0 <= i < len(joints) for i in profile):
            raise ValueError("Invalid exported rig profile.")
        profile = tuple(joints[i] for i in profile)
    if "selected_paths" in data:
        selected = data["selected_paths"]
    else:
        selected = capture.joints_for_groups(data["groups"]) + capture.mesh_transforms
    if selected:
        cmds.select(selected, replace=True, noExpand=True)
    else:
        cmds.select(clear=True)
    return data, capture, profile


def resolve(record, mesh):
    path = record["path"]
    uid = record["uuid"]
    if not isinstance(path, str) or not path.startswith("|") or not re.fullmatch(
        r"[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}", uid
    ):
        raise ValueError("Invalid saved node identity.")
    matches = cmds.ls(uid, long=True, allPaths=True) or []
    if cmds.objExists(path) and cmds.ls(path, uuid=True) == [uid]:
        matches.append(path)
    candidates = {node for node in matches if reference_id(node) == record["reference"]}
    if path in candidates:
        node = path
    elif len(candidates) == 1:
        node = candidates.pop()
    else:
        return None
    if mesh:
        return node if cmds.listRelatives(node, shapes=True, noIntermediate=True, type="mesh") else None
    return node if cmds.nodeType(node) == "joint" else None


def reference_id(node):
    if cmds.referenceQuery(node, isNodeReferenced=True):
        ref = cmds.referenceQuery(node, referenceNode=True)
        return cmds.ls(ref, uuid=True)[0]
    return None
