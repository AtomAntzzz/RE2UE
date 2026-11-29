"""Capture matched material and solver controls in a copy of ExampleLookDev using the public import outputs."""
import json
import os
import struct
import time
import traceback
from pathlib import Path

import unreal as u


work = Path(os.environ['RE2UE_GROOM_CHECK_DIR'])
game = os.environ['RE2UE_GROOM_CHECK_GAME']
out = work / ('visual-' + game)
out.mkdir(exist_ok=True)
record = {}
xyz = lambda v: [v.x, v.y, v.z]


def main():
    service = u.get_editor_subsystem(u.RE2UESubsystem)
    items = json.loads((work / 'import.json').read_text(encoding='utf8'))['items']
    owner = next(x for x in items if x['source'].endswith('.mesh') and game + '/' in x['main'])
    logical = ('character/ch/ch01/ch0100/22/ch0100_22.strands' if game == 'PRAGMATA'
               else '_chainsaw/character/ch/cha1/cha100/21/cha100_21_strand.strands')
    groom = u.load_asset(next(x['main'] for x in items if x['source'] == logical))
    mesh = u.load_asset(owner['main'])
    binds = [u.load_asset(p) for p in owner['assets'] if p.rsplit('/', 1)[-1].startswith('GB_')]
    binding = next(b for b in binds if b.get_editor_property('groom') == groom and b.get_editor_property('target_skeletal_mesh') == mesh)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    level = u.get_editor_subsystem(u.LevelEditorSubsystem)
    map_path = '/Game/RE2UEAcceptance/GroomAppearance/LookDev'
    if not u.EditorAssetLibrary.does_asset_exist(map_path):
        assert u.EditorAssetLibrary.duplicate_asset('/RE2UE/Maps/ExampleLookDev', map_path)
        assert u.EditorAssetLibrary.save_asset(map_path, False)
    assert level.load_level(map_path)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    actor = actors.spawn_actor_from_class(u.SkeletalMeshActor, u.Vector(), transient=False)
    sk = actor.skeletal_mesh_component
    sk.set_skeletal_mesh_asset(mesh)
    hair_actor = actors.spawn_actor_from_class(u.GroomActor, u.Vector(), transient=False)
    hair_actor.attach_to_component(sk, 'None', *([u.AttachmentRule.KEEP_RELATIVE] * 3), False)
    hair = hair_actor.get_component_by_class(u.GroomComponent)
    hair.set_groom_asset(groom)
    hair.set_binding_asset(binding)
    if game == 'RE4':
        capsule_asset = u.load_asset(groom.get_path_name().split('.')[0] + '_Collision')
        assert capsule_asset
        hair.set_physics_asset(capsule_asset)
        record['collision'] = capsule_asset.get_path_name()

    source_root = Path(service.get_binding(game).root)
    source = next((source_root / 'natives/stm' / logical).parent.glob(Path(logical).name + '.*'))
    data = source.read_bytes()
    size = next(k for k in struct.unpack_from('<4I', data, 20) if k)
    first = {'.20': 188, '.31': 244}[source.suffix]
    points = [struct.unpack_from('<3f', data, offset) for offset in range(first, first + size, 512)]
    spans = [(100 * min(p[i] for p in points), 100 * max(p[i] for p in points)) for i in (0, 2, 1)]
    center = u.Vector(*[(l+h)/2 for l,h in spans])
    center.x += 4
    width = max(spans[0][1]-spans[0][0]+12, spans[2][1]-spans[2][0]+8) * 1.2
    camera_at = center + u.Vector(0, 150, 0)
    camera = actors.spawn_actor_from_class(u.SceneCapture2D, camera_at, u.MathLibrary.find_look_at_rotation(camera_at, center), transient=False)
    cap = camera.get_component_by_class(u.SceneCaptureComponent2D)
    rt = u.RenderingLibrary.create_render_target2d(world, 640, 640, u.TextureRenderTargetFormat.RTF_RGBA8)
    cap.texture_target = rt
    cap.projection_type = u.CameraProjectionMode.ORTHOGRAPHIC
    cap.ortho_width = width
    cap.capture_every_frame = False
    cap.always_persist_rendering_state = True
    cap.capture_source = u.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    cap.primitive_render_mode = u.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST
    cap.show_only_component(hair)
    pp = cap.post_process_settings
    pp.set_editor_property('override_auto_exposure_method', True)
    pp.set_editor_property('auto_exposure_method', u.AutoExposureMethod.AEM_MANUAL)
    pp.set_editor_property('override_auto_exposure_apply_physical_camera_exposure', True)
    pp.set_editor_property('auto_exposure_apply_physical_camera_exposure', False)
    cap.post_process_settings = pp
    for offset, lux in [((45,90,70),22),((-60,100,35),15),((0,-40,100),18)]:
        pos = center + u.Vector(*offset)
        lamp = actors.spawn_actor_from_class(u.DirectionalLight, pos, u.MathLibrary.find_look_at_rotation(pos, center), transient=False)
        lamp.get_component_by_class(u.DirectionalLightComponent).set_intensity(lux)
    # The camera and the actor transform stay fixed. The bone track translates
    # the head eight centimetres without any rotation or key on the root bone.
    bones = [sk.get_bone_name(i) for i in range(sk.get_num_bones())]
    heads = [b for b in bones if str(b).lower() == 'head'] or [b for b in bones if str(b).lower().endswith(('head', 'head_00', 'head_0'))]
    assert len(heads) == 1, heads
    head = heads[0]
    rest = sk.get_socket_transform(head, u.RelativeTransformSpace.RTS_PARENT_BONE_SPACE)
    parent = sk.get_socket_transform(sk.get_parent_bone(head), u.RelativeTransformSpace.RTS_WORLD)
    delta = u.MathLibrary.inverse_transform_direction(parent, u.Vector(8, 0, 0))
    factory = u.AnimSequenceFactory()
    factory.target_skeleton = mesh.skeleton
    anim = u.AssetToolsHelpers.get_asset_tools().create_asset('HeadStep_'+game, '/Game/RE2UEAcceptance/GroomAppearance/TestPoses', u.AnimSequence, factory)
    controller = anim.get_editor_property('controller')
    controller.open_bracket('Fixed head displacement', False)
    controller.set_frame_rate(u.FrameRate(30, 1), False)
    controller.set_number_of_frames(u.FrameNumber(30), False)
    assert controller.add_bone_curve(head, False)
    assert controller.set_bone_track_keys(head, [rest.translation + delta * (i/30) for i in range(31)],
                                          [rest.rotation] * 31, [rest.scale3d] * 31, False)
    controller.close_bracket(False)
    sk.set_update_animation_in_editor(True)
    sk.set_animation_mode(u.AnimationMode.ANIMATION_SINGLE_NODE)
    sk.set_animation(anim)
    imported = groom.get_editor_property('hair_groups_materials')[0].get_editor_property('material')
    neutral = u.load_asset('/HairStrands/Materials/HairDefaultMaterial')
    assert neutral and imported
    record.update(groom=groom.get_path_name(), binding=binding.get_path_name(), material=imported.get_path_name(),
                  template=map_path, head=str(head), width_cm=width, actor=xyz(actor.get_actor_location()), frames={})

    def frames(n):
        for _ in range(n):
            cap.capture_scene()
            yield

    def capture(name, sample=False):
        u.RenderingLibrary.export_render_target(world, rt, str(out), name+'.png')
        record['frames'][name] = xyz(sk.get_socket_location(head))
        if sample:
            before = time.time_ns()
            u.SystemLibrary.execute_console_command(world, f'RE2UE.Test.ReadGroomStrands "{hair.get_path_name()}" "{(out/name).as_posix()}"')
            current = [p for p in out.glob(name+'.g*.points') if p.stat().st_mtime_ns >= before]
            record.setdefault('gpu_files', {})[name] = len(current)
            assert len(current) == len(groom.get_editor_property('hair_groups_rendering')), 'Missing current GPU strand groups for '+name

    # PIE advances the Niagara hair solver. Editor-only ticks can render a static
    # groom and follow its skin binding without advancing the simulated curves.
    for a, tag in ((actor,'GroomTestHead'), (hair_actor,'GroomTestHair'), (camera,'GroomTestCamera')):
        a.tags = [tag]
    level.editor_request_begin_play()
    for _ in range(600):
        worlds = u.EditorLevelLibrary.get_pie_worlds(False)
        if worlds: break
        yield
    assert worlds, 'No PIE game world'
    world = worlds[0]
    def in_game(cls, tag):
        matches = u.GameplayStatics.get_all_actors_of_class_with_tag(world, cls, tag)
        assert len(matches)==1, (tag, matches)
        return matches[0]
    actor = in_game(u.SkeletalMeshActor, 'GroomTestHead')
    sk = actor.skeletal_mesh_component
    hair_actor = in_game(u.GroomActor, 'GroomTestHair')
    hair = hair_actor.get_component_by_class(u.GroomComponent)
    cap = in_game(u.SceneCapture2D, 'GroomTestCamera').get_component_by_class(u.SceneCaptureComponent2D)
    rt = cap.texture_target
    cap.clear_show_only_components()
    cap.show_only_component(hair)
    sk.set_animation_mode(u.AnimationMode.ANIMATION_SINGLE_NODE)
    sk.set_animation(anim)
    record['world'] = world.get_path_name()
    record['bounds'] = [xyz(v) if isinstance(v,u.Vector) else v for v in u.SystemLibrary.get_component_bounds(hair)]
    record['camera_center'] = xyz(center)
    for mode in ('off', 'on'):
        # Disabling simulation requires the component override. Turning that
        # override off again restores the authored per-group settings unchanged.
        physics = hair.get_editor_property('simulation_settings')
        physics.set_editor_property('override_settings', mode == 'off')
        if mode == 'off':
            solver = physics.get_editor_property('solver_settings')
            solver.set_editor_property('enable_simulation', False)
            physics.set_editor_property('solver_settings', solver)
        hair.set_editor_property('simulation_settings', physics)
        sk.set_position(0, False)
        yield from frames(90)
        if mode == 'off':
            hair.set_material(0, neutral)
            yield from frames(64)
            record['neutral_effective'] = hair.get_material(0).get_path_name()
            capture('material-neutral')
            hair.set_material(0, imported)
            yield from frames(64)
            record['imported_effective'] = hair.get_material(0).get_path_name()
            capture('material-source')
            yield from frames(32)
            capture('material-repeat')
        capture(mode+'-rest', True)
        sk.set_position(1, False)
        for last, count in [(0,2), (2,8), (8,24), (24,90)]:
            yield from frames(count-last)
            capture(mode+'-hold'+str(count), True)
    level.editor_request_end_play()
    record['done'] = True


gen = main()
def tick(dt):
    if gen.gi_running:
        return
    try:
        next(gen)
        return
    except StopIteration:
        pass
    except Exception:
        record['error'] = traceback.format_exc()
    (out / 'capture.json').write_text(json.dumps(record, indent=2), encoding='utf8')
    u.unregister_slate_post_tick_callback(handle)
    u.SystemLibrary.quit_editor()


handle = u.register_slate_post_tick_callback(tick)
u.EditorPythonScripting.set_keep_python_script_alive(True)
