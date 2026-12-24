#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""从 tmp/dts/ufcs.dtsi 生成可读的 devboard_ufcs_phase02.ocpf（分层 struct，非拍平）。"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DTSI = ROOT / "tmp/dts/ufcs.dtsi"
OUT = Path(__file__).resolve().parent / "devboard_ufcs_phase02.ocpf"


class DtsiParseError(Exception):
    pass

SOC_NODES = [
    "strategy_soc_range_min",
    "strategy_soc_range_low",
    "strategy_soc_range_mid_low",
    "strategy_soc_range_mid",
    "strategy_soc_range_mid_high",
    "strategy_soc_range_high",
]
PUC_STEP_FIELDS = 5

TEMP_PROPS = [
    "strategy_temp_little_cold",
    "strategy_temp_cool",
    "strategy_temp_little_cool",
    "strategy_temp_little_cool_high",
    "strategy_temp_normal_low",
    "strategy_temp_normal_high",
    "strategy_temp_warm",
]

TOKEN_RE = re.compile(
    r"OPLUS_STRATEGY_USE_SUB_BATT_TEMP|"
    r"OPLUS_STRATEGY_USE_MAIN_BATT_TEMP|"
    r"OPLUS_STRATEGY_USE_SHELL_TEMP|"
    r"OPLUS_STRATEGY_USE_BATT_TEMP|"
    r"CURVE_CV|CURVE_EXIT|\d+"
)

STRATEGY_TEMP_TOKENS = frozenset(
    {
        "OPLUS_STRATEGY_USE_BATT_TEMP",
        "OPLUS_STRATEGY_USE_SHELL_TEMP",
        "OPLUS_STRATEGY_USE_MAIN_BATT_TEMP",
        "OPLUS_STRATEGY_USE_SUB_BATT_TEMP",
    }
)
CURVE_FLAG_TOKENS = frozenset({"CURVE_CV", "CURVE_EXIT"})

# DTS 宏名 → OCPD 枚举 oplus_strategy_temp_type 成员名
DTS_TEMP_TYPE_TO_ENUM = {
    "OPLUS_STRATEGY_USE_BATT_TEMP": "USE_BATT_TEMP",
    "OPLUS_STRATEGY_USE_SHELL_TEMP": "USE_SHELL_TEMP",
    "OPLUS_STRATEGY_USE_MAIN_BATT_TEMP": "USE_MAIN_BATT_TEMP",
    "OPLUS_STRATEGY_USE_SUB_BATT_TEMP": "USE_SUB_BATT_TEMP",
}


TEMP_TYPE_VALUE_TO_ENUM = {
    0: "USE_BATT_TEMP",
    1: "USE_SHELL_TEMP",
    2: "USE_MAIN_BATT_TEMP",
    3: "USE_SUB_BATT_TEMP",
}


def dts_temp_type_to_enum(tok) -> str:
    if isinstance(tok, str) and tok in DTS_TEMP_TYPE_TO_ENUM:
        return DTS_TEMP_TYPE_TO_ENUM[tok]
    if isinstance(tok, int):
        return TEMP_TYPE_VALUE_TO_ENUM.get(tok, str(tok))
    return str(tok)


def strip_dts_comments(s: str) -> str:
    return re.sub(r"/\*.*?\*/", " ", s)


def tokenize_nums(s: str) -> list:
    out = []
    for m in TOKEN_RE.finditer(s):
        t = m.group(0)
        if t in STRATEGY_TEMP_TOKENS or t in CURVE_FLAG_TOKENS:
            out.append(t)
        else:
            out.append(int(t))
    return out


def format_curve_flags(v) -> str:
    if isinstance(v, str):
        return v
    parts = []
    if v & 1:
        parts.append("CURVE_EXIT")
    if v & 2:
        parts.append("CURVE_CV")
    return " | ".join(parts) if parts else "0"


