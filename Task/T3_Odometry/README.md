# T3_Odometry

100Hz 里程计任务，**直接读 `BSP_IMU_GetPose()`**（不依赖 IMU 队列）。

## 数据流

```text
BSP 双缓冲 (yaw_deg / yaw_deg_cont / gyro_z)
    → ChassisOdom_UpdateImu (航向)
    → ChassisOdom_UpdateWheels (FK，轮速来自 T2 待接)
    → OdomState_Update (mutex 快照，供 T4/T7)
```

## 几何参数

在 `T3_Odometry.c` 中宏 `ODOM_L_HALF_M` / `ODOM_W_HALF_M` / `ODOM_WHEEL_R_M`，标定后修改。

## API

- `OdomState_Get()` — 读当前位姿快照
- `BSP_IMU_*` — 见 `Task/T1_IMU_Rx/BSP_IMU_API.md`
