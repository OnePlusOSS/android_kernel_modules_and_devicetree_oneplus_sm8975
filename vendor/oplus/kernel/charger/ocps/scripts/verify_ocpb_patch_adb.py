#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
verify_ocpb_patch_adb.py — Windows/Linux: 通过 adb 验证 oplus_ocpb patch_load + trigger 流程

依赖: Python 3.8+、adb 在 PATH 中、设备已 root（写 sysfs 通常需要）

示例:
  python scripts/verify_ocpb_patch_adb.py --patch D:\\ocps\\patch_kernel.ocpb
  python scripts/verify_ocpb_patch_adb.py --patch patch.ocpb --serial <device_id> --skip-negative
  python scripts/verify_ocpb_patch_adb.py --negative-only
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import List, Optional, Tuple

# device_create(..., "oplus_ocpb") → /sys/class/oplus_ocpb/oplus_ocpb/
SYSFS = "/sys/class/oplus_ocpb/oplus_ocpb"
DEBUGFS_OCPS = "/sys/kernel/debug/ocps"
REMOTE_PATCH = "/data/local/tmp/ocpb_patch_verify.bin"
POLL_RO_ATTRS = (
    "ready",
    "base_state",
    "patch_load_state",
    "patch_state",
    "freeze_state",
    "base_version",
    "active_version",
    "effective_version",
    "applied_patch_version",
    "last_patch_error",
    "last_error",
)


class AdbError(RuntimeError):
    pass


def _dd_failed(dd_output: str, expected_min: int) -> bool:
    low = dd_output.lower()
    if "permission denied" in low or "invalid" in low or "no such file" in low:
        return True
    if "error" in low and "bytes copied" not in low:
        return True
    # 解析 "12345 bytes copied"
    for token in dd_output.replace("(", " ").split():
        if token.isdigit() and int(token) >= expected_min:
            return False
    return "bytes copied" not in dd_output


def run_adb(
    args: List[str],
    *,
    serial: Optional[str] = None,
    stdin_data: Optional[bytes] = None,
    check: bool = True,
) -> subprocess.CompletedProcess:
    cmd = ["adb"]
    if serial:
        cmd.extend(["-s", serial])
    cmd.extend(args)
    try:
        return subprocess.run(
            cmd,
            input=stdin_data,
            capture_output=True,
            check=check,
        )
    except FileNotFoundError as e:
        raise AdbError("未找到 adb，请安装 Android platform-tools 并加入 PATH") from e
    except subprocess.CalledProcessError as e:
        err = (e.stderr or b"").decode(errors="replace").strip()
        out = (e.stdout or b"").decode(errors="replace").strip()
        msg = err or out or str(e)
        raise AdbError(msg) from e


def adb_shell(cmd: str, *, serial: Optional[str] = None, check: bool = True) -> str:
    proc = run_adb(["shell", cmd], serial=serial, check=check)
    return (proc.stdout or b"").decode(errors="replace").strip()


def read_sysfs(name: str, *, serial: Optional[str] = None) -> str:
    if not re.fullmatch(r'[a-zA-Z0-9_]+', name):
        raise ValueError(f"Invalid sysfs attribute name: {name!r}")
    return adb_shell(f"cat {SYSFS}/{name} 2>/dev/null", serial=serial, check=False)


def write_trigger(value: str, *, serial: Optional[str] = None) -> Tuple[int, str]:
    """返回 (shell_exit_code, stderr/stdout 合并文本)"""
    valid_triggers = {"cancel", "commit", "1"}
    if value not in valid_triggers and not value.startswith("/"):
        raise ValueError(f"Invalid trigger value: {value!r}")
    # 避免 echo 在部分 shell 下解析异常，用 printf
    safe = value.replace("'", "'\\''")
    cmd = f"printf '%s' '{safe}' > {SYSFS}/trigger 2>&1; echo TRIGGER_EXIT=$?"
    text = adb_shell(cmd, serial=serial, check=False)
    exit_code = 0
    for line in text.splitlines():
        if line.startswith("TRIGGER_EXIT="):
            try:
                exit_code = int(line.split("=", 1)[1])
            except ValueError:
                exit_code = 1
    return exit_code, text


def read_debugfs(name: str, *, serial: Optional[str] = None) -> str:
    if not re.fullmatch(r'[a-zA-Z0-9_]+', name):
        raise ValueError(f"Invalid debugfs attribute name: {name!r}")
    return adb_shell(f"cat {DEBUGFS_OCPS}/{name} 2>/dev/null", serial=serial, check=False)


def is_commit_success(state: str, err: str, applied_ver: str) -> bool:
    if err not in ("0", ""):
        return False
    if applied_ver in ("", "none"):
        return False
    # commit 成功后 on_patch_committed 会写 applied，随后 patch_state 置 idle
    return state in ("applied", "idle")


