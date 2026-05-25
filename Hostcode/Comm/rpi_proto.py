#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
树莓派 ↔ STM32 USB-CDC 通讯协议库（与固件 Task/T5_Comm/pi_protocol 一致）

帧格式: [0xAA][0x55][LEN][CMD][SEQ][PAYLOAD][CRC16]
LEN = CMD + SEQ + PAYLOAD 字节数（不含 CRC）
CRC16-CCITT: poly=0x1021, init=0xFFFF, little-endian 附加在帧尾
"""

from __future__ import annotations

import struct
from dataclasses import dataclass
from typing import Optional

PROTO_SYNC1 = 0xAA
PROTO_SYNC2 = 0x55

CMD_SYS_PING = 0x10
CMD_SYS_RESET_POSE = 0x11
CMD_SYS_GET_STATUS = 0x12

CMD_MOV_CRUISE_TO = 0x20
CMD_MOV_VEL = 0x21
CMD_MOV_STOP = 0x22
CMD_MOV_ESTOP = 0x23

CMD_ARM_GOTO = 0x30
CMD_ARM_GRASP = 0x31
CMD_ARM_PLACE = 0x32
CMD_ARM_OPEN = 0x33
CMD_ARM_CLOSE = 0x34

ACK_PING = 0x90


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if (crc & 0x8000) else (crc << 1)
            crc &= 0xFFFF
    return crc


@dataclass
class RpiProtoFrame:
    cmd: int
    seq: int
    payload: bytes = b''

    def encode(self) -> bytes:
        frame_data = struct.pack('BB', self.cmd, self.seq) + self.payload
        length = 1 + 1 + len(self.payload)
        crc = crc16_ccitt(frame_data)
        return (
            struct.pack('BB', PROTO_SYNC1, PROTO_SYNC2)
            + struct.pack('B', length)
            + frame_data
            + struct.pack('<H', crc)
        )

    @staticmethod
    def decode(data: bytes) -> 'RpiProtoFrame':
        if len(data) < 7:
            raise ValueError('frame too short')
        sync1, sync2, length = data[0], data[1], data[2]
        if sync1 != PROTO_SYNC1 or sync2 != PROTO_SYNC2:
            raise ValueError(f'invalid sync: {sync1:02X} {sync2:02X}')
        if len(data) < 3 + length + 2:
            raise ValueError('incomplete frame')
        frame_data = data[3:3 + length]
        crc_received = struct.unpack('<H', data[3 + length:3 + length + 2])[0]
        if crc16_ccitt(frame_data) != crc_received:
            raise ValueError(f'crc mismatch: got {crc_received:04X}')
        return RpiProtoFrame(frame_data[0], frame_data[1], frame_data[2:])


class RpiProtoClient:
    """串口上的协议客户端（树莓派或联调 PC 均可使用）"""

    def __init__(self, port: str, baudrate: int = 115200, timeout: float = 1.0):
        self.port = port
        self.baudrate = baudrate
        self.timeout = timeout
        self._ser = None
        self._seq = 0

    def connect(self) -> bool:
        import serial
        try:
            self._ser = serial.Serial(self.port, self.baudrate, timeout=self.timeout)
            return True
        except Exception as exc:
            print(f'[ERR] 无法打开 {self.port}: {exc}')
            return False

    def disconnect(self) -> None:
        if self._ser and self._ser.is_open:
            self._ser.close()
            self._ser = None

    def next_seq(self) -> int:
        s = self._seq
        self._seq = (self._seq + 1) % 256
        return s

    def send(self, frame: RpiProtoFrame) -> bool:
        try:
            raw = frame.encode()
            self._ser.write(raw)
            print(f'  -> TX CMD=0x{frame.cmd:02X} SEQ={frame.seq} payload={len(frame.payload)}B')
            return True
        except Exception as exc:
            print(f'  [ERR] 发送失败: {exc}')
            return False

    def recv(self) -> Optional[RpiProtoFrame]:
        import serial
        buf = b''
        try:
            while True:
                chunk = self._ser.read(1)
                if not chunk:
                    raise TimeoutError('recv timeout')
                buf += chunk
                if len(buf) >= 2 and buf[-2:] == bytes([PROTO_SYNC1, PROTO_SYNC2]):
                    # 从最后一个 sync 对齐重新拼帧
                    idx = buf.rfind(bytes([PROTO_SYNC1, PROTO_SYNC2]))
                    buf = buf[idx:]
                if len(buf) >= 3:
                    length = buf[2]
                    need = 3 + length + 2
                    if len(buf) >= need:
                        frame = RpiProtoFrame.decode(buf[:need])
                        print(f'  <- RX CMD=0x{frame.cmd:02X} SEQ={frame.seq} payload={len(frame.payload)}B')
                        return frame
        except Exception as exc:
            print(f'  [ERR] 接收失败: {exc}')
            return None

    def transact(self, frame: RpiProtoFrame, expect_cmd: Optional[int] = None) -> bool:
        if not self.send(frame):
            return False
        resp = self.recv()
        if resp is None:
            return False
        if expect_cmd is not None:
            return resp.cmd == expect_cmd
        return (resp.cmd & 0x80) != 0
