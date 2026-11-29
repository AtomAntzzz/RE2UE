"""Run in UE with -ExecutePythonScript and RE2UE_GROOM_CHECK_MODE=import, reload or baseline.

RE2UE_GROOM_CHECK_DIR holds source.json and the run outputs. Use a separate editor
process for reload. Import only writes under /Game/RE2UEAcceptance/GroomAppearance.
"""
import json
import os
import traceback
from pathlib import Path

import unreal as u


work = Path(os.environ['RE2UE_GROOM_CHECK_DIR'])
mode = os.environ['RE2UE_GROOM_CHECK_MODE']
oracle = json.loads((work / 'source.json').read_text(encoding='utf8'))
base = '/Game/RE2UEAcceptance/GroomAppearance'
service = u.get_editor_subsystem(u.RE2UESubsystem)
report = {'mode': mode, 'items': []}


def save():
    (work / (mode + '.json')).write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding='utf8')


def verify(path, src, groom):
    groups = groom.get_editor_property('hair_groups_physics')
    settings = [g.get_editor_property('solver_settings') for g in groups]
    solver = [[s.get_editor_property(k) for k in ('enable_simulation', 'sub_steps', 'iteration_count')] for s in settings]
    slots = groom.get_editor_property('hair_groups_materials')
    result = dict(path=path, groom=groom.get_path_name(), solver=solver, slots=[str(s.get_editor_property('slot_name')) for s in slots])
    report['items'].append(result)
    if mode == 'baseline':
        return
    assert solver and all(s == [True, src['substeps'], src['iterations']] for s in solver), result
    expected_gravity = src['gravity_by_prefab'][min(src['gravity_by_prefab'])]
    gravity = [g.get_editor_property('external_forces').get_editor_property('gravity_vector') for g in groups]
    result['gravity_cm_s2'] = [[v.x, v.y, v.z] for v in gravity]
    assert all(max(abs(x-y) for x,y in zip(v, expected_gravity)) < .001 for v in result['gravity_cm_s2']), result

    scales = []
    for render in groom.get_editor_property('hair_groups_rendering'):
        geometry = render.get_editor_property('geometry_settings')
        scales.append([geometry.get_editor_property('hair_root_scale'), geometry.get_editor_property('hair_tip_scale')])
    result['width_scales'] = scales
    assert all(abs(scale-src['width_scale']) < 1e-5 for pair in scales for scale in pair), result
    assert len(slots) == 1, result
    mi = slots[0].get_editor_property('material')
    assert isinstance(mi, u.MaterialInstanceConstant)
    result['material'] = mi.get_path_name()
    result['parent'] = mi.get_editor_property('parent').get_path_name()
    result['master'] = mi.get_editor_property('parent').get_editor_property('parent').get_path_name()
    result['parameters'] = {}
    result['textures'] = {}
    mat = u.MaterialEditingLibrary
    for name, expected in {**src['params'], **src['pfb_params']}.items():
        if len(expected) == 1:
            value = [mat.get_material_instance_scalar_parameter_value(mi, name)]
        else:
            color = mat.get_material_instance_vector_parameter_value(mi, name)
            value = [color.r, color.g, color.b, color.a][:len(expected)]
        result['parameters'][name] = value
        assert max(abs(a-b) for a,b in zip(value, expected)) < 1e-4, (path, name, value, expected)
    for name, expected in src['textures'].items():
        texture = mat.get_material_instance_texture_parameter_value(mi, name)
        assert texture, (path, name, expected)
        result['textures'][name] = [texture.get_path_name(), texture.get_editor_property('srgb')]
        assert Path(expected).stem.lower() in texture.get_name().lower(), (path, name, expected, texture.get_name())
        assert texture.get_editor_property('srgb') == (name != 'TransColorMaskMap'), (path, name, texture.get_editor_property('srgb'))
    if src['game'] == 'RE4':
        pa_path = groom.get_path_name().split('.')[0] + '_Collision'
        assert u.EditorAssetLibrary.does_asset_exist(pa_path) == bool(src['capsules']), (path, pa_path)
        if src['capsules']:
            asset = u.load_asset(pa_path)
            bodies = [b for b in u.ObjectIterator(u.BodySetup) if b.get_outer() == asset]
            collision = {}
            for b in bodies:
                assert 'KINEMATIC' in str(b.get_editor_property('physics_type')).upper()
                bone = str(b.get_editor_property('bone_name'))
                caps = b.get_editor_property('agg_geom').get_editor_property('sphyl_elems')
                collision[bone] = len(caps)
            result['kinematic_capsules'] = collision
            assert sum(collision.values()) == src['capsules'], (path, collision, src['capsules'])
    save()


