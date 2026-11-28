"""Dockable PySide user interface for Maya FBX publishing."""
import os

from maya.app.general.mayaMixin import MayaQWidgetDockableMixin
import maya.cmds as cmds

from PySide6 import QtWidgets

from . import fbx_export
from . import maya_scene
from . import model
from . import session_info


WINDOW_OBJECT_NAME = "MayaUEFbxExporter"
_WINDOW = None


class ExporterWindow(MayaQWidgetDockableMixin, QtWidgets.QDialog):
    """Capture a Maya character selection and export rig or animation FBX."""

    def __init__(self, parent=None):
        super().__init__(parent=parent)
        self.setObjectName(WINDOW_OBJECT_NAME)
        self.setWindowTitle("Maya to UE FBX Exporter")
        self.setMinimumWidth(440)

        self._scene = None
        self._exports = []
        self._capture = None
        self._rig_profile = None
        self._group_checkboxes = {}
        self._build_ui()
        self._set_default_values()
        self._update_previews()

    def _build_ui(self):
        root_layout = QtWidgets.QVBoxLayout(self)
        root_layout.addWidget(self._build_naming_and_output_group())
        root_layout.addWidget(self._build_selection_group())
        root_layout.addWidget(self._build_rig_export_group())
        root_layout.addWidget(self._build_animation_export_group())
        root_layout.addLayout(self._build_info_and_status_layout())
        root_layout.addStretch(1)

    # --------------------------------------------------------
    # build module start - Naming and Output
    # --------------------------------------------------------
    def _build_naming_and_output_group(self):
        output_group = QtWidgets.QGroupBox("Naming and Output")
        output_layout = QtWidgets.QGridLayout(output_group)
        self.name_edit = QtWidgets.QLineEdit()
        self.name_edit.textChanged.connect(self._update_previews)
        self.output_edit = QtWidgets.QLineEdit()
        self.output_edit.textChanged.connect(self._update_previews)
        self.browse_button = QtWidgets.QPushButton("Browse...")
        self.browse_button.clicked.connect(self._browse_output)
        output_layout.addWidget(QtWidgets.QLabel("Name"), 0, 0)
        output_layout.addWidget(self.name_edit, 0, 1, 1, 2)
        output_layout.addWidget(QtWidgets.QLabel("Output Folder"), 1, 0)
        output_layout.addWidget(self.output_edit, 1, 1)
        output_layout.addWidget(self.browse_button, 1, 2)
        self.fill_ue_button = QtWidgets.QPushButton("Fill UE Path")
        self.fill_ue_button.clicked.connect(self._fill_ue_path)
        output_layout.addWidget(self.fill_ue_button, 1, 3)
        output_layout.setColumnStretch(1, 1)
        return output_group

    # build ui end

    # support functions
    def _browse_output(self):
        directory = QtWidgets.QFileDialog.getExistingDirectory(
            self,
            "Choose FBX Output Folder",
            self.output_edit.text() or maya_scene.default_output_directory(),
        )
        if directory:
            self.output_edit.setText(directory)

    def _fill_ue_path(self):
        root = self.output_edit.text().strip()
        content = os.path.join(root, "Content")
        if not root or not os.path.isdir(content):
            self._show_error("Choose a UE project folder containing Content.")
            return
        self.output_edit.setText(os.path.normpath(os.path.join(content, "Temporal")))
        self._update_previews()

    # build module end


    # --------------------------------------------------------
    # build module start - Skeleton and Mesh Selection
    # --------------------------------------------------------
    def _build_selection_group(self):
        selection_group = QtWidgets.QGroupBox("Skeleton and Mesh Selection")
        selection_layout = QtWidgets.QVBoxLayout(selection_group)
        self.capture_button = QtWidgets.QPushButton("Use Current Selection")
        self.capture_button.clicked.connect(self._capture_selection)
        self.selection_summary = QtWidgets.QLabel("No selection captured")
        self.selection_summary.setWordWrap(True)
        selection_layout.addWidget(self.capture_button)
        selection_layout.addWidget(self.selection_summary)
        selection_layout.addWidget(QtWidgets.QLabel("Optional IK / FK chains"))

        self.optional_container = QtWidgets.QWidget()
        self.optional_layout = QtWidgets.QVBoxLayout(self.optional_container)
        self.optional_layout.setContentsMargins(12, 0, 0, 0)
        self.no_optional_label = QtWidgets.QLabel("No IK/FK naming groups found")
        self.optional_layout.addWidget(self.no_optional_label)
        selection_layout.addWidget(self.optional_container)
        return selection_group

    # build ui end

    # support functions
    def _capture_selection(self):
        try:
            capture = maya_scene.capture_selection()
            scene = session_info.scene_path()
            if (self._capture is None or self._capture.joints != capture.joints
                    or self._capture.mesh_transforms != capture.mesh_transforms or self._scene != scene):
                self._exports = []
            self._scene = scene
            self._rig_profile = None
            self._apply_capture(capture, capture.optional_groups)
            self._set_status("Selection captured.")
        except Exception as exc:
            self._show_error(str(exc))

    def _apply_capture(self, capture, enabled):
        self._capture = capture
        self._clear_optional_checkboxes()
        self.no_optional_label.setVisible(not bool(self._capture.optional_groups))

        for label, nodes in self._capture.optional_groups.items():
            checkbox = QtWidgets.QCheckBox(
                "{}  ({} joints)".format(label, len(nodes))
            )
            checkbox.setChecked(label in enabled)
            checkbox.stateChanged.connect(self._update_selection_summary)
            self.optional_layout.addWidget(checkbox)
            self._group_checkboxes[label] = checkbox

        self._update_selection_summary()
        self._update_previews()

    def _clear_optional_checkboxes(self):
        for checkbox in self._group_checkboxes.values():
            self.optional_layout.removeWidget(checkbox)
            checkbox.deleteLater()
        self._group_checkboxes = {}

    def _update_selection_summary(self, *unused):
        if self._capture is None:
            self.selection_summary.setText("No selection captured")
            return
        selected_joint_count = len(
            self._capture.joints_for_groups(self._enabled_groups())
        )
        self.selection_summary.setText(
            "{} / {} joints enabled, {} mesh transforms captured".format(
                selected_joint_count,
                len(self._capture.joints),
                len(self._capture.mesh_transforms),
            )
        )

    # build module end


    # --------------------------------------------------------
    # build module start - Rig Export
    # --------------------------------------------------------
    def _build_rig_export_group(self):
        rig_group = QtWidgets.QGroupBox("Rig Export (No Animation Bake)")
        rig_layout = QtWidgets.QVBoxLayout(rig_group)
        self.rig_preview = QtWidgets.QLabel("-")
        self.export_rig_button = QtWidgets.QPushButton("Export Rig")
        self.export_rig_button.clicked.connect(self._export_rig)
        rig_layout.addWidget(self.rig_preview)
        rig_layout.addWidget(self.export_rig_button)
        return rig_group

    # build ui end

    # support functions
    def _export_rig(self):
        try:
            if self._capture is None or not self._capture.mesh_transforms:
                raise ValueError("Capture at least one mesh for Rig export.")
            output_path = self._rig_output_path()
            joints = self._selected_joints()
            fbx_export.export_rig(
                output_path,
                joints,
                self._capture.mesh_transforms,
            )
            self._exports.append(output_path)
            self._rig_profile = tuple(joints)
            self._set_status("Exported rig: {}".format(output_path))
            self._update_previews()
        except Exception as exc:
            self._show_error(str(exc))

    def _rig_output_path(self):
        directory = self._output_directory()
        stem = model.rig_stem(self.name_edit.text())
        return os.path.join(directory, stem + ".fbx")

    # build module end


    # --------------------------------------------------------
    # build module start - Animation Export
    # --------------------------------------------------------
    def _build_animation_export_group(self):
        class AnimationVersionSpinBox(QtWidgets.QSpinBox):
            def textFromValue(self, value):
                return f"{value:03d}"

        animation_group = QtWidgets.QGroupBox(
            "Animation Export (Skeleton Only + Bake)"
        )
        animation_layout = QtWidgets.QGridLayout(animation_group)
        self.sequence_edit = QtWidgets.QLineEdit()
        self.sequence_edit.textChanged.connect(self._update_previews)
        self.version_spin = AnimationVersionSpinBox()
        self.version_spin.setRange(1, 2147483647)
        self.version_spin.valueChanged.connect(self._update_previews)
        self.start_spin = QtWidgets.QSpinBox()
        self.end_spin = QtWidgets.QSpinBox()
        for spinbox in (self.start_spin, self.end_spin):
            spinbox.setRange(-1000000, 1000000)
        self.timeline_button = QtWidgets.QPushButton("Use Timeline Range")
        self.timeline_button.clicked.connect(self._use_timeline_range)
        self.animation_preview = QtWidgets.QLabel("-")
        self.export_animation_button = QtWidgets.QPushButton("Export Animation")
        self.export_animation_button.clicked.connect(self._export_animation)
        animation_layout.addWidget(QtWidgets.QLabel("Sequence Name"), 0, 0)
        name_row = QtWidgets.QHBoxLayout()
        name_row.addWidget(self.sequence_edit)
        self.lock_hint = QtWidgets.QLabel("(unlock after select and name the rig)")
        name_row.addWidget(self.lock_hint)
        animation_layout.addLayout(name_row, 0, 1)
        animation_layout.addWidget(QtWidgets.QLabel("Version"), 0, 2)
        animation_layout.addWidget(self.version_spin, 0, 3)
        animation_layout.addWidget(QtWidgets.QLabel("Start"), 1, 0)
        animation_layout.addWidget(self.start_spin, 1, 1)
        animation_layout.addWidget(QtWidgets.QLabel("End"), 1, 2)
        animation_layout.addWidget(self.end_spin, 1, 3)
        animation_layout.addWidget(self.timeline_button, 2, 0, 1, 4)
        animation_layout.addWidget(self.animation_preview, 3, 0, 1, 4)
        animation_layout.addWidget(self.export_animation_button, 4, 0, 1, 4)
        animation_layout.setColumnStretch(1, 1)
        animation_layout.setColumnStretch(3, 1)
        return animation_group

    # build ui end

    # support functions
    def _export_animation(self):
        try:
            output_path = self._animation_output_path()
            joints = self._selected_joints()
            if self._rig_profile is not None and tuple(joints) != self._rig_profile:
                raise ValueError(
                    "IK/FK selection differs from the last Rig export. "
                    "Restore the same options or capture the selection again."
                )
            if os.path.exists(output_path):
                choice = QtWidgets.QMessageBox.question(
                    self, "Replace animation FBX?", output_path,
                    QtWidgets.QMessageBox.Yes | QtWidgets.QMessageBox.No,
                    QtWidgets.QMessageBox.No,
                )
                if choice != QtWidgets.QMessageBox.Yes:
                    return
            fbx_export.export_animation(
                output_path,
                joints,
                self.start_spin.value(),
                self.end_spin.value(),
            )
            self._exports.append(output_path)
            self.version_spin.stepUp()
            self._set_status("Exported animation: {}".format(output_path))
            self._update_previews()
        except Exception as exc:
            self._show_error(str(exc))

    def _animation_output_path(self):
        directory = self._output_directory()
        stem = model.animation_stem(self.name_edit.text(), self.sequence_edit.text())
        version = self.version_spin.value()
        return os.path.join(directory, model.versioned_filename(stem, version))

    def _use_timeline_range(self):
        start, end = maya_scene.timeline_range()
        self.start_spin.setValue(start)
        self.end_spin.setValue(end)

    # build module end


    # --------------------------------------------------------
    # build module start - Info and Status
    # --------------------------------------------------------
    def _build_info_and_status_layout(self):
        layout = QtWidgets.QVBoxLayout()
        info_row = QtWidgets.QHBoxLayout()
        self.save_button = QtWidgets.QPushButton("Save Info...")
        self.save_button.clicked.connect(self._save_info)
        self.load_button = QtWidgets.QPushButton("Load Info...")
        self.load_button.clicked.connect(self._load_info)
        info_row.addWidget(self.save_button)
        info_row.addWidget(self.load_button)
        layout.addLayout(info_row)
        self.status_label = QtWidgets.QLabel("Ready")
        self.status_label.setWordWrap(True)
        layout.addWidget(self.status_label)
        return layout

    # build ui end

    # support functions
    def _save_info(self):
        try:
            scene = session_info.scene_path()
            if not scene:
                raise ValueError("Save the Maya scene before saving rig info.")
            if self._scene and scene != self._scene:
                raise ValueError("Capture the rig in the current scene first.")
            capture = self._capture
            selected_paths = maya_scene.selected_paths_for_info()
            name = model.validate_name_component(self.name_edit.text(), "Name")
            default = os.path.join(os.path.dirname(scene), name + ".rig-info.json")
            path, _ = QtWidgets.QFileDialog.getSaveFileName(self, "Save Rig Info", default, "JSON (*.json)")
            if not path:
                return
            data = dict(format=1, scene=scene, name=name, sequence=self.sequence_edit.text(),
                        output=self.output_edit.text(), version=self.version_spin.value(),
                        start=self.start_spin.value(), end=self.end_spin.value(),
                        joints=[session_info.describe(n) for n in capture.joints],
                        meshes=[session_info.describe(n) for n in capture.mesh_transforms],
                        groups=self._enabled_groups(), exports=self._exports, profile=None,
                        selected_paths=selected_paths)
            if self._rig_profile is not None:
                indices = {node: i for i, node in enumerate(capture.joints)}
                data["profile"] = [indices[node] for node in self._rig_profile]
            session_info.save(path, data)
            self._scene = scene
            self._set_status("Saved rig info: " + path)
        except Exception as exc:
            self._show_error(str(exc))

    def _load_info(self):
        try:
            path, _ = QtWidgets.QFileDialog.getOpenFileName(
                self, "Load Rig Info", maya_scene.default_output_directory(), "JSON (*.json)")
            if not path:
                return
            data, capture, profile = session_info.load(path)
            if "selected_paths" in data:
                selected = data["selected_paths"]
            else:
                selected = capture.joints_for_groups(data["groups"]) + capture.mesh_transforms
            if selected:
                cmds.select(selected, replace=True, noExpand=True)
            else:
                cmds.select(clear=True)
            self.name_edit.setText(data["name"])
            self.sequence_edit.setText(data["sequence"])
            self.output_edit.setText(data["output"])
            self.version_spin.setValue(data["version"])
            self.start_spin.setValue(data["start"])
            self.end_spin.setValue(data["end"])
            self._rig_profile = profile
            self._exports = data["exports"]
            self._scene = data["scene"]
            self._apply_capture(capture, data["groups"])
            self._set_status("Loaded rig info: " + path)
        except Exception as exc:
            self._show_error(str(exc))

    # build module end


    # --------------------------------------------------------
    # Shared window functions
    # --------------------------------------------------------
    def _set_default_values(self):
        self.output_edit.setText(maya_scene.default_output_directory())
        self._use_timeline_range()

    def _update_previews(self, *unused):
        try:
            model.validate_name_component(self.name_edit.text(), "Name")
            unlocked = self._capture is not None
        except ValueError:
            unlocked = False
        self.sequence_edit.setEnabled(unlocked)
        self.lock_hint.setVisible(not unlocked)
        self.export_animation_button.setEnabled(unlocked)
        self.save_button.setEnabled(unlocked)
        try:
            self.rig_preview.setText(os.path.basename(self._rig_output_path()))
        except ValueError:
            self.rig_preview.setText("Name_Rig.fbx")

        try:
            self.animation_preview.setText(
                os.path.basename(self._animation_output_path())
            )
        except ValueError:
            self.animation_preview.setText("Name_SequenceName_V001.fbx")

    def _output_directory(self):
        directory = self.output_edit.text().strip()
        if not directory:
            raise ValueError("Output Folder is required.")
        return os.path.normpath(directory)

    def _selected_joints(self):
        if self._capture is None:
            raise ValueError("Capture the current skeleton and mesh selection first.")
        joints = self._capture.joints_for_groups(self._enabled_groups())
        if not joints:
            raise ValueError("No joints are enabled for export.")
        return joints

    def _enabled_groups(self):
        return [
            label
            for label, checkbox in self._group_checkboxes.items()
            if checkbox.isChecked()
        ]

    def _set_status(self, message):
        self.status_label.setText(message)

    def _show_error(self, message):
        self._set_status("Error: {}".format(message))
        QtWidgets.QMessageBox.critical(self, "Maya to UE FBX Exporter", message)


def show_window():
    """Create one dockable exporter window and return it."""
    global _WINDOW
    workspace_control = WINDOW_OBJECT_NAME + "WorkspaceControl"
    if cmds.workspaceControl(workspace_control, query=True, exists=True):
        cmds.deleteUI(workspace_control)

    _WINDOW = ExporterWindow()
    _WINDOW.show(dockable=True, floating=True, retain=False)
    return _WINDOW
