# T4 底盘控制 API 说明

本文档介绍 `Task/T4_Chassis_Ctrl` 对外可用的 C API、坐标/单位约定及调用示例。底层 CAN 命令见 `BSP/README.md`（Emm F6 `0xF6`）。

## 坐标与单位

| 符号 | 含义 | 单位（本工程） |
|------|------|----------------|
| `vx` | 车体前进（车头 `x_b`） | RPM（命令量，非 m/s） |
| `vy` | 车体左移（`y_b` 正左） | RPM |
| `wz` | 绕 `z_b` 逆时针为正 | RPM |
| `dir` | Emm 速度方向字节 | `0=CW`，`1=CCW`（电机轴端看） |

麦轮 IK 与 `Plan/docs/00-chassis-odometry/01-kinematics-and-odometry.md` 式 (1.1) 一致；**不要**在 IK 里对 FL/RR 取反，横移/前进极性用 `CHASSIS_MOTOR_DIR_INVERT_*` 配置。

---

## 1. `chassis_drive.h` — 四轮驱动与 IK

### 常量

```c
CHASSIS_MOTOR_FL  // 0x01
CHASSIS_MOTOR_FR  // 0x02
CHASSIS_MOTOR_RL  // 0x03
CHASSIS_MOTOR_RR  // 0x04
CHASSIS_DEFAULT_ACC  // 50，Emm 加速度档
```

### `Chassis_SetEnableAll`

使能或失能四轮（逐台 F3，每台间隔约 40 ms）。

```c
#include "chassis_drive.h"

void my_chassis_start(void)
{
  Chassis_SetEnableAll(true);
  osDelay(300);  /* 等待驱动器就绪 */
}
```

### `Chassis_SetVelocity` — 最常用

将车体速度 `(vx, vy, wz)` 经 IK 转为四轮 F6，再 `Synchronous_motion(0x00)` 同步执行。

```c
/* 前进 28 RPM，无侧移、无自转 */
Chassis_SetVelocity(28.0f, 0.0f, 0.0f);

/* 左平移 */
Chassis_SetVelocity(0.0f, 20.0f, 0.0f);

/* 原地逆时针 */
Chassis_SetVelocity(0.0f, 0.0f, 30.0f);

/* 停止（速度清零，不自动失能） */
Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
```

**与航向 PID 组合（在周期任务中）：**

```c
float vx_cmd = 28.0f;
float wz_pid = /* 由 PID 根据 yaw 误差算出 */;
Chassis_SetVelocity(vx_cmd, 0.0f, wz_pid);
```

开启 `GC_CHASSIS_IK_RTT_LOG=1` 时，RTT Terminal 7 约每 100 ms 打印一轮 `rpm` 与 `dir`。

### `Chassis_DriveSyncSameRpm`

四轮相同转速、同一 `dir`（经 per-motor invert 后下发）。适合冒烟、方向核对。

```c
Chassis_SetEnableAll(true);
osDelay(300);
Chassis_DriveSyncSameRpm(30, 0);  /* 30 RPM，dir=0(CW) */
osDelay(2000);
Chassis_DriveSyncSameRpm(0, 0);   /* 减速停 */
```

### `Chassis_DriveOne` / `Chassis_StopOne`

单轮立即执行（`snF=0`），不广播同步。

```c
/* 仅 FL：CCW 25 RPM */
Chassis_DriveOne(CHASSIS_MOTOR_FL, 1, 25, CHASSIS_DEFAULT_ACC);
osDelay(1000);
Chassis_StopOne(CHASSIS_MOTOR_FL);
```

### `Chassis_EStop`

四轮停转并失能。

```c
Chassis_EStop();  /* Vel=0 + Stop_Now + SetEnableAll(false) */
```

### `Chassis_GetMotorIds` / `Chassis_AbsRpm`

```c
const uint8_t *ids = Chassis_GetMotorIds();  /* FL,FR,RL,RR */
uint16_t rpm = Chassis_AbsRpm(-22.7f);      /* → 23 */
```

### 编译期极性（CMake `-D` 或 `chassis_drive.h`）

```cmake
-DCHASSIS_MOTOR_DIR_INVERT_FR=1
-DCHASSIS_MOTOR_DIR_INVERT_RR=1
```

现场现象：四轮同发 `dir=0` 时 1/3 与 2/4 转向相反 → 仅 invert FR、RR。

---

## 2. `T4_Chassis_Ctrl.h` — 航向闭环直行

在 **100 Hz** 循环外只需启动/停止；循环内由 T4 任务或自建任务调用 `Chassis_SetVelocity`。

### `Chassis_StartForwardWithYawControl`

使能底盘、初始化航向 PID，目标航向 `target_yaw`（度，会归一化到 ±180°）。

```c
#include "T4_Chassis_Ctrl.h"

/* 以 28 RPM 前进，保持 0° */
Chassis_StartForwardWithYawControl(28.0f, 0.0f);
```

上电自动直行：CMake `-DGC_CHASSIS_YAW_CONTROL=ON`，可选 `-DT4_CHASSIS_YAW_FORWARD_RPM=28`。

### `Chassis_StopYawControl` / `Chassis_IsYawControlActive`

```c
if (Chassis_IsYawControlActive())
{
  Chassis_StopYawControl();
}
```