def run():
    if mode in ('reload', 'baseline'):
        imported = json.loads((work / 'import.json').read_text(encoding='utf8')) if mode == 'reload' else None
        for path, src in sorted(oracle.items()):
            if imported:
                target = next(i['main'] for i in imported['items'] if i['source'] == path)
            else:
                folder, name = path.rsplit('/', 1)
                target = '/Game/RE2UEAcceptance/PublicGroomFinal/' + src['game'] + '/' + folder + '/GR_' + name.split('.')[0]
            groom = u.load_asset(target)
            assert isinstance(groom, u.GroomAsset), target
            verify(path, src, groom)
        if mode == 'reload':
            costume = next(i for i in imported['items'] if 'cospa2010' in i['source'])
            assert u.get_editor_subsystem(u.LevelEditorSubsystem).load_level(costume['main'])
            actors = u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
            hairs = [h for a in actors for h in a.get_components_by_class(u.GroomComponent) if h.is_visible()]
            assert len(hairs) == 1 and 'ch0110_22' in hairs[0].groom_asset.get_name()
            sim = hairs[0].get_editor_property('simulation_settings')
            gravity = sim.get_editor_property('external_forces').get_editor_property('gravity_vector')
            report['costume_2010'] = dict(active_groom=hairs[0].groom_asset.get_path_name(),
                                          override=sim.get_editor_property('override_settings'), gravity=[gravity.x, gravity.y, gravity.z])
            assert report['costume_2010']['override'] and abs(gravity.z + 3000) < .001
        return
    assert mode == 'import'
    owners = {'RE4': '_chainsaw/character/ch/cha1/cha100/21/cha100_21.mesh',
              'PRAGMATA': 'character/ch/ch01/ch0100/10/ch0100_10.mesh'}
    for game, owner in owners.items():
        hair = [p for p,v in oracle.items() if v['game'] == game]
        batches = [hair, [owner]]
        if game == 'PRAGMATA':
            batches.append(['character/prefab/ch05000/cospa2010/ch05000_parts_hair_strand2hair_strand_cospa2010.pfb'])
        for paths in batches:
            req = u.REOperationRequest()
            req.library_id = req.binding_id = game
            req.replace_existing = req.recheck = True
            req.import_root = base + '/' + game
            req.asset_keys = ['|'.join([game, game, p, '', '']) for p in paths]
            opt = req.mesh_options
            opt.import_owned_chain_physics = False
            opt.apply_default_part_visibility = False
            req.mesh_options = opt
            task_id = service.start_import(req)
            while True:
                task = service.get_task(task_id)
                if task.state not in (u.RETaskState.PREPARING, u.RETaskState.RUNNING):
                    break
                yield
            for item in task.items:
                report['items'].append(dict(source=item.key.split('|')[2], main=item.main_asset, assets=list(item.assets),
                                            outcome=str(item.outcome), issues=[[j.code, j.message] for j in item.issues]))
            save()
            assert task.state == u.RETaskState.COMPLETED and len(task.items) == len(paths)
            assert all(i.outcome == u.REItemOutcome.IMPORTED for i in task.items), task.message


gen = run()
def tick(dt):
    if gen.gi_running:
        return
    try:
        next(gen)
        return
    except StopIteration:
        report['done'] = True
    except Exception:
        report['error'] = traceback.format_exc()
    save()
    u.unregister_slate_post_tick_callback(handle)
    u.SystemLibrary.quit_editor()


handle = u.register_slate_post_tick_callback(tick)
u.EditorPythonScripting.set_keep_python_script_alive(True)