def print_gate_help() -> None:
    print(
        """
[GATE] patch_state=pending_commit：多为 **旧版 oplus_ocpb.ko**（全局 phase/owner 挡 commit）。
      当前 ko 应在 verify/merge 后直接 commit；成功时 patch_state=idle、applied_patch_version 非 none。

新 ko 预期 dmesg:
  • patch merge ok, mark affected features pending_update
  • patch commit_active start
  • feature "ufcs...." update ok（UFCS 已注册且未持锁时）

若仍 pending:
  • 确认已刷入新 ko: dmesg | grep 'mark affected'
  • 或旧 ko: 退出快充 / printf runtime > trigger
"""
    )


def dump_state(title: str, *, serial: Optional[str] = None) -> None:
    print(f"\n=== {title} ===")
    for name in POLL_RO_ATTRS:
        val = read_sysfs(name, serial=serial)
        if val:
            print(f"  {name}: {val}")
    pend = read_debugfs("patch_pending_commit", serial=serial)
    if pend:
        print(f"  debugfs/patch_pending_commit: {pend}")
    stg = read_debugfs("staging_version", serial=serial)
    if stg:
        print(f"  debugfs/staging_version: {stg}")


def ensure_device(serial: Optional[str]) -> None:
    proc = run_adb(["get-state"], serial=serial, check=False)
    state = (proc.stdout or b"").decode().strip()
    if proc.returncode != 0 or state != "device":
        raise AdbError(f"设备不可用 (state={state!r})，请检查 USB 调试与授权")


def ensure_sysfs(serial: Optional[str]) -> None:
    out = adb_shell(f"test -d {SYSFS} && echo OK || echo MISSING", serial=serial)
    if "OK" not in out:
        raise AdbError(f"{SYSFS} 不存在，请确认 oplus_ocpb.ko 已加载")


def push_and_patch_load(
    local_patch: Path,
    *,
    serial: Optional[str],
    chunk: int,
) -> None:
    if not local_patch.is_file():
        raise AdbError(f"patch 文件不存在: {local_patch}")
    size = local_patch.stat().st_size
    if size == 0:
        raise AdbError("patch 文件为空")
    if size > 4 * 1024 * 1024:
        raise AdbError(f"patch 超过 4 MiB 上限 ({size} bytes)")

    print(f"推送 patch ({size} bytes) -> {REMOTE_PATCH}")
    run_adb(["push", str(local_patch), REMOTE_PATCH], serial=serial)

    write_trigger("cancel", serial=serial)

    # 优先一次性写入；大文件再按块 seek（Toybox/Busybox dd）
    if size <= chunk:
        out = adb_shell(
            f"dd if={REMOTE_PATCH} of={SYSFS}/patch_load 2>&1",
            serial=serial,
            check=False,
        )
        if _dd_failed(out, size):
            raise AdbError(f"dd patch_load 失败: {out}")
        print(f"  patch_load 一次写入 {size} bytes")
    else:
        offset = 0
        blk = chunk
        block_idx = 0
        while offset < size:
            n = min(blk, size - offset)
            # seek=输出块偏移, skip=输入块偏移（块大小固定为 blk）
            out = adb_shell(
                f"dd if={REMOTE_PATCH} of={SYSFS}/patch_load "
                f"bs={blk} count=1 skip={block_idx} seek={block_idx} 2>&1",
                serial=serial,
                check=False,
            )
            if _dd_failed(out, n):
                raise AdbError(f"dd patch_load 失败 @ block {block_idx}: {out}")
            offset += n
            block_idx += 1
            print(f"  patch_load block {block_idx} ({offset}/{size})")

    pls = read_sysfs("patch_load_state", serial=serial)
    print(f"patch_load_state -> {pls!r} (期望 ready)")


def wait_patch_done(
    *,
    serial: Optional[str],
    timeout_s: float,
    interval_s: float,
) -> Tuple[bool, str]:
    """返回 (是否 commit 完成, 结束时 patch_state)"""
    deadline = time.time() + timeout_s
    last_state = ""
    while time.time() < deadline:
        state = read_sysfs("patch_state", serial=serial)
        err = read_sysfs("last_patch_error", serial=serial)
        applied = read_sysfs("applied_patch_version", serial=serial)
        freeze = read_sysfs("freeze_state", serial=serial)
        if state != last_state:
            extra = f" freeze={freeze!r}" if freeze else ""
            print(f"  patch_state={state!r} last_patch_error={err!r}{extra}")
            if state == "pending_commit":
                print("  (门控中: 等待 RUNTIME + 无 owner 锁，或请退出快充)")
            last_state = state
        if state == "error":
            return False, state
        if is_commit_success(state, err, applied):
            return True, state
        time.sleep(interval_s)
    return False, read_sysfs("patch_state", serial=serial)


