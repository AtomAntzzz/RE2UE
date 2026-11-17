"""Start a real chain import and prepare the existing native runtime test.

The selected source mesh/chain pairs must first pass the independent source-bone
check (see the integration report). This script never changes the mesh's saved
PhysicsAsset or PostProcessAnimBlueprint. Runtime validation uses a component
override in an isolated preview world through the native automation test.
After prepare_runtime_fixture, run capture_test before runtime_test and reload_test;
the native capture reads PhysicsAsset arrays that UE 5.8 does not expose to Python.
"""
import json
import os
from pathlib import Path

import unreal


def start_chain_import(library_id, binding_id, asset_key, target_mesh, destination, override=False):
    mesh = unreal.load_asset(target_mesh)
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise ValueError('Select the imported source SkeletalMesh: ' + target_mesh)
    request = unreal.REOperationRequest()
    request.library_id = library_id
    request.binding_id = binding_id
    request.asset_keys = [asset_key]
    request.mode = unreal.REImportMode.FLAT
    request.flat_target = destination
    request.chain_target_mesh = target_mesh
    request.replace_existing = override
    request.recheck = True
    return unreal.get_editor_subsystem(unreal.RE2UESubsystem).start_import(request)


def prepare_runtime_fixture(directory, source_path, mesh_path, physics_path, blueprint_path):
    for path, expected_type in [(mesh_path, unreal.SkeletalMesh), (physics_path, unreal.PhysicsAsset), (blueprint_path, unreal.AnimBlueprint)]:
        if not isinstance(unreal.load_asset(path), expected_type):
            raise ValueError('Missing or incorrect native output: ' + path)
    output = Path(directory)
    output.mkdir(parents=True, exist_ok=True)
    manifest = {'fixtures': [{
        'source': Path(source_path).as_posix(),
        'mesh': mesh_path,
        'physics': physics_path,
        'blueprint': blueprint_path,
    }]}
    (output / 'real-import-manifest.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')
    os.environ['RE2UE_CHAIN_ACCEPTANCE_DIRECTORY'] = str(output)
    return {
        'manifest': str(output / 'real-import-manifest.json'),
        'capture_test': 'RE2UE.Chain.CaptureFixture',
        'runtime_test': 'RE2UE.Chain.Runtime.RealPostProcess',
        'reload_test': 'RE2UE.ChainReload.Real',
        'runtime_report': str(output / 'runtime-postprocess.json'),
    }
