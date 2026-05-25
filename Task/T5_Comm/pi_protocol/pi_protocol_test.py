#!/usr/bin/env python3
# -*- coding: utf-8 -*-

"""
树莓派通讯协议 - PC 端测试工具

用于测试 STM32 的 RPI 协议实现。
可以模拟树莓派发送各种命令，验证 STM32 的处理能力。
"""

import serial
import struct
import time
import sys
from typing import Tuple, List

# ==================== CRC16 CCITT ====================

def crc16_ccitt(data: bytes) -> int:
    """计算 CRC16-CCITT (poly=0x1021, init=0xFFFF)"""
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if (crc & 0x8000) else (crc << 1)
            crc &= 0xFFFF
    return crc

# ==================== 协议常数 ====================

PROTO_SYNC1 = 0xAA
PROTO_SYNC2 = 0x55

# 命令字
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

CMD_DISP_TASKCODE = 0x40
CMD_DISP_STATS = 0x41

EVT_POSE = 0x60
ACK_PING = 0x90

# ==================== 帧编码/解码 ====================

class RpiProtoFrame:
    """RPI 协议帧"""
    
    def __init__(self, cmd: int, seq: int, payload: bytes = b''):
        self.cmd = cmd
        self.seq = seq
        self.payload = payload
    
    def encode(self) -> bytes:
        """编码为二进制帧"""
        frame_data = struct.pack('BB', self.cmd, self.seq) + self.payload

        # LEN = CMD + SEQ + PAYLOAD（不含 CRC，见 Plan 4.8.1）
        length = 1 + 1 + len(self.payload)

        crc = crc16_ccitt(frame_data)
        crc_bytes = struct.pack('<H', crc)

        frame = struct.pack('BB', PROTO_SYNC1, PROTO_SYNC2) + \
                struct.pack('B', length) + \
                frame_data + crc_bytes
        
        return frame
    
    @staticmethod
    def decode(data: bytes) -> 'RpiProtoFrame':
        """从二进制数据解码"""
        if len(data) < 7:
            raise ValueError("Frame too short")
        
        sync1, sync2, length = data[0], data[1], data[2]
        
        if sync1 != PROTO_SYNC1 or sync2 != PROTO_SYNC2:
            raise ValueError(f"Invalid sync bytes: {sync1:02X} {sync2:02X}")
        
        if len(data) < 3 + length + 2:
            raise ValueError("Incomplete frame")

        frame_start = 3
        frame_data = data[frame_start:frame_start + length]
        crc_received = struct.unpack('<H', data[frame_start + length:frame_start + length + 2])[0]
        
        crc_calc = crc16_ccitt(frame_data)
        if crc_calc != crc_received:
            raise ValueError(f"CRC mismatch: expected {crc_calc:04X}, got {crc_received:04X}")
        
        cmd = frame_data[0]
        seq = frame_data[1]
        payload = frame_data[2:]
        
        return RpiProtoFrame(cmd, seq, payload)

# ==================== 串口客户端 ====================

