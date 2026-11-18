"""Update the three saved player demo levels in a dedicated G004 editor."""
import unreal


BASE = "/Game/RE2UE/ThreeGameAcceptance"
HEADS = {
    "MHWILDS": "FinalMaterials41/MHWILDS/Initial04/Mesh/SK_ch00_000_0000",
    "ONIMUSHA": "FinalMaterials41/ONIMUSHA/Initial29/Mesh/SK_ch001_00_10",
    "PRAGMATA": None,
}

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
for game, head_path in HEADS.items():
    assert levels.load_level(f"{BASE}/{game}/Player/L_PlayerDemo")
    scene = actors.get_all_level_actors()
    for light in (actor for actor in scene if isinstance(actor, (unreal.Light, unreal.SkyLight))):
        light.root_component.modify()
        light.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)

    # The empty demo maps have no sky geometry for the movable skylight to capture.
    sky, = (actor.root_component for actor in scene if isinstance(actor, unreal.SkyLight))
    sky.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    sky.set_cubemap(unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
    sky.set_intensity(1.2)

    if head_path:
        body, = (actor for actor in scene if isinstance(actor, unreal.Character))
        existing = [actor for actor in scene if actor.get_actor_label() == "PlayerDemo_Head"]
        if existing:
            head, = existing
            head.detach_from_actor(unreal.DetachmentRule.KEEP_WORLD, unreal.DetachmentRule.KEEP_WORLD,
                                   unreal.DetachmentRule.KEEP_WORLD)
        else:
            head = actors.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector())
            head.set_actor_label("PlayerDemo_Head")
        mesh = head.skeletal_mesh_component
        mesh.set_mobility(unreal.ComponentMobility.MOVABLE)
        mesh.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        head_asset = unreal.load_asset(f"{BASE}/{head_path}")
        assert head_asset
        mesh.set_skeletal_mesh_asset(head_asset)
        assert mesh.does_socket_exist("Head") and body.mesh.does_socket_exist("Head")
        # Both meshes use whole-character coordinates. Move the part's own bind-pose
        # Head joint to the origin of the animated body socket.
        bind = mesh.get_socket_transform("Head", unreal.RelativeTransformSpace.RTS_COMPONENT)
        snap = unreal.AttachmentRule.SNAP_TO_TARGET
        head.attach_to_component(body.mesh, "Head", snap, snap, snap, False)
        mesh.set_relative_transform(unreal.MathLibrary.invert_transform(bind), False, True)
    assert levels.save_current_level()
