# Maya Rig and Animation to UE

A dockable Maya tool for exporting Unreal Engine-ready rig and animation FBX files.

## Features

- Captures joint hierarchies and polygon meshes from the current Maya selection.
- Detects standalone uppercase `IK` and `FK` tokens and groups joints by their exact chain label.
- Groups numbered joints such as `L_Arm_IK_01` through `L_Arm_IK_04` into one `L_Arm_IK` checkbox.
- Exports a rig FBX containing the enabled joints and meshes, with animation disabled.
- Exports an animation FBX containing joints only, with the selected frame range baked at one sample per frame.
- Uses these export filenames:
  - `Name_Rig.fbx`
  - `Name_SequenceName_V001.fbx`
- Restores the original Maya selection and FBX export settings after each export.
- Writes through a temporary FBX before moving it to the final path.

## Compatibility

- No third-party Python dependencies.
- Targets Maya 2026 with its bundled PySide6.

## Installation and Launch

Open Maya's Script Editor, switch to the Python tab, and run:

```python
import sys

src_path = r"C:\path\to\Maya-Rig-And-Animation-To-UE\src"
if src_path not in sys.path:
    sys.path.insert(0, src_path)

import maya_ue_exporter
maya_ue_exporter.show()
```

The same code can be saved as a Maya Shelf button. The exporter loads Maya's bundled `fbxmaya` plug-in when it is first needed.

## Usage

1. Select the skeleton root and one or more meshes. Alternatively, select a group containing both the skeleton and meshes.
2. Click `Use Current Selection`.
3. Enable or disable the detected chains under `Optional IK / FK chains`.
4. Enter `Name` and choose an output folder.
5. Click `Export Rig` to export a mesh-and-skeleton FBX without animation.
6. For animation, enter `Sequence Name`, set the start and end frames, and click `Export Animation`.

`Use Timeline Range` copies Maya's current playback range into the animation fields.

Sequence Name unlocks once you capture joints and enter a valid rig Name. You can then export animation directly.

**Save Info...** writes a JSON file for the current saved Maya scene. It stores the captured joints and meshes, enabled IK/FK groups, names, output folder, frame range, next animation version, and paths of successful exports. The file dialog starts beside the scene. Open the same scene and click **Load Info...** to restore the settings and restore the viewport selection from the moment you clicked Save Info. Selecting a group saves its full DAG path and the transform paths of every mesh beneath it, including nested groups. Older files restore the enabled joints and captured meshes. For referenced characters, load the original reference instance first. The exporter reports missing or ambiguous nodes before changing the selection. Opening a fresh exporter window starts with default settings until you load a file.

Each window opens with animation version 001. Use the arrows to change it. A successful export advances the number by one. Repeating a rig export replaces the staged rig FBX. After a successful rig export, the window also remembers its joint profile and prevents animation export if the IK/FK selection has changed. Click `Use Current Selection` again to begin a new profile.

## Naming Examples

With `Name` set to `Hero`:

```text
Hero_Rig.fbx
```

With `Sequence Name` set to `Run_Fwd`:

```text
Hero_Run_Fwd_V001.fbx
```

An existing animation FBX requires confirmation before replacement.

## Code Structure

```text
src/maya_ue_exporter/
  __init__.py             # Shelf entry point: show()
  ui.py                   # Window sections, signals, dialogs and display state
  naming_and_output.py    # Default output folder and UE staging directory
  selection.py            # Rig capture and optional IK/FK groups
  rig_export.py           # Rig filename and mesh/skeleton FBX export
  animation_export.py     # Clip filename, timeline and baked FBX export
  session_info.py         # Save and restore settings, rig and viewport selection
  auxiliary_functions.py  # Shared path validation, scene queries and FBX operations
```

## Import into Unreal Engine 5.8

1. Copy `unreal/TemporalImporter` into your project's `Plugins` directory, build the Editor target and enable **Maya Temporal Importer**.
2. Use **Fill UE Path** in Maya to stage FBXs directly inside `Content/Temporal`. Reserve this directory for the importer. Dismiss any separate automatic import prompt in Unreal Editor.
3. Choose **Tools > Import from Temporal**. The importer checks the batch before creating assets. Unsupported or nested files, unrecognized names, existing rig conflicts, unresolved skeletons and FBX content errors block the batch. Each file issue lists its source path and reason. Click **Go To** beside it to open its containing folder in Windows Explorer, correct the file and run the command again.
4. After preflight passes, Interchange imports rigs under `/Game/_Universal_Assets/Characters/<Name>` and animations under that character's `Animations` folder using its Skeleton. **Go To** beside an imported asset directory opens it in the Content Browser.
5. After the batch is saved, the importer checks the staging tree for changes before clearing it. Import or save failures retain the sources. A failure during asset creation can leave earlier assets in the editor.
