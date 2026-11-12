"""Inspect and update installed library types in the user's UE process.

Inside the target Editor via Remote Execution:
    import library_runtime
    library_runtime.enable_types(package, ['scn'], expected_pid=editor_pid)

The caller must reload RE Asset Browser afterwards. A terminal may inspect the
library, but cannot update it through this module. Windows AppData redirection
must be resolved by choosing the correct Editor, not by disabling isolation.
"""
import ctypes
from ctypes import wintypes
import hashlib
import json
import msvcrt
import os
from pathlib import Path
import re
import shutil
import uuid
import zipfile


def inspect_library(package):
    # Path.resolve() follows Windows redirection and would hide the difference.
    package = Path(os.path.abspath(package))
    get_path = ctypes.WinDLL('kernel32', use_last_error=True).GetFinalPathNameByHandleW
    get_path.argtypes = [wintypes.HANDLE, wintypes.LPWSTR, wintypes.DWORD, wintypes.DWORD]
    get_path.restype = wintypes.DWORD
    with package.open('rb') as handle:
        buffer = ctypes.create_unicode_buffer(32768)
        count = get_path(msvcrt.get_osfhandle(handle.fileno()), buffer, len(buffer), 0)
        if not count:
            raise ctypes.WinError(ctypes.get_last_error())
        if count >= len(buffer):
            raise ValueError('Resolved file path exceeds the Windows path buffer')
        physical = buffer.value.removeprefix('\\\\?\\')
        stat = os.fstat(handle.fileno())
        with zipfile.ZipFile(handle) as archive:
            members = [n for n in archive.namelist()
                       if Path(n).name.startswith('GameInfo_') and n.endswith('.json')]
            if len(members) != 1:
                raise ValueError('Expected exactly one GameInfo JSON member')
            data = archive.read(members[0])
            metadata = json.loads(data)
    types = metadata['fileTypeWhiteList']
    if not isinstance(types, list) or any(not isinstance(t, str) for t in types):
        raise ValueError('fileTypeWhiteList must be an array of strings')
    return {'pid': os.getpid(), 'path': str(package), 'physical_path': physical,
            'redirected': os.path.normcase(str(package)) != os.path.normcase(physical),
            'file_id': stat.st_ino, 'size': stat.st_size, 'types': types,
            'game_info': members[0], 'game_info_sha256': hashlib.sha256(data).hexdigest()}


def enable_types(package, types, *, expected_pid):
    if os.getpid() != expected_pid:
        raise RuntimeError(f'Wrong Editor PID: expected {expected_pid}, got {os.getpid()}')
    # UE's module is the execution boundary; do not silently use a terminal copy.
    import unreal
    before = inspect_library(package)
    if before['redirected']:
        raise RuntimeError(f"Library is redirected to {before['physical_path']}; use the user's unredirected Editor")
    if not types or any(not isinstance(t, str) or not re.fullmatch(r'[a-z][a-z0-9]*', t) for t in types):
        raise ValueError('Provide lowercase resource types, for example scn or motlist')
    package = Path(before['path'])
    if package.suffix != '.reassetlib':
        raise ValueError('Expected a .reassetlib package')
    after = list(dict.fromkeys(before['types'] + types))
    # REAssetLibrary treats an empty whitelist as unrestricted.
    if not before['types'] or after == before['types']:
        return dict(before, changed=False)
    backup = package.with_name(package.name + '.' + uuid.uuid4().hex + '.bak')
    pending = package.with_name(package.name + '.' + uuid.uuid4().hex + '.pending')
    hashes = {}
    shutil.copy2(package, backup)
    try:
        with zipfile.ZipFile(package) as source, zipfile.ZipFile(pending, 'w') as target:
            target.comment = source.comment
            for member in source.infolist():
                data = source.read(member.filename)
                if member.filename == before['game_info']:
                    metadata = json.loads(data)
                    metadata['fileTypeWhiteList'] = after
                    data = json.dumps(metadata, ensure_ascii=False, indent=2).encode('utf-8')
                else:
                    hashes[member.filename] = hashlib.sha256(data).hexdigest()
                target.writestr(member, data)
        with zipfile.ZipFile(pending) as check:
            for name, digest in hashes.items():
                if hashlib.sha256(check.read(name)).hexdigest() != digest:
                    raise ValueError(f'Unchanged ZIP member verification failed: {name}')
        if inspect_library(pending)['types'] != after:
            raise ValueError('Updated whitelist verification failed')
        os.replace(pending, package)
    finally:
        pending.unlink(missing_ok=True)
    return dict(inspect_library(package), changed=True, before=before['types'],
                after=after, backup=str(backup), unchanged_members=len(hashes))
