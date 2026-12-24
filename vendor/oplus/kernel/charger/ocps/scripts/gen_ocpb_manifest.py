#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""
gen_ocpb_manifest.py — Generate PIFO manifest for kernel multi-candidate selection

Reads .ocpb files from a directory, extracts their PIFO (Project Info) section,
and writes a manifest file in compact short-form format that the kernel module
oplus_ocpb.ko consumes via request_firmware("ocps/kernel_manifest.ocpsm").

Manifest line format (per SCAN-02 / ocpb_format.h):
    <ocpb_relative_name>|<PIFO_summary>

PIFO_summary encoding:
    N                                          — PIFO empty (project_info_offset == 0)
    C<count>:<val1>,<val2>|R<count>:<val>|P0   — PIFO v1, compact short-form
    C<count>:<val1>,<val2>|R<count>:<val>|P0|B:<battery_type_str> — PIFO v2, with battery_type

Usage:
    python3 gen_ocpb_manifest.py <ocpb_dir> [--output <manifest_path>]
    python3 gen_ocpb_manifest.py <ocpb_dir>  # writes <ocpb_dir>/kernel_manifest.ocpsm

Example output:
    ocps/product_20021_E1.ocpb|C1:20021|R1:225|P0
    ocps/product_20021.ocpb|C1:20021|R0|P0|B:silicon
    ocps/generic.ocpb|N
