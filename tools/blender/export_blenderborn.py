"""Export armature actions to Blenderborn's interchange format (.bbjson).

In Blender:   Scripting tab, open this file, select an armature, press Run.
              The file is written next to the .blend.
Command line: blender -b scene.blend -P export_blenderborn.py -- [--out folder] [--armature NAME] [--action NAME | --all]

Pose markers on an action become animation events (HitFrame, MCO_WinOpen, ...).
"""
import argparse
import json
import os
import sys

import bpy


def transform(matrix):
    """[tx, ty, tz, qw, qx, qy, qz, sx, sy, sz]"""
    t, q, s = matrix.decompose()
    return [round(v, 6) for v in (*t, *q, *s)]


def parents_first(bones):
    out = []

    def visit(bone):
        out.append(bone)
        for child in bone.children:
            visit(child)

    for bone in bones:
        if bone.parent is None:
            visit(bone)
    return out


def local(matrices, bone):
    """Armature-space matrix to parent-space. Sampling the final matrices keeps IK and constraints."""
    if bone.parent is None:
        return matrices[bone.name]
    return matrices[bone.parent.name].inverted_safe() @ matrices[bone.name]


def use_action(rig, action):
    data = rig.animation_data or rig.animation_data_create()
    data.action = action
    # Blender 4.4 and later: an action only plays through one of its slots.
    if hasattr(data, "action_slot") and data.action_slot is None:
        suitable = getattr(data, "action_suitable_slots", None)
        if suitable:
            data.action_slot = suitable[0]


def export(context, rig, action, path):
    scene = context.scene
    use_action(rig, action)
    bones = parents_first(rig.data.bones)
    index = {b.name: i for i, b in enumerate(bones)}
    rest = {b.name: b.matrix_local for b in bones}
    first, last = (int(round(v)) for v in action.frame_range)
    frames = []
    for frame in range(first, last + 1):
        scene.frame_set(frame)
        posed = rig.evaluated_get(context.evaluated_depsgraph_get())
        now = {b.name: posed.pose.bones[b.name].matrix.copy() for b in bones}
        frames.append([transform(local(now, b)) for b in bones])
    data = {
        "format": "blenderborn-interchange",
        "version": 1,
        "name": action.name,
        "fps": scene.render.fps / scene.render.fps_base,
        "bones": [
            {"name": b.name, "parent": index[b.parent.name] if b.parent else -1, "rest": transform(local(rest, b))}
            for b in bones
        ],
        "frames": frames,
        "markers": [{"frame": m.frame - first, "text": m.name} for m in action.pose_markers],
    }
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f)
    print(f"Blenderborn: wrote {path} ({len(frames)} frames, {len(bones)} bones)")


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(prog="export_blenderborn.py")
    parser.add_argument("--out")
    parser.add_argument("--armature")
    parser.add_argument("--action")
    parser.add_argument("--all", action="store_true")
    args = parser.parse_args(argv)

    context = bpy.context
    rigs = [o for o in context.scene.objects if o.type == "ARMATURE"]
    active = context.view_layer.objects.active
    if args.armature:
        rig = next((o for o in rigs if o.name == args.armature), None)
    else:
        rig = active if active in rigs else (rigs[0] if rigs else None)
    if rig is None:
        raise SystemExit("Blenderborn: no armature found.")
    current = rig.animation_data.action if rig.animation_data else None
    if args.all:
        actions = list(bpy.data.actions)
    elif args.action:
        actions = [a for a in bpy.data.actions if a.name == args.action]
    else:
        actions = [current] if current else list(bpy.data.actions)[:1]
    if not actions:
        raise SystemExit("Blenderborn: no action found.")
    folder = args.out or os.path.dirname(bpy.data.filepath) or os.getcwd()
    os.makedirs(folder, exist_ok=True)
    frame = context.scene.frame_current
    try:
        for action in actions:
            name = "".join(c if c.isalnum() or c in " ._-" else "_" for c in action.name)
            export(context, rig, action, os.path.join(folder, name + ".bbjson"))
    finally:
        if current:
            use_action(rig, current)
        context.scene.frame_set(frame)


main()