### 在其它任务中复用 PID 模式（示例骨架）

```c
static void my_drive_task(void *arg)
{
  (void)arg;
  Chassis_StartForwardWithYawControl(25.0f, 90.0f);  /* 沿 90° 方向走 */

  for (;;)
  {
    /* 若未用 T4 内置循环，需自行读 IMU + Chassis_SetVelocity */
    osDelay(10);
  }
}
```

实际 PID 循环见 `T4_Chassis_Ctrl.c` 中 `T4_CHASSIS_YAW_ON_BOOT` 分支。

---

## 3. `chassis_square_path.h` — 小场地方形路径

阻塞式：4 边直行 + 4 次陀螺仪闭环 90° 转弯。参数由 CMake 注入（`GC_CHASSIS_SQUARE_PATH`）。

| 宏（示例） | 含义 |
|------------|------|
| `T4_SQUARE_LEG_RPM` | 直行 28 RPM |
| `T4_SQUARE_TURN_WZ_RPM` | 转弯粗调 44 RPM；末段比例细调 |
| `T4_SQUARE_LEG_MS` | 每边 1700 ms |
| `T4_SQUARE_TURN_MAX_MS` | 每转最长 1700 ms |
| `T4_SQUARE_YAW_TOL_DEG` | 转角到位 2° |
| `T4_SQUARE_PAUSE_MS` | 段间停 120 ms，抑制转弯惯性 |
| `T4_SQUARE_BOOT_DELAY_MS` | 上电延时 2.8 s（T1 零点 + RTT） |

```c
#include "chassis_square_path.h"

/* 调用前：IMU 链路 OK，建议已完成软件零点 */
Chassis_SetEnableAll(true);   /* 若 SquarePath_Run 内已使能可省略 */
Chassis_SquarePath_Run();     /* 跑完约 13.6 s 后返回 */
Chassis_SetVelocity(0, 0, 0);
```

上电自动：`-DGC_CHASSIS_SQUARE_PATH=ON`，Profile `chassis-square-field`。T4 在 `boot delay` 内由 T1 完成 sw-zero，再跑方形。

RTT 关键字：`square path start`、`square legN`、`square turnN`、`settled=1`。

---

## 4. `chassis_bench.h` — 上电台架

台架期间 `g_chassis_bench_done == 0`，T2 延后轮询；结束后置 `1`。

### `Chassis_Bench_RunBoot`

按 CMake 标志执行一种台架（阻塞）。

```c
#include "chassis_bench.h"

osDelay(T4_CHASSIS_BENCH_BOOT_DELAY_MS);  /* workflow 采 RTT 时常用 */
Chassis_Bench_RunBoot();
/* 之后 g_chassis_bench_done == 1 */
```

### 分项 API

```c
Chassis_Bench_RunReadProbe();           /* 四轮读 VBUS/FLAG/VEL/CPOS */
bool ok = Chassis_Bench_RunSequentialDriveTest();  /* 顺序单轮 30RPM */
bool ok = Chassis_Bench_RunSyncDriveTest();        /* 四轮同步 F6+FF */
```

顺序试转结果：`g_chassis_bench_seq_pass`、`g_chassis_bench_seq_peak_rpm`。

---

## 5. `pid_controller.h` — 航向/标量 PID

### 初始化与计算

```c
#include "pid_controller.h"

PID_Controller_t yaw_pid;
PID_Init(&yaw_pid, 4.0f, 0.02f, 0.3f, 40.0f, 80.0f);
PID_SetTarget(&yaw_pid, 0.0f);

float dt = 0.01f;  /* 100 Hz */
float err = target_yaw - current_yaw;  /* 航向请先归一化到 ±180° */
float wz = PID_CalculateError(&yaw_pid, err, dt);

Chassis_SetVelocity(28.0f, 0.0f, wz);
```

`PID_Calculate(pid, current, dt)` 在内部用 `target - current`；环形量（航向）请用 `PID_CalculateError`。

### `PID_Reset`

换目标或模式切换时清除积分。

```c
PID_SetTarget(&yaw_pid, 90.0f);
PID_Reset(&yaw_pid);
```

---

## 6. 任务入口

```c
void T4_Chassis_Ctrl_Task(void *argument);
```

由 `freertos.c` / CubeMX 创建；根据编译宏选择：台架 / 方形路径 / 航向直行 / 空转。

---

## 7. 构建与烧录示例

```powershell
# 小场地方形（当前场地推荐参数）
.\workflow\scripts\build.ps1 -Preset Debug -ChassisSquarePath
.\workflow\scripts\openocd-flash.ps1 -Interface CMSISDAP -AdapterSpeedKhz 1000

# 仅直行 + 航向 PID
.\workflow\scripts\build.ps1 -Preset Debug -ChassisYawControl

# 日常：无 T4 上电动作
cmake --preset Debug -DGC_FOUR_WHEEL=ON -DGC_CHASSIS_SQUARE_PATH=OFF
cmake --build build/Debug
```

---

## 8. 相关文件

| 路径 | 内容 |
|------|------|
| `README.md` | 模块索引、workflow Profile |
| `BSP/ZDT_Lib/ZDT_X42S_通讯命令参考手册.md` | F6 dir、转速范围 |
| `Logkeeper/chassis-ik-dir-fix-20260531.md` | IK/dir 现场问题记录 |
