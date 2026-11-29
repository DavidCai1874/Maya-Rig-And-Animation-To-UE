"""Export a baked animation for the selected frame range."""

import os
import re
from contextlib import contextmanager
from maya import cmds, mel

from .auxiliary_functions import (
    export_selected, export_settings, output_directory, set_animation_enabled, set_option, validate_name_component,
)


def output_path(folder, name, sequence, version):
    directory = output_directory(folder)
    name = validate_name_component(name, "Name")
    sequence = validate_name_component(sequence, "Sequence Name")
    return os.path.join(directory, f"{name}_{sequence}_V{version:03d}.fbx")


def check_profile(joints, rig_profile):
    if rig_profile is not None and tuple(joints) != rig_profile:
        raise ValueError(
            "IK/FK selection differs from the last Rig export. "
            "Restore the same options or capture the selection again."
        )


def timeline_range():
    """Return Maya's current playback range as whole frames."""
    start = int(round(cmds.playbackOptions(query=True, minTime=True)))
    end = int(round(cmds.playbackOptions(query=True, maxTime=True)))
    return start, end


@contextmanager
def _animation_take(start_frame, end_frame):
    """Crop the exported take, not just the range sampled by the baker."""
    saved_takes = mel.eval("FBXExportSplitAnimationIntoTakes -q;") or []
    saved_delete = mel.eval("FBXExportDeleteOriginalTakeOnSplitAnimation -q;")
    # Parse before changing any settings so existing takes can be restored.
    takes = []
    for entry in saved_takes:
        match = re.fullmatch(r"name=(.*) start=(\S+) end=(\S+)", entry)
        if match is None:
            raise RuntimeError("Cannot preserve FBX take settings: {}".format(entry))
        takes.append(match.groups())
    try:
        mel.eval("FBXExportSplitAnimationIntoTakes -c;")
        set_option("FBXExportDeleteOriginalTakeOnSplitAnimation", True)
        mel.eval('FBXExportSplitAnimationIntoTakes -v "Animation" {} {};'.format(
            int(start_frame), int(end_frame)
        ))
        yield
    finally:
        mel.eval("FBXExportSplitAnimationIntoTakes -c;")
        for name, start, end in takes:
            name = name.replace("\\", "\\\\").replace('"', '\\"')
            mel.eval('FBXExportSplitAnimationIntoTakes -v "{}" {} {};'.format(
                name, start, end
            ))
        set_option("FBXExportDeleteOriginalTakeOnSplitAnimation", saved_delete)


def export_animation(output_path, joints, start_frame, end_frame):
    """Export only skeleton animation and bake the requested frame range."""
    if start_frame > end_frame:
        raise ValueError("Animation start frame must not exceed end frame.")

    with export_settings():
        set_animation_enabled(True)
        set_option("FBXExportAnimationOnly", False)
        set_option("FBXExportBakeComplexAnimation", True)
        set_option("FBXExportBakeComplexStart", int(start_frame))
        set_option("FBXExportBakeComplexEnd", int(end_frame))
        set_option("FBXExportBakeComplexStep", 1)
        set_option("FBXExportBakeResampleAnimation", True)
        set_option("FBXExportSkins", False)
        set_option("FBXExportShapes", False)
        set_option("FBXExportInputConnections", False)
        with _animation_take(start_frame, end_frame):
            export_selected(output_path, list(joints))
