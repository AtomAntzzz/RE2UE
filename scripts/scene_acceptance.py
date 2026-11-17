"""Helpers for real SCN import and independent-process reload acceptance.

Run inside the chosen Unreal Editor, after checking its project and dirty assets.
start_import uses the registered library/binding and ordinary RE2UE task service.
inspect_task does not wait or block Editor ticks. snapshot_map explicitly opens a
saved map and records native actors, attachments, mesh/material bindings and
light properties; call it again in a fresh Editor process and compare snapshots.
This does not claim a visual lighting test or original-game equivalence.
"""
import json
from pathlib import Path

import unreal


def start_import(library_id, binding_id, asset_keys, destination, override=False):
    request = unreal.REOperationRequest()
    request.library_id = library_id
    request.binding_id = binding_id
    request.asset_keys = asset_keys
    request.mode = unreal.REImportMode.FLAT
    request.flat_target = destination
    request.replace_existing = override
    request.recheck = True
    return unreal.get_editor_subsystem(unreal.RE2UESubsystem).start_import(request)


def inspect_task(task_id):
    task = unreal.get_editor_subsystem(unreal.RE2UESubsystem).get_task(task_id)
    return task


def _vector(value):
    return [value.x, value.y, value.z]


def _rotation(value):
    return [value.pitch, value.yaw, value.roll]


def snapshot_map(map_path, output_file):
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError('Save the currently edited map before opening the acceptance map')
    world = unreal.EditorLoadingAndSavingUtils.load_map(map_path)
    if world is None:
        raise RuntimeError('Could not load saved map: ' + map_path)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    rows = []
    for actor in actors:
        if 'RE2UE.SceneNode' not in [str(tag) for tag in actor.tags]:
            continue
        parent = actor.get_attach_parent_actor()
        row = {
            'name': actor.get_name(),
            'label': actor.get_actor_label(),
            'parent': parent.get_name() if parent else None,
            'hidden_in_game': actor.get_editor_property('hidden'),
            'location': _vector(actor.get_actor_location()),
            'rotation': _rotation(actor.get_actor_rotation()),
            'scale': _vector(actor.get_actor_scale3d()),
            'meshes': [],
            'lights': [],
        }
        for component in actor.get_components_by_class(unreal.MeshComponent):
            if isinstance(component, unreal.StaticMeshComponent):
                asset = component.get_editor_property('static_mesh')
            elif isinstance(component, unreal.SkeletalMeshComponent):
                asset = component.get_editor_property('skeletal_mesh_asset')
            else:
                continue
            materials = [component.get_material(index) for index in range(component.get_num_materials())]
            row['meshes'].append({
                'name': component.get_name(),
                'asset': asset.get_path_name() if asset else None,
                'materials': [material.get_path_name() if material else None for material in materials],
                'visible': component.is_visible(),
            })
        for component in actor.get_components_by_class(unreal.LightComponent):
            color = component.get_editor_property('light_color')
            light = {
                'name': component.get_name(),
                'class': component.get_class().get_name(),
                'intensity': component.get_editor_property('intensity'),
                'color': [color.r, color.g, color.b, color.a],
                'visible': component.is_visible(),
                'temperature_enabled': component.get_editor_property('use_temperature'),
                'temperature': component.get_editor_property('temperature'),
                'cast_shadows': component.get_editor_property('cast_shadows'),
                'location': _vector(component.get_editor_property('relative_location')),
                'rotation': _rotation(component.get_editor_property('relative_rotation')),
            }
            if isinstance(component, unreal.PointLightComponent):
                light['units'] = str(component.get_editor_property('intensity_units'))
                light['range'] = component.get_editor_property('attenuation_radius')
                light['source_radius'] = component.get_editor_property('source_radius')
            if isinstance(component, unreal.SpotLightComponent):
                light['inner_cone'] = component.get_editor_property('inner_cone_angle')
                light['outer_cone'] = component.get_editor_property('outer_cone_angle')
            if isinstance(component, unreal.DirectionalLightComponent):
                light['source_angle'] = component.get_editor_property('light_source_angle')
            row['lights'].append(light)
        row['meshes'].sort(key=lambda item: item['name'])
        row['lights'].sort(key=lambda item: item['name'])
        rows.append(row)
    rows.sort(key=lambda item: item['name'])
    result = {
        'map': map_path,
        'nodes': len(rows),
        'meshes': sum(len(row['meshes']) for row in rows),
        'lights': sum(len(row['lights']) for row in rows),
        'actors': rows,
    }
    Path(output_file).write_text(json.dumps(result, indent=2), encoding='utf-8')
    return {key: result[key] for key in ('map', 'nodes', 'meshes', 'lights')}


def compare_reload(before_file, after_file):
    before = json.loads(Path(before_file).read_text(encoding='utf-8'))
    after = json.loads(Path(after_file).read_text(encoding='utf-8'))
    if before != after:
        raise AssertionError('Saved map properties differ after reload; inspect the two snapshots')
    return {'identical': True, 'map': after['map'], 'nodes': after['nodes'], 'meshes': after['meshes'], 'lights': after['lights']}