def run_positive(local_patch: Path, args: argparse.Namespace) -> int:
    dump_state("提交前", serial=args.serial)
    ready = read_sysfs("ready", serial=args.serial)
    if ready != "1":
        print("警告: ready != 1，base 未就绪，commit 可能失败")

    push_and_patch_load(local_patch, serial=args.serial, chunk=args.chunk)

    print("trigger commit ...")
    code, text = write_trigger("commit", serial=args.serial)
    print(f"  trigger exit={code}")
    if text and "TRIGGER_EXIT=" not in text:
        print(f"  shell: {text}")

    ok, final_state = wait_patch_done(
        serial=args.serial,
        timeout_s=args.timeout,
        interval_s=args.interval,
    )
    dump_state("提交后", serial=args.serial)

    ver = read_sysfs("applied_patch_version", serial=args.serial)
    err = read_sysfs("last_patch_error", serial=args.serial)
    if ok:
        print(f"\n[PASS] patch commit 成功 (patch_state={final_state!r}, applied={ver!r})")
        return 0

    if final_state == "pending_commit" and err in ("0", ""):
        print_gate_help()
        if args.accept_gate:
            print("[PASS-GATE] 已确认门控挂起（--accept-gate），patch_load/verify 路径正常")
            return 0
        print(
            "\n[WARN] 门控未在超时内释放；可加 --timeout 120 继续等，"
            "或 --accept-gate 仅验收加载/merge"
        )
        return 3

    print("\n[FAIL] patch 失败 (error 或非预期状态)")
    print("  建议: adb shell dmesg | grep -i ocpb")
    return 1


def run_negative(args: argparse.Namespace) -> int:
    print("\n--- 负向: trigger 写绝对路径 (期望失败) ---")
    code, _ = write_trigger("/data/vendor/ocps/patch_kernel.ocpb", serial=args.serial)
    print(f"  exit={code} (非 0 为预期)")

    print("\n--- 负向: 空 commit (期望失败) ---")
    write_trigger("cancel", serial=args.serial)
    code, _ = write_trigger("commit", serial=args.serial)
    err = read_sysfs("last_patch_error", serial=args.serial)
    print(f"  trigger exit={code}, last_patch_error={err!r}")

    print("\n--- 负向: cancel 丢弃缓冲 ---")
    if args.patch and Path(args.patch).is_file():
        push_and_patch_load(Path(args.patch), serial=args.serial, chunk=args.chunk)
        pls1 = read_sysfs("patch_load_state", serial=args.serial)
        write_trigger("cancel", serial=args.serial)
        pls2 = read_sysfs("patch_load_state", serial=args.serial)
        print(f"  patch_load_state: {pls1!r} -> {pls2!r} (cancel 后期望 idle)")
    else:
        print("  (跳过，未提供 --patch)")

    print("\n[INFO] 负向用例请人工确认 exit/errno 符合预期")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="通过 adb 验证 oplus_ocpb patch_load + trigger commit 流程",
    )
    parser.add_argument(
        "--patch", "-p",
        type=Path,
        help="本机 patch_kernel.ocpb 路径",
    )
    parser.add_argument(
        "--serial", "-s",
        help="adb 设备 serial（多设备时必填）",
    )
    parser.add_argument(
        "--chunk",
        type=int,
        default=65536,
        help="patch_load 分块大小（默认 64KiB）",
    )
    parser.add_argument(
        "--timeout",
        type=float,
        default=60.0,
        help="等待 commit 完成超时秒数（含门控释放，默认 60）",
    )
    parser.add_argument(
        "--accept-gate",
        action="store_true",
        help="若仅为 pending_commit（多为旧 ko 门控），退出码 0；新 ko 应直接 commit 成功",
    )
    parser.add_argument(
        "--interval",
        type=float,
        default=0.5,
        help="轮询间隔秒数",
    )
    parser.add_argument(
        "--negative-only",
        action="store_true",
        help="只跑负向用例",
    )
    parser.add_argument(
        "--skip-negative",
        action="store_true",
        help="跳过负向用例",
    )
    parser.add_argument(
        "--no-root-check",
        action="store_true",
        help="跳过 adb root 检查",
    )
    args = parser.parse_args()

    try:
        ensure_device(args.serial)
        if not args.no_root_check:
            uid = adb_shell("id -u", serial=args.serial, check=False)
            if uid != "0":
                print("尝试 adb root ...")
                run_adb(["root"], serial=args.serial, check=False)
                time.sleep(2)
                uid = adb_shell("id -u", serial=args.serial, check=False)
                if uid != "0":
                    print(
                        "警告: 当前非 root (uid=%s)，写 sysfs 可能失败；"
                        "可加 --no-root-check 忽略" % uid
                    )
        ensure_sysfs(args.serial)

        rc = 0
        if not args.negative_only:
            if not args.patch:
                parser.error("正向验证需要 --patch <patch_kernel.ocpb>")
            rc = run_positive(args.patch, args)
        if not args.skip_negative and not args.negative_only:
            run_negative(args)
        elif args.negative_only:
            rc = run_negative(args)
        return rc
    except AdbError as e:
        print(f"错误: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