"""

import argparse
import os
import struct
import sys

# --- Constants from ocpb_format.h (must match kernel definitions) ---
OCPB_HEADER_SIZE = 64
OCPB_MAGIC_LE = 0x4250434F
PIFO_MAGIC = b"PIFO"
PIFO_WIRE_VERSION_V1 = 1
PIFO_WIRE_VERSION_V2 = 2
PIFO_MAX_PROJECTS = 32
PIFO_MAX_LIST_U8 = 256
FW_NAME_MAX = 128
PIFO_SUMMARY_MAX_LEN = 512
MAX_MANIFEST_CANDIDATES = 64
MANIFEST_LINE_SEP = "|"
FIELD_SEP = "|"
VALUE_SEP = ","
COUNT_SEP = ":"
EMPTY_MARKER = "N"
CODE_PREFIX = "C"
REGION_PREFIX = "R"
PHASE_PREFIX = "P"
BATTERY_TYPE_PREFIX = "B"
BATTERY_TYPE_LEN = 16

# project_info_offset is at byte offset 60 in the OCPB header (u32 LE)
PROJECT_INFO_OFFSET_BYTE = 60


def read_pifo_from_ocpb(filepath):
    """Extract PIFO data from an OCPB binary file.

    Returns:
        dict with keys: 'codes' (list of u32), 'regions' (list of u8),
        'phases' (list of u8), 'battery_type' (str or None),
        'pifo_empty' (bool)
        Or None on error (skipped file).
    """
    with open(filepath, "rb") as f:
        data = f.read()

    if len(data) < OCPB_HEADER_SIZE:
        print(f"  SKIP: {filepath} — file too small ({len(data)} bytes)", file=sys.stderr)
        return None

    # Validate OCPB magic
    magic = struct.unpack_from("<I", data, 0)[0]
    if magic != OCPB_MAGIC_LE:
        print(f"  SKIP: {filepath} — not an OCPB file (magic={magic:#010x})", file=sys.stderr)
        return None

    # Read project_info_offset (u32 LE at byte 60)
    pifo_offset = struct.unpack_from("<I", data, PROJECT_INFO_OFFSET_BYTE)[0]

    if pifo_offset == 0:
        # No PIFO section — D-16-3: allowed
        return {"codes": [], "regions": [], "phases": [], "battery_type": None, "pifo_empty": True}

    # Validate PIFO offset range
    total_size = struct.unpack_from("<I", data, 16)[0]  # total_size at offset 16
    if pifo_offset < OCPB_HEADER_SIZE or pifo_offset + 8 > total_size:
        print(f"  SKIP: {filepath} — PIFO offset {pifo_offset} out of range", file=sys.stderr)
        return None

    # Read PIFO header (8 bytes): magic[4] + version(u16 LE) + reserved[2]
    pifo_magic = data[pifo_offset:pifo_offset + 4]
    if pifo_magic != PIFO_MAGIC:
        print(f"  SKIP: {filepath} — PIFO magic mismatch at offset {pifo_offset}", file=sys.stderr)
        return None

    pifo_version = struct.unpack_from("<H", data, pifo_offset + 4)[0]
    if pifo_version not in (PIFO_WIRE_VERSION_V1, PIFO_WIRE_VERSION_V2):
        print(f"  SKIP: {filepath} — unsupported PIFO version {pifo_version}", file=sys.stderr)
        return None

    # Determine PIFO region end (before signature or at total_size)
    sig_offset = struct.unpack_from("<I", data, 40)[0]
    sig_algo = data[22]  # sig_algorithm at offset 22
    if sig_algo != 0 and sig_offset > pifo_offset:
        pifo_end = sig_offset
    else:
        pifo_end = total_size

    payload_start = pifo_offset + 8  # after PIFO header
    payload_len = pifo_end - payload_start

    if payload_len <= 0:
        print(f"  SKIP: {filepath} — no PIFO payload", file=sys.stderr)
        return None

    payload = data[payload_start:pifo_end]
    pos = 0

    # Parse code_count + code_count × u32 project_code
    if pos + 4 > payload_len:
        print(f"  SKIP: {filepath} — PIFO payload truncated (codes)", file=sys.stderr)
        return None
    code_count = struct.unpack_from("<I", payload, pos)[0]
    pos += 4

    if code_count == 0 or code_count > PIFO_MAX_PROJECTS:
        print(f"  SKIP: {filepath} — invalid code_count {code_count}", file=sys.stderr)
        return None

    if pos + code_count * 4 > payload_len:
        print(f"  SKIP: {filepath} — PIFO payload truncated (code values)", file=sys.stderr)
        return None

    codes = []
    for i in range(code_count):
        codes.append(struct.unpack_from("<I", payload, pos)[0])
        pos += 4

    # Parse region_count + region_count × u8 project_region
    if pos + 4 > payload_len:
        print(f"  SKIP: {filepath} — PIFO payload truncated (regions header)", file=sys.stderr)
        return None
    region_count = struct.unpack_from("<I", payload, pos)[0]
    pos += 4

    if region_count > PIFO_MAX_LIST_U8:
        print(f"  SKIP: {filepath} — invalid region_count {region_count}", file=sys.stderr)
        return None

    if pos + region_count > payload_len:
        print(f"  SKIP: {filepath} — PIFO payload truncated (region values)", file=sys.stderr)
        return None

    regions = list(payload[pos:pos + region_count])
    pos += region_count

    # Parse phase_count + phase_count × u8 hardware_phase
    if pos + 4 > payload_len:
        print(f"  SKIP: {filepath} — PIFO payload truncated (phases header)", file=sys.stderr)
        return None
    phase_count = struct.unpack_from("<I", payload, pos)[0]
    pos += 4

    if phase_count > PIFO_MAX_LIST_U8:
        print(f"  SKIP: {filepath} — invalid phase_count {phase_count}", file=sys.stderr)
        return None

    if pos + phase_count > payload_len:
        print(f"  SKIP: {filepath} — PIFO payload truncated (phase values)", file=sys.stderr)
        return None

    phases = list(payload[pos:pos + phase_count])
    pos += phase_count

    # PIFO v2: parse battery_type_len + NUL-terminated battery_type
    battery_type = None
    if pifo_version == PIFO_WIRE_VERSION_V2:
        if pos + 4 > payload_len:
            print(f"  SKIP: {filepath} — PIFO v2 payload truncated (battery_type_len)", file=sys.stderr)
            return None
        bat_type_len = struct.unpack_from("<I", payload, pos)[0]
        pos += 4

        if bat_type_len > BATTERY_TYPE_LEN:
            print(f"  SKIP: {filepath} — battery_type_len {bat_type_len} exceeds max {BATTERY_TYPE_LEN}", file=sys.stderr)
            return None

        if bat_type_len > 0:
            if pos + bat_type_len + 1 > payload_len:
                print(f"  SKIP: {filepath} — PIFO v2 payload truncated (battery_type string)", file=sys.stderr)
                return None
            # NUL-terminated string
            bat_str_bytes = payload[pos:pos + bat_type_len]
            # Verify NUL terminator
            if payload[pos + bat_type_len] != 0:
                print(f"  SKIP: {filepath} — battery_type not NUL-terminated", file=sys.stderr)
                return None
            battery_type = bat_str_bytes.decode("utf-8", errors="replace")
            pos += bat_type_len + 1  # string + NUL byte

    return {"codes": codes, "regions": regions, "phases": phases, "battery_type": battery_type, "pifo_empty": False}


def format_pifo_summary(pifo):
    """Format PIFO data into compact short-form summary string.

    Matches kernel parsing in ocpb_parse_pifo_summary() (ocpb_pifo.c).
    """
    if pifo["pifo_empty"]:
        return EMPTY_MARKER

    parts = []

    # Codes: C<count>:<val1>,<val2>,...
    c_count = len(pifo["codes"])
    if c_count > 0:
        vals = VALUE_SEP.join(str(c) for c in pifo["codes"])
        parts.append(f"{CODE_PREFIX}{c_count}{COUNT_SEP}{vals}")
    else:
        parts.append(f"{CODE_PREFIX}{c_count}")

    # Regions: R<count>:<val1>,<val2>,... or R0 for unconstrained
    r_count = len(pifo["regions"])
    if r_count > 0:
        vals = VALUE_SEP.join(str(r) for r in pifo["regions"])
        parts.append(f"{REGION_PREFIX}{r_count}{COUNT_SEP}{vals}")
    else:
        parts.append(f"{REGION_PREFIX}{r_count}")

    # Phases: P<count>:<val1>,<val2>,... or P0 for unconstrained
    p_count = len(pifo["phases"])
    if p_count > 0:
        vals = VALUE_SEP.join(str(p) for p in pifo["phases"])
        parts.append(f"{PHASE_PREFIX}{p_count}{COUNT_SEP}{vals}")
    else:
        parts.append(f"{PHASE_PREFIX}{p_count}")

    # Battery type: B:<string> (optional, only when PIFO v2 has battery_type)
    if pifo["battery_type"] is not None:
        parts.append(f"{BATTERY_TYPE_PREFIX}{COUNT_SEP}{pifo['battery_type']}")

    return FIELD_SEP.join(parts)


def generate_manifest(ocpb_dir, output_path=None):
    """Scan directory for .ocpb files and generate manifest.

    Args:
        ocpb_dir: directory containing .ocpb files (e.g. build output)
        output_path: path to write manifest file; defaults to
                     <ocpb_dir>/kernel_manifest.ocpsm
    """
    if output_path is None:
        output_path = os.path.join(ocpb_dir, "kernel_manifest.ocpsm")

    # Collect .ocpb files, sorted for deterministic output
    ocpb_files = sorted(
        f for f in os.listdir(ocpb_dir) if f.endswith(".ocpb")
    )

    if not ocpb_files:
        print(f"No .ocpb files found in {ocpb_dir}", file=sys.stderr)
        # Write empty manifest so kernel sees manifest exists but no candidates
        with open(output_path, "w") as mf:
            pass
        return

    lines = []
    count = 0

    for fname in ocpb_files:
        if count >= MAX_MANIFEST_CANDIDATES:
            print(f"  WARN: reached max {MAX_MANIFEST_CANDIDATES} candidates, "
                  f"skipping remaining files", file=sys.stderr)
            break

        filepath = os.path.join(ocpb_dir, fname)
        pifo = read_pifo_from_ocpb(filepath)

        if pifo is None:
            continue

        # Relative name: must match what request_firmware() expects
        # The kernel uses relative path "ocps/<filename>" under /odm/firmware/
        rel_name = f"ocps/{fname}"

        summary = format_pifo_summary(pifo)
        line = f"{rel_name}{MANIFEST_LINE_SEP}{summary}"

        # Length check (kernel skips lines >= FW_NAME_MAX + SUMMARY_MAX_LEN)
        if len(line) >= FW_NAME_MAX + PIFO_SUMMARY_MAX_LEN:
            print(f"  SKIP: {fname} — manifest line too long ({len(line)} chars)",
                  file=sys.stderr)
            continue

        lines.append(line)
        count += 1

    with open(output_path, "w") as mf:
        mf.write("\n".join(lines))
        if lines:
            mf.write("\n")

    print(f"Manifest written: {output_path} ({count} candidates)")


def main():
    parser = argparse.ArgumentParser(
        description="Generate PIFO manifest for OCPB kernel multi-candidate selection"
    )
    parser.add_argument(
        "ocpb_dir",
        help="Directory containing .ocpb files to scan"
    )
    parser.add_argument(
        "--output", "-o",
        default=None,
        help="Output manifest file path (default: <ocpb_dir>/kernel_manifest.ocpsm)"
    )
    args = parser.parse_args()

    if not os.path.isdir(args.ocpb_dir):
        print(f"Error: {args.ocpb_dir} is not a directory", file=sys.stderr)
        sys.exit(1)

    generate_manifest(args.ocpb_dir, args.output)


if __name__ == "__main__":
    main()