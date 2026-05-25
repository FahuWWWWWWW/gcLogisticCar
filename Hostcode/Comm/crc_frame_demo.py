#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
CRC-16/CCITT 与协议组帧演示（与 STM32 RPI_CRC16_CCITT、rpi_proto.py 一致）

用法:
  python crc_frame_demo.py
  python crc_frame_demo.py --cmd 0x10
  python crc_frame_demo.py --verify "AA550210007C1E"
"""

from __future__ import annotations

import argparse
import struct
import sys


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def build_frame(cmd: int, seq: int = 0, payload: bytes = b'') -> bytes:
    body = bytes([cmd, seq]) + payload
    crc = crc16_ccitt(body)
    return bytes([0xAA, 0x55, len(body)]) + body + struct.pack('<H', crc)


def verify_frame(raw: bytes) -> bool:
    if len(raw) < 7 or raw[0] != 0xAA or raw[1] != 0x55:
        return False
    length = raw[2]
    if len(raw) < 3 + length + 2:
        return False
    body = raw[3 : 3 + length]
    recv_crc = struct.unpack('<H', raw[3 + length : 3 + length + 2])[0]
    return crc16_ccitt(body) == recv_crc


def hex_to_bytes(s: str) -> bytes:
    s = s.replace(' ', '').replace('-', '')
    return bytes.fromhex(s)


def main() -> int:
    parser = argparse.ArgumentParser(description='RPI 协议 CRC / 组帧演示')
    parser.add_argument('--cmd', type=lambda x: int(x, 0), help='生成单条命令帧，如 0x10')
    parser.add_argument('--verify', type=str, help='验证 HEX 帧是否 CRC 正确')
    args = parser.parse_args()

    if args.verify:
        raw = hex_to_bytes(args.verify)
        ok = verify_frame(raw)
        print(f'帧: {raw.hex(" ").upper()}')
        print(f'CRC 校验: {"通过" if ok else "失败"}')
        return 0 if ok else 1

    samples = []
    if args.cmd is not None:
        samples.append(('自定义', args.cmd, b''))
    else:
        samples = [
            ('PING', 0x10, b''),
            (
                'RESET_POSE (1,0.5,0)',
                0x11,
                struct.pack('<fff', 1.0, 0.5, 0.0),
            ),
        ]

    print('=== CRC-16/CCITT 演示（body = CMD+SEQ+PAYLOAD）===\n')
    for name, cmd, payload in samples:
        body = bytes([cmd, 0]) + payload
        crc = crc16_ccitt(body)
        frame = build_frame(cmd, 0, payload)
        print(f'[{name}]')
        print(f'  body     : {body.hex(" ").upper()}')
        print(f'  CRC      : 0x{crc:04X}  (wire LE: {crc & 0xFF:02X} {(crc >> 8) & 0xFF:02X})')
        print(f'  串口 HEX : {frame.hex(" ").upper()}')
        print(f'  verify   : {verify_frame(frame)}')
        print()

    # 期望的 PING 应答（固件 RPI_FW_VERSION=0x0001）
    pong_body = bytes([0x90, 0x00, 0x01, 0x00])
    pong = bytes([0xAA, 0x55, len(pong_body)]) + pong_body + struct.pack(
        '<H', crc16_ccitt(pong_body)
    )
    print('[期望 PING 应答]')
    print(f'  {pong.hex(" ").upper()}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
