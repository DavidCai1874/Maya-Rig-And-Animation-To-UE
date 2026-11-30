"""Capture the export skeleton and meshes, including optional IK/FK chains."""

import re
from maya import cmds


_OPTIONAL_TOKEN_RE = re.compile(r"(?:^|[_\-\s])(IK|FK)(?=$|[_\-\s])", re.IGNORECASE)


def capture_selection():
    """Expand selected roots/groups into joints and polygon mesh transforms."""
    selected = cmds.ls(selection=True, long=True, objectsOnly=True) or []
    if not selected:
        raise ValueError("Select at least one skeleton root and mesh.")

    joints = []
    mesh_transforms = []

    for node in selected:
        node_type = cmds.nodeType(node)
        if node_type == "joint":
            joints.append(node)
        if node_type != "mesh":
            joints.extend(
                cmds.listRelatives(
                    node,
                    allDescendents=True,
                    fullPath=True,
                    type="joint",
                )
                or []
            )

        if node_type == "mesh":
            mesh_transforms.append(node.rsplit("|", 1)[0])
        else:
            shapes = cmds.ls(
                node, dag=True, type="mesh", noIntermediate=True, long=True, allPaths=True
            ) or []
            for shape in shapes:
                if shape.startswith(node + "|"):
                    mesh_transforms.append(shape.rsplit("|", 1)[0])

    joints = _sort_dag_paths(set(joints))
    mesh_transforms = _sort_dag_paths(set(mesh_transforms))
    if not joints:
        raise ValueError("The selection does not contain a joint hierarchy.")

    required_joints, optional_groups = group_optional_joints(joints)
    return CapturedSelection(
        joints=joints,
        mesh_transforms=mesh_transforms,
        required_joints=required_joints,
        optional_groups=optional_groups,
    )


def group_optional_joints(joint_names):
    """Split joints into required joints and ordered IK/FK groups."""
    required = []
    groups = {}
    canonical_labels = {}

    for joint_name in joint_names:
        label = optional_chain_label(joint_name)
        if label is None:
            required.append(joint_name)
            continue

        key = label.lower()
        display_label = canonical_labels.get(key)
        if display_label is None:
            display_label = label
            canonical_labels[key] = display_label
            groups[display_label] = []
        groups[display_label].append(joint_name)

    return required, groups


def optional_chain_label(node_name):
    """Return the name through the first IK/FK token, or ``None``.

    For example, ``char:L_Arm_IK_01`` becomes ``L_Arm_IK``. Keeping the
    prefix through the token groups numbered members of the same optional
    chain without listing every joint in the UI.
    """
    name = leaf_name(node_name)
    match = _OPTIONAL_TOKEN_RE.search(name)
    if not match:
        return None
    return name[: match.end(1)].rstrip("_- ")


def leaf_name(node_name):
    """Return a Maya DAG node's leaf name without its namespace."""
    leaf = node_name.rsplit("|", 1)[-1]
    return leaf.rsplit(":", 1)[-1]


def selected_joints(capture, groups):
    if capture is None:
        raise ValueError("Capture the current skeleton and mesh selection first.")
    joints = capture.joints_for_groups(groups)
    if not joints:
        raise ValueError("No joints are enabled for export.")
    return joints


class CapturedSelection:
    """The stable full DAG paths captured from the user's Maya selection."""

    def __init__(self, joints, mesh_transforms, required_joints, optional_groups):
        self.joints = joints
        self.mesh_transforms = mesh_transforms
        self.required_joints = required_joints
        self.optional_groups = optional_groups

    def joints_for_groups(self, enabled_group_labels):
        """Return required joints plus the enabled optional IK/FK groups."""
        enabled = set(enabled_group_labels)
        result = list(self.required_joints)
        for label, nodes in self.optional_groups.items():
            if label in enabled:
                result.extend(nodes)
        return _sort_dag_paths(_include_joint_ancestors(result, self.joints))


def _include_joint_ancestors(selected_joints, all_joints):
    """Keep every selected joint's joint ancestors so hierarchy stays valid."""
    all_joint_set = set(all_joints)
    result = set(selected_joints)
    for joint in list(selected_joints):
        parent_path = joint.rsplit("|", 1)[0]
        while parent_path:
            if parent_path in all_joint_set:
                result.add(parent_path)
            parent_path = parent_path.rsplit("|", 1)[0]
    return list(result)


def _sort_dag_paths(items):
    return sorted(items, key=lambda item: (item.count("|"), item.lower()))
