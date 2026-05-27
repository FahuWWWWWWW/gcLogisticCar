# IMU 陀螺仪自动化标定

## 一键运行

```powershell
cd gcLogisticCar
.\workflow\scripts\imu-gyro-calibrate.ps1
```

或通过 validate：

```powershell
.\workflow\scripts\validate.ps1 -Profile imu-gyro-calibrate
```

## 你需要做的

1. 上电后 **6 秒内保持静止**（固件 boot zero 采 20 帧）
2. 终端出现黄色提示后，**顺时针** 绕竖直轴转约 **90°**（4~8 秒匀速）
3. 脚本自动分析并生成 `BSP/imu_calib_apply.h`
4. **再编译、烧录一次** 标定才写入固件

## 判定逻辑

| 指标 | 含义 |
|------|------|
| 静止 `gz` 均值 | 推荐 `IMU_HOST_GYRO_OFFSET_DPS` |
| 旋转 `Δyaw` | 来自 `yaw_deg_cont`，应约 65°~115° |
| `∫gz dt` | RTT 约 200ms 梯形积分，应接近 `Δyaw` |
| `scale` | `Δyaw / ∫gz`，写入 `IMU_HOST_GYRO_SCALE` |

## 失败时

脚本自动调用 `imu-jlink-diagnose.ps1`，读取 `g_bsp_imu_dbg`：

```powershell
.\workflow\scripts\imu-jlink-diagnose.ps1
```

## 文件

| 路径 | 说明 |
|------|------|
| `BSP/imu_calib_apply.h` | 自动生成（可提交到 git） |
| `BSP/imu_calib_apply.h.example` | 格式示例 |
| `workflow/calib/imu_calib_*.json` | 每次标定 JSON 记录（**已 .gitignore，勿提交**） |
| `Logkeeper/rtt-gyro-calib-*.log` | RTT 原始日志 |