def parse_curve_to_steps(vals: list) -> list:
    """将 DTS 平坦数字流解析为 ufcs_puc_curve_step 列表（flags 用符号名）。"""
    steps = []
    i = 0
    while i < len(vals):
        if i + 3 >= len(vals):
            raise DtsiParseError(f"truncated curve step at token {i}: {vals[i:]}")
        vbus, vbat, ibus = vals[i], vals[i + 1], vals[i + 2]
        i += 3
        if i < len(vals) and vals[i] in CURVE_FLAG_TOKENS:
            parts = []
            while i < len(vals) and vals[i] in CURVE_FLAG_TOKENS:
                parts.append(vals[i])
                i += 1
            flags = " | ".join(parts)
        else:
            flags = format_curve_flags(vals[i])
            i += 1
        if i >= len(vals):
            raise DtsiParseError(f"truncated curve step (missing time): {vals}")
        time = vals[i]
        i += 1
        steps.append([vbus, vbat, ibus, flags, time])
    return steps


def chunk_steps(vals: list) -> list:
    if not vals:
        return []
    if len(vals) % PUC_STEP_FIELDS != 0:
        raise DtsiParseError(
            f"curve length {len(vals)} is not a multiple of {PUC_STEP_FIELDS}"
        )
    return [vals[i : i + PUC_STEP_FIELDS] for i in range(0, len(vals), PUC_STEP_FIELDS)]


STEP_FIELD_NAMES = (
    "target_vbus",
    "target_vbat",
    "target_ibus",
    "flags",
    "target_time",
)


def yaml_curve_steps(steps_or_flat: list, indent: int) -> str:
    """OCPF：struct 数组每项须为 mapping（ocps E:0016）。"""
    if not steps_or_flat:
        return "[]"
    steps = (
        steps_or_flat
        if isinstance(steps_or_flat[0], list)
        else parse_curve_to_steps(steps_or_flat)
    )
    sp = " " * indent
    inner = " " * (indent + 2)
    lines = []
    for step in steps:
        lines.append(f"{sp}- {STEP_FIELD_NAMES[0]}: {step[0]}")
        for name, val in zip(STEP_FIELD_NAMES[1:], step[1:]):
            lines.append(f"{inner}{name}: {val}")
    return "\n".join(lines)


def yaml_list(vals, indent: int) -> str:
    sp = " " * indent
    if not vals:
        return "[]"
    if len(vals) <= 8 and all(isinstance(v, int) for v in vals):
        return "[" + ", ".join(str(v) for v in vals) + "]"
    lines = ["["]
    for i, v in enumerate(vals):
        sep = "," if i + 1 < len(vals) else ""
        if isinstance(v, str):
            lines.append(f"{sp}  {v}{sep}")
        else:
            lines.append(f"{sp}  {v}{sep}")
    lines.append(f"{sp}]")
    return "\n".join(lines)


