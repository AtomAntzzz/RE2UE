Zstandard 1.5.7 decompression-only amalgamation
Upstream: https://github.com/facebook/zstd/tree/v1.5.7
Commit: f8745da6ff1ad1e7bab384bd1f9d742439278e99
License: BSD-3-Clause (see LICENSE; upstream alternatively offers GPLv2).

Generated without source changes using the upstream build/single_file_libs tool:
python combine.py -r ../../lib -x legacy/zstd_legacy.h -o zstddeclib.inl zstddeclib-in.c
zstd.h is copied unchanged from lib/zstd.h.

RE2UE compiles this decoder locally in REPakZstd.c. No Python, executable,
system-installed zstd, or external runtime DLL is required by the plugin.
zstd_errors.h is copied unchanged from lib/zstd_errors.h.
