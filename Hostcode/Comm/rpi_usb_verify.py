#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
树莓派主机侧 USB 通讯验证程序

用途:
  - 在真实树莓派上通过 USB-CDC 与 STM32 联调（默认 /dev/ttyACM*）
  - 在开发 PC 上也可用同一脚本走 workflow 自动化（COM 口），验证协议一致性

用法（树莓派）:
  pip3 install pyserial
  python3 rpi_usb_verify.py
  python3 rpi_usb_verify.py --port /dev/ttyACM0
  python3 rpi_usb_verify.py --list-ports

用法（PC 自动化 / 手动）:
  python Hostcode/Comm/rpi_usb_verify.py COM15
"""

from __future__ import annotations

import argparse
import glob
import os
import platform
import struct
import sys
import time
from typing import List, Optional, Tuple

# 同目录协议库
_SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if _SCRIPT_DIR not in sys.path:
    sys.path.insert(0, _SCRIPT_DIR)

from rpi_proto import (  # noqa: E402
    ACK_PING,
    CMD_ARM_GOTO,
    CMD_MOV_CRUISE_TO,
    CMD_MOV_ESTOP,
    CMD_MOV_VEL,
    CMD_SYS_PING,
    CMD_SYS_RESET_POSE,
    RpiProtoClient,
    RpiProtoFrame,
)


def list_serial_ports() -> List[str]:
    try:
        import serial.tools.list_ports
        return [p.device for p in serial.tools.list_ports.comports()]
    except ImportError:
        return []


def find_linux_stm32_port() -> Optional[str]:
    """树莓派/Linux：优先 by-id，其次 ttyACM/ttyUSB"""
    by_id = sorted(glob.glob('/dev/serial/by-id/*'))
    for link in by_id:
        name = os.path.basename(link).upper()
        if any(k in name for k in ('STM32', 'STLINK', '0483', 'STM', 'CDC')):
            return os.path.realpath(link)
    for dev in ('/dev/ttyACM0', '/dev/ttyACM1', '/dev/ttyUSB0', '/dev/ttyUSB1'):
        if os.path.exists(dev):
            return dev
    return None


def find_windows_usb_port() -> Optional[str]:
    try:
        import serial.tools.list_ports
    except ImportError:
        return None
    ports = list(serial.tools.list_ports.comports())
    def score(p) -> int:
        d = (p.description or '') + (p.manufacturer or '')
        s = 0
        if 'STM32' in d:
            s += 10
        if 'USB' in d and '蓝牙' not in d:
            s += 5
        if 'USB 串行' in d or 'Serial' in d:
            s += 3
        return s
    ranked = sorted(ports, key=score, reverse=True)
    return ranked[0].device if ranked and score(ranked[0]) > 0 else None


def auto_detect_port(user_port: Optional[str]) -> str:
    if user_port:
        return user_port
    system = platform.system()
    if system == 'Linux':
        port = find_linux_stm32_port()
        if port:
            print(f'[INFO] Linux 自动选择串口: {port}')
            return port
    elif system == 'Windows':
        port = find_windows_usb_port()
        if port:
            print(f'[INFO] Windows 自动选择串口: {port}')
            return port
    raise RuntimeError(
        '未找到 STM32 USB 串口。请指定 --port（树莓派常见 /dev/ttyACM0，PC 常见 COMx）'
    )


def run_test_suite(client: RpiProtoClient, settle_s: float) -> Tuple[bool, List[Tuple[str, bool]]]:
    print('')
    print('=' * 60)
    print('  Raspberry Pi Host — STM32 USB Protocol Verify')
    print('=' * 60)

    if settle_s > 0:
        print(f'[INFO] 等待 MCU/USB 就绪 {settle_s:.1f}s ...')
        time.sleep(settle_s)

    results: List[Tuple[str, bool]] = []

    print('\n[1/6] PING')
    ok = client.transact(RpiProtoFrame(CMD_SYS_PING, client.next_seq()), ACK_PING)
    results.append(('PING', ok))

    time.sleep(0.15)
    print('\n[2/6] RESET_POSE')
    payload = struct.pack('<fff', 1.0, 0.5, 0.0)
    ok = client.transact(RpiProtoFrame(CMD_SYS_RESET_POSE, client.next_seq(), payload))
    results.append(('RESET_POSE', ok))

    time.sleep(0.15)
    print('\n[3/6] CRUISE_TO')
    payload = struct.pack('<ffff', 2.0, 1.5, 0.0, 0.5)
    ok = client.transact(RpiProtoFrame(CMD_MOV_CRUISE_TO, client.next_seq(), payload))
    results.append(('CRUISE_TO', ok))

    time.sleep(0.15)
    print('\n[4/6] VEL_CONTROL')
    payload = struct.pack('<fff', 0.3, 0.1, 0.2)
    ok = client.transact(RpiProtoFrame(CMD_MOV_VEL, client.next_seq(), payload))
    results.append(('VEL_CONTROL', ok))

    time.sleep(0.15)
    print('\n[5/6] ARM_GOTO')
    payload = struct.pack('<ffff', 0.3, 0.2, 0.1, 0.0)
    ok = client.transact(RpiProtoFrame(CMD_ARM_GOTO, client.next_seq(), payload))
    results.append(('ARM_GOTO', ok))

    time.sleep(0.15)
    print('\n[6/6] ESTOP')
    ok = client.transact(RpiProtoFrame(CMD_MOV_ESTOP, client.next_seq()))
    results.append(('ESTOP', ok))

    passed = sum(1 for _, r in results if r)
    total = len(results)

    print('\n' + '=' * 60)
    print('  Summary')
    print('=' * 60)
    for name, r in results:
        print(f"  {'PASS' if r else 'FAIL'}  {name}")
    print(f'\n  Result: {passed}/{total}')

    return passed == total, results


def main() -> int:
    parser = argparse.ArgumentParser(
        description='树莓派主机 USB 协议验证（与 STM32 pi_protocol 配套）'
    )
    parser.add_argument('port', nargs='?', default=None, help='串口路径，如 /dev/ttyACM0 或 COM15')
    parser.add_argument('--baud', type=int, default=115200, help='波特率（默认 115200）')
    parser.add_argument('--timeout', type=float, default=1.0, help='串口读超时秒')
    parser.add_argument('--settle', type=float, default=1.0, help='连接后等待 MCU 就绪秒数')
    parser.add_argument('--list-ports', action='store_true', help='列出本机串口后退出')
    args = parser.parse_args()

    if args.list_ports:
        ports = list_serial_ports()
        if not ports:
            print('(no ports found — is pyserial installed?)')
        for p in ports:
            print(p)
        return 0

    try:
        port = auto_detect_port(args.port)
    except RuntimeError as exc:
        print(f'[FAIL] {exc}')
        return 1

    client = RpiProtoClient(port, baudrate=args.baud, timeout=args.timeout)
    if not client.connect():
        return 1

    print(f'[OK] Connected {port} @ {args.baud} bps ({platform.system()})')

    try:
        ok, _ = run_test_suite(client, args.settle)
        if ok:
            print('\n[OK] All host USB protocol checks passed.')
            return 0
        print('\n[FAIL] One or more checks failed.')
        return 1
    finally:
        client.disconnect()
        print('[INFO] Disconnected.')


if __name__ == '__main__':
    sys.exit(main())