def parse_dtsi(text: str) -> dict:
    lines = text.splitlines()
    i = 0
    while i < len(lines) and "ufcs_charge_oplus_strategy" not in lines[i]:
        i += 1
    if i >= len(lines):
        raise DtsiParseError("ufcs_charge_oplus_strategy block not found")

    head = {}
    soc = {k: {} for k in SOC_NODES}
    cur_soc = None

    while i < len(lines):
        line = lines[i].strip()
        if line.startswith("};") and cur_soc is None and head and any(soc[k] for k in SOC_NODES):
            break
        if line.startswith("};") and cur_soc:
            cur_soc = None
            i += 1
            continue

        m = re.match(r"oplus,temp_type\s*=\s*<([^>]+)>", line)
        if m:
            head["temp_type"] = dts_temp_type_to_enum(tokenize_nums(m.group(1))[0])
            i += 1
            continue
        if line.startswith("oplus,soc_range"):
            m = re.search(r"<([^>]+)>", line)
            if not m:
                raise DtsiParseError(f"malformed soc_range at line {i + 1}")
            head["soc_range"] = tokenize_nums(m.group(1))
            i += 1
            continue
        if line.startswith("oplus,temp_range"):
            m = re.search(r"<([^>]+)>", line)
            if not m:
                raise DtsiParseError(f"malformed temp_range at line {i + 1}")
            head["temp_range"] = tokenize_nums(m.group(1))
            i += 1
            continue
        if line.startswith("oplus,iterm"):
            blob = line.split("<", 1)[1]
            j = i + 1
            while j < len(lines) and ">" not in blob:
                blob += " " + lines[j].strip()
                j += 1
            iterm_blob = strip_dts_comments(blob.split(">", 1)[0])
            head["iterm"] = tokenize_nums(iterm_blob)[:7]
            i = j + 1
            continue

        m = re.match(r"(strategy_soc_range_\w+)\s*\{", line)
        if m:
            cur_soc = m.group(1)
            i += 1
            continue

        if cur_soc:
            m = re.match(r"(strategy_temp_\w+)\s*=", line)
            if m:
                prop = m.group(1)
                inline = re.search(r"<([^>]+)>", line)
                if inline:
                    blob = inline.group(1)
                    i += 1
                else:
                    blob = line.split("<", 1)[1] if "<" in line else ""
                    j = i + 1
                    while j < len(lines) and ">" not in blob:
                        blob += " " + lines[j].strip()
                        j += 1
                    blob = strip_dts_comments(blob.split(">", 1)[0])
                    # j 已指向闭合行之后的首条未读行，勿 +1（否则会吞掉下一属性首行）
                    i = j
                vals = tokenize_nums(strip_dts_comments(blob))
                soc[cur_soc][prop] = parse_curve_to_steps(vals)
                continue
        i += 1

    for k in ("soc_range", "temp_range", "iterm"):
        if k not in head:
            raise DtsiParseError(f"missing oplus,{k} in {DTSI}")

    return {"head": head, "soc": soc}


def emit_ocpf(data: dict) -> str:
    h = data["head"]
    soc = data["soc"]
    lines = [
        "# SPDX-License-Identifier: GPL-2.0-only",
        "# 由 gen_ocpf_from_ufcs_dtsi.py 根据 tmp/dts/ufcs.dtsi 生成 — 人类可读分层配置",
        "",
        'ocpf_version: "1.0"',
        'release_version: "1.0.0"',
        "file_type: base",
        "",
        'product: "UFCS_PHASE02_DEVBOARD"',
        'platform: "generic"',
        'base: ""',
        "",
        "project_info:",
        "  project_code: [24831]",
        "  project_region: []",
        "  hardware_phase: []",
        "",
        "dts:",
        "  includes: []",
        "  passthrough: []",
        "  topology: {}",
        "",
        "ocpb:",
        '  kernel_output: "ufcs_phase02_kernel.ocpb"',
        '  hal_output: "ufcs_phase02_hal.ocpb"',
        "",
        "modules:",
        "  ufcs:",
        "    features:",
        "      ufcs_charge_oplus_strategy: true",
        "    ufcs_charge_oplus_strategy:",
        "      ufcs_charge_oplus_strategy:",
        f"        temp_type: {h.get('temp_type', 'USE_SHELL_TEMP')}",
        f"        soc_range: {yaml_list(h['soc_range'], 8)}",
        f"        temp_range: {yaml_list(h['temp_range'], 8)}",
        f"        iterm: {yaml_list(h['iterm'], 8)}",
    ]
    for node in SOC_NODES:
        lines.append(f"        {node}:")
        block = soc.get(node, {})
        for tp in TEMP_PROPS:
            vals = block.get(tp, [])
            if vals:
                lines.append(f"          {tp}:")
                lines.append(yaml_curve_steps(vals, 12))
            else:
                lines.append(f"          {tp}: []")
    lines.append("")
    return "\n".join(lines)


def main() -> None:
    try:
        text = DTSI.read_text()
        data = parse_dtsi(text)
    except DtsiParseError as e:
        print(f"Error: {e}", file=sys.stderr)
        sys.exit(1)
    OUT.write_text(emit_ocpf(data))
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
