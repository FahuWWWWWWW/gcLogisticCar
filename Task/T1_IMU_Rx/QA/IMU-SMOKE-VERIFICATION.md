# T1_IMU_Rx — imu-smoke 验收记录

## 用途

**imu-smoke**：仅确认 USART2 链路有数据（`valid=1`、`rxB>0`），不要求转动。

**imu-rotate-verify**：确认航向角随物理旋转变化（约 90°）。

## 命令

```powershell
.\workflow\scripts\validate.ps1 -Profile imu-smoke -Probe JLink
.\workflow\scripts\imu-rotate-verify.ps1
```

## imu-smoke RTT 门禁

- 必须：`[T1] IMU ok USART2 115200`、`valid=1`、`rxB=1`
- 禁止：`IMU init FAILED`、`HardFault`
