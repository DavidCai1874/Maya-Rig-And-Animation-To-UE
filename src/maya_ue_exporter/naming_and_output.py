"""Output folder controls for the Maya exporter."""

import os
from maya import cmds


def default_output_directory():
    """Use the scene directory, falling back to the Maya project root."""
    scene_path = cmds.file(query=True, sceneName=True) or ""
    if scene_path:
        return os.path.dirname(scene_path)
    return cmds.workspace(query=True, rootDirectory=True) or ""


def ue_staging_directory(root):
    content = os.path.join(root.strip(), "Content")
    if not root.strip() or not os.path.isdir(content):
        raise ValueError("Choose a UE project folder containing Content.")
    return os.path.normpath(os.path.join(content, "Temporal"))