class RpiProtoClient:
    """RPI 协议客户端"""
    
    def __init__(self, port: str, baudrate: int = 115200, timeout: float = 1.0):
        self.port = port
        self.baudrate = baudrate
        self.timeout = timeout
        self.ser = None
        self.seq_counter = 0
    
    def connect(self):
        """连接串口"""
        try:
            self.ser = serial.Serial(self.port, self.baudrate, timeout=self.timeout)
            print(f"✓ 已连接: {self.port} @ {self.baudrate} bps")
            return True
        except Exception as e:
            print(f"✗ 连接失败: {e}")
            return False
    
    def disconnect(self):
        """断开连接"""
        if self.ser:
            self.ser.close()
            print("✓ 已断开连接")
    
    def send_frame(self, frame: RpiProtoFrame) -> bool:
        """发送帧"""
        try:
            data = frame.encode()
            self.ser.write(data)
            print(f"  → 发送: CMD=0x{frame.cmd:02X}, SEQ={frame.seq}, LEN={len(frame.payload)}")
            return True
        except Exception as e:
            print(f"  ✗ 发送失败: {e}")
            return False
    
    def recv_frame(self) -> RpiProtoFrame:
        """接收帧"""
        try:
            buffer = b''
            while True:
                byte = self.ser.read(1)
                if not byte:
                    raise TimeoutError("接收超时")
                
                buffer += byte
                
                # 尝试解析帧
                if len(buffer) >= 2 and buffer[0:2] == bytes([PROTO_SYNC1, PROTO_SYNC2]):
                    if len(buffer) >= 3:
                        length = buffer[2]
                        if len(buffer) >= 3 + length + 2:
                            frame_data = buffer[:3 + length + 2]
                            frame = RpiProtoFrame.decode(frame_data)
                            print(f"  ← 接收: CMD=0x{frame.cmd:02X}, SEQ={frame.seq}, LEN={len(frame.payload)}")
                            return frame
        except Exception as e:
            print(f"  ✗ 接收失败: {e}")
            return None
    
    def get_next_seq(self) -> int:
        """获取下一个序号"""
        seq = self.seq_counter
        self.seq_counter = (self.seq_counter + 1) % 256
        return seq
    
    # ==================== 测试命令 ====================
    
    def test_ping(self):
        """测试 PING 命令"""
        print("\n[测试 1] PING 命令")
        frame = RpiProtoFrame(CMD_SYS_PING, self.get_next_seq())
        self.send_frame(frame)
        
        resp = self.recv_frame()
        if resp and resp.cmd == ACK_PING:
            print("  ✓ PING 通过")
            return True
        else:
            print("  ✗ PING 失败")
            return False
    
    def test_reset_pose(self):
        """测试重置位姿"""
        print("\n[测试 2] 重置位姿 (1.0, 0.5, 0°)")
        
        payload = struct.pack('<fff', 1.0, 0.5, 0.0)
        frame = RpiProtoFrame(CMD_SYS_RESET_POSE, self.get_next_seq(), payload)
        self.send_frame(frame)
        
        resp = self.recv_frame()
        if resp and (resp.cmd & 0x80):
            print("  ✓ 位姿重置通过")
            return True
        else:
            print("  ✗ 位姿重置失败")
            return False
    
    def test_cruise_to(self):
        """测试巡航到目标点"""
        print("\n[测试 3] 巡航到目标点 (2.0, 1.5, 0°, v_max=0.5)")
        
        payload = struct.pack('<ffff', 2.0, 1.5, 0.0, 0.5)
        frame = RpiProtoFrame(CMD_MOV_CRUISE_TO, self.get_next_seq(), payload)
        self.send_frame(frame)
        
        resp = self.recv_frame()
        if resp and (resp.cmd & 0x80):
            print("  ✓ 巡航命令通过")
            return True
        else:
            print("  ✗ 巡航命令失败")
            return False
    
    def test_vel_control(self):
        """测试速度控制"""
        print("\n[测试 4] 速度控制 (vx=0.3, vy=0.1, omega=0.2)")
        
        payload = struct.pack('<fff', 0.3, 0.1, 0.2)
        frame = RpiProtoFrame(CMD_MOV_VEL, self.get_next_seq(), payload)
        self.send_frame(frame)
        
        resp = self.recv_frame()
        if resp and (resp.cmd & 0x80):
            print("  ✓ 速度控制通过")
            return True
        else:
            print("  ✗ 速度控制失败")
            return False
    
    def test_arm_goto(self):
        """测试机械臂转向"""
        print("\n[测试 5] 机械臂转向 (x=0.3, y=0.2, z=0.1, yaw=0°)")
        
        payload = struct.pack('<ffff', 0.3, 0.2, 0.1, 0.0)
        frame = RpiProtoFrame(CMD_ARM_GOTO, self.get_next_seq(), payload)
        self.send_frame(frame)
        
        resp = self.recv_frame()
        if resp and (resp.cmd & 0x80):
            print("  ✓ 机械臂转向通过")
            return True
        else:
            print("  ✗ 机械臂转向失败")
            return False
    
    def test_estop(self):
        """测试紧急停止"""
        print("\n[测试 6] 紧急停止")
        
        frame = RpiProtoFrame(CMD_MOV_ESTOP, self.get_next_seq())
        self.send_frame(frame)
        
        resp = self.recv_frame()
        if resp and (resp.cmd & 0x80):
            print("  ✓ 紧急停止通过")
            return True
        else:
            print("  ✗ 紧急停止失败")
            return False
    
    def run_full_test(self):
        """运行完整测试"""
        print("\n" + "="*60)
        print("    树莓派通讯协议 - 完整测试")
        print("="*60)
        
        if not self.connect():
            return False
        
        try:
            time.sleep(1)  # 等待 STM32 启动
            
            results = []
            results.append(("PING", self.test_ping()))
            time.sleep(0.2)
            
            results.append(("RESET_POSE", self.test_reset_pose()))
            time.sleep(0.2)
            
            results.append(("CRUISE_TO", self.test_cruise_to()))
            time.sleep(0.2)
            
            results.append(("VEL_CONTROL", self.test_vel_control()))
            time.sleep(0.2)
            
            results.append(("ARM_GOTO", self.test_arm_goto()))
            time.sleep(0.2)
            
            results.append(("ESTOP", self.test_estop()))
            
            # 打印总结
            print("\n" + "="*60)
            print("    测试总结")
            print("="*60)
            
            passed = sum(1 for _, result in results if result)
            total = len(results)
            
            for name, result in results:
                status = "✓" if result else "✗"
                print(f"{status} {name}")
            
            print(f"\n通过: {passed}/{total}")
            
            if passed == total:
                print("\n✓ 所有测试通过！树莓派通讯协议正常工作")
                return True
            else:
                print(f"\n⚠ 有 {total-passed} 个测试失败")
                return False
        
        finally:
            self.disconnect()

# ==================== 主函数 ====================

def main():
    if len(sys.argv) < 2:
        # 自动检测 COM 口
        import serial.tools.list_ports
        
        ports = serial.tools.list_ports.comports()
        usb_ports = [
            p.device for p in ports
            if 'USB 串行设备' in (p.description or '')
        ]
        if not usb_ports:
            usb_ports = [
                p.device for p in ports
                if ('USB' in (p.description or ''))
                and ('蓝牙' not in (p.description or ''))
            ]
        if not usb_ports:
            usb_ports = [
                p.device for p in ports
                if 'STM32' in (p.description or '')
            ]
        
        if not usb_ports:
            print("❌ 未找到 USB 虚拟串口，请手动指定：")
            print(f"   python {sys.argv[0]} COM15")
            sys.exit(1)
        
        port = usb_ports[0]
        print(f"✓ 自动检测到 USB 串口: {port}")
    else:
        port = sys.argv[1]
    
    client = RpiProtoClient(port)
    success = client.run_full_test()
    
    sys.exit(0 if success else 1)

if __name__ == '__main__':
    main()
