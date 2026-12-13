#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Assemble the local P30 test runtime offline from pinned inputs and a trusted host build."""

import argparse
import hashlib
import io
from pathlib import Path
import struct
import tarfile
import tempfile
import zipfile

APK_SHA = "193c67713a63a5829a3472820a20b9f4484883f8541314642afddf85fba99ecc"
PANVK_SHA = "1abdad410261d0d35004264e447ee20ad3409a0fe823a50adcd5ac8b493a67c9"
BUNDLE = "assets/gpu/reims-graphics.bundle"
RELAY = "lib/arm64-v8a/libidroidrelay.so"
BUNDLE_FILES = ("Info.plist", "reims-graphics", "wire-version-3", "_CodeSignature/CodeResources")
HOST_LIBS = ("libreims_vgpu.so", "libreims_vgpu_compile.so", "libidroid_vulkan.so")
PANVK = "libvulkan_panfrost.so"
PROGRAMS = ("p30host", "p30relay", "libreims_vgpu_compile.so")
OUTPUTS = ("stage.tar", "payload.sha256", "stage.sha256")


def digest(stream):
    h = hashlib.sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b""):
        h.update(block)
    return h.hexdigest()


def require_hash(stream, label, expected):
    actual = digest(stream)
    if actual != expected:
        raise ValueError(f"{label} SHA-256 mismatch: {actual}, expected {expected}")
    stream.seek(0)


def check_elf(stream, name, size):
    # AArch64 Android shared objects and PIEs use ET_DYN.
    header = stream.read(64)
    if (len(header) != 64 or header[:7] != b"\x7fELF\x02\x01\x01"
            or struct.unpack_from("<HHI", header, 16) != (3, 183, 1)):
        raise ValueError(f"{name}: expected a little-endian AArch64 ELF64 DYN file")
    entry, offset = struct.unpack_from("<QQ", header, 24)
    stride, count = struct.unpack_from("<HH", header, 54)
    if stride != 56 or count == 0 or offset + stride * count > size:
        raise ValueError(f"{name}: invalid ELF program header table")
    stream.seek(offset)
    kinds = set()
    for _ in range(count):
        kind, _, start, _, _, length, _, _ = struct.unpack("<IIQQQQQQ", stream.read(56))
        if length and start + length > size:
            raise ValueError(f"{name}: truncated ELF segment")
        kinds.add(kind)
    if not {1, 2}.issubset(kinds) or (3 in kinds) != (name in PROGRAMS):
        raise ValueError(f"{name}: unexpected ELF load, dynamic or interpreter segments")
    if name in PROGRAMS and not entry:
        raise ValueError(f"{name}: missing executable entry point")
    stream.seek(0)


def add_file(archive, name, stream):
    size = stream.seek(0, 2)
    stream.seek(0)
    member = tarfile.TarInfo(name)
    member.size = size
    if name.startswith(BUNDLE + "/"):
        member.mode = 0o755 if name == BUNDLE + "/reims-graphics" else 0o644
    else:
        check_elf(stream, name, size)
        member.mode = 0o700 if name in PROGRAMS else 0o600
    archive.addfile(member, stream)


def assemble(args, stage):
    # Explicit names only. Never execute or unpack arbitrary archive entries.
    with args.apk.open("rb") as apk, args.panvk.open("rb") as panvk:
        require_hash(apk, "iDroid 58d0b3e APK", APK_SHA)
        require_hash(panvk, "PanVK 1.0.004", PANVK_SHA)
        with zipfile.ZipFile(apk) as z, tarfile.open(stage, "w", format=tarfile.USTAR_FORMAT) as tar:
            for folder in (BUNDLE, BUNDLE + "/_CodeSignature"):
                directory = tarfile.TarInfo(folder)
                directory.type = tarfile.DIRTYPE
                directory.mode = 0o755
                tar.addfile(directory)
            for tail in BUNDLE_FILES:
                name = BUNDLE + "/" + tail
                data = z.read(name)
                if tail == "reims-graphics" and data[:8] != struct.pack("<II", 0xfeedfacf, 0x0100000c):
                    raise ValueError("Expected the arm64 Metal bundle")
                add_file(tar, name, io.BytesIO(data))
            with (args.host / "libgpuhost.so").open("rb") as host:
                add_file(tar, "p30host", host)
            add_file(tar, "p30relay", io.BytesIO(z.read(RELAY)))
            for name in HOST_LIBS:
                with (args.host / name).open("rb") as lib:
                    add_file(tar, name, lib)
            add_file(tar, PANVK, panvk)


def package(args):
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output) as temp:
        work = Path(temp)
        stage = work / "stage.tar"
        assemble(args, stage)
        # Hash the actual archived bytes, with the original manifest's order and CRLF.
        lines = []
        with tarfile.open(stage, "r:") as tar:
            for member in tar:
                if member.isfile():
                    with tar.extractfile(member) as stream:
                        lines.append(f"{digest(stream)}  {member.name}\r\n")
        if len(lines) != 10 or lines[-1] != f"{PANVK_SHA}  {PANVK}\r\n":
            raise ValueError("Unexpected payload in stage.tar")
        (work / "payload.sha256").write_bytes("".join(lines).encode("ascii"))
        with stage.open("rb") as stream:
            stage_hash = digest(stream)
        (work / "stage.sha256").write_bytes(stage_hash.encode("ascii"))
        for name in OUTPUTS:
            (work / name).replace(args.output / name)
        print(f"{stage_hash}  {args.output / 'stage.tar'}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apk", type=Path, required=True, help="Original iDroid 58d0b3e APK")
    parser.add_argument("--host", type=Path, required=True, help="Trusted build-host.ps1 output directory")
    parser.add_argument("--panvk", type=Path, required=True, help="PanVK 1.0.004 libvulkan_panfrost.so")
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent / "local-runtime",
                        help="Destination (default: local-runtime next to this script)")
    args = parser.parse_args()
    try:
        package(args)
    except (OSError, ValueError, KeyError, struct.error, tarfile.TarError, zipfile.BadZipFile) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()

