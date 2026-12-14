# DeuceSSH source and build

- Upstream repository https://github.com/RealDeuce/DeuceSSH
- Commit 26c6f87d09602da623dcad044ae9a0a54c9f264b
- Source archive third_party/deucessh/26c6f87/artifacts/DeuceSSH-26c6f87.zip
- Archive SHA-256 a66ffb7ebebc756c2fbea2d70cdafb188345f34983da8d4f7fe4c9d7c2b1bcb7

Windows builds the upstream source. Linux and FreeBSD apply the POSIX host-key file-stream adapter in third_party/deucessh/26c6f87/patches/posix-key-stream/. The adapter preserves SFX host-key ownership checks and uses the upstream parser and writer. All three platforms use the upstream stream and window handling.

The upstream LICENSE.md includes BSD-2-Clause terms and the bundled libcrux and Eurydice notices. The libcrux notice is also supplied separately.
