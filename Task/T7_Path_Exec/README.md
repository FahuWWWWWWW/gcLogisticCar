# T7_Path_Exec — 路径追踪与点到点运动控制

## 概述

T7 任务实现**里程计闭环路径追踪**（S4/S5 级），接收目标位姿 → 位置控制器解算速度 → 直接下发 `Chassis_SetVelocity`。

与 T4 的关系：T4 负责上电使能 + 底层 IK，T7 独占位置闭环控制。

## 坐标与单位

所有物理量已统一，**无需任何额外换算**：

| 量 | 单位 | 说明 |
|----|------|------|
| `x_m`, `y_m` | 米 (m) | 世界坐标系位置 |
| `theta_rad` | 弧度 (rad) | 世界坐标系航向，范围 ±PI |
| `vx` | 米/秒 (m/s) | 控制输出前向速度 |
| `wz` | 弧度/秒 (rad/s) | 控制输出角速度 |

## API

### `T7_SetTargetPose(float x, float y, float theta, uint8_t seq)`

下发目标位姿。Pi/T5 通过此接口设置航点。

- `x, y` — 目标位置 (米)
- `theta` — 目标航向 (弧度)
- `seq` — 航点序号，用于进度确认

### `T7_ClearTarget(void)`

清除当前目标并停车。

## 控制律

纯追踪（Pure Pursuit）：
1. 计算世界系误差 `dx = target_x - x`, `dy = target_y - y`
2. 计算距离 `rho` 和视线角 `theta_app = atan2(dy, dx)`
3. 接近目标时 blend 到 `target_theta`
4. 若背向目标：原地旋转；否则：前进 + 角速度修正
5. 到达判据：`rho < pos_tolerance` 且 `|theta_err| < angle_tolerance`

## 编译开关

| CMake 选项 | 宏定义 | 作用 |
|-----------|--------|------|
| `GC_PATH_FOLLOW_TEST` | `T7_PATH_FOLLOW_TEST_ON_BOOT` | T4 跳过标定使能后交由 T7 控制 |

构建命令：
```powershell
.\workflow\scripts\build.ps1 -Clean -PathFollowTest
```

## 文件清单

| 文件 | 用途 |
|------|------|
| `T7_Path_Exec.c/h` | 任务入口 + 对外 API |
| `position_controller.c/h` | 纯追踪位置控制器 |
| `path_follow_test.c/h` | 测试框架（HIL 验证用） |
| `motion_primitives.h` | 运动原语文档（S1~S5 策略对比） |
