# Task 模块目录（CubeMX 安全区）

> 团队开发全流程：[`TEAM_DEVELOPMENT_GUIDE.md`](../TEAM_DEVELOPMENT_GUIDE.md)

业务代码与 `Core/Src/freertos.c` 中 CubeMX 生成骨架分离；**每个任务目录结构一致**。

## 统一目录规范

```
Task/T{N}_{Name}/
├── T{N}_{Name}.h      # 对外 API：T{N}_{Name}_Task()
├── T{N}_{Name}.c      # 任务实现
├── README.md          # 职责说明
└── QA/                # 联调问题库（T5 见 T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md）
```

| 约定项 | 规则 |
|--------|------|
| 文件夹名 | 与 CubeMX 任务名一致，如 `T5_Comm` |
| 主源文件 | `T5_Comm.c` / `T5_Comm.h`（与文件夹同名） |
| 入口函数 | `void T5_Comm_Task(void *argument);` |
| 平台初始化 | 仅必要时提供 `T5_Comm_PlatformInit()`（当前仅 T5） |

## 任务一览（Plan §4.6）

| 目录 | CubeMX 任务 | 职责 |
|------|-------------|------|
| `T9_Watchdog` | T9_Watchdog | 看门狗 |
| `T1_IMU_Rx` | T1_IMU_Rx | IMU 接收 |
| `T2_Encoder_Rx` | T2_Encoder_Rx | 编码器/CAN |
| `T3_Odometry` | T3_Odometry | 里程计 |
| `T4_Chassis_Ctrl` | T4_Chassis_Ctrl | 底盘控制 |
| `T5_Comm` | T5_Comm | USB-CDC + 树莓派协议 |
| `T6_Arm_Ctrl` | T6_Arm_Ctrl | 机械臂 |
| `T7_Path_Exec` | T7_Path_Exec | 路径执行 |
| `T8_Display` | T8_Display | 显示 |
| `T10_GM65_Scan` | T10_GM65_Scan | GM65 二维码扫描 |

## T5_Comm 附加模块

```
T5_Comm/
├── T5_Comm.c / T5_Comm.h
├── usb_cdc_interface.c / .h
├── comm_led.c / .h
├── pi_protocol/
└── QA/                   # 通讯类问题库
```

子任务命名：`T5_Comm_USB_TxTask` / `T5_Comm_USB_RxTask`。

## CubeMX 重生成后

1. `freertos.c` 的 `USER CODE` 中保持 `T5_Comm_Task(argument);` 等一行转发
2. `USER CODE RTOS_QUEUES` 保留 `T5_Comm_PlatformInit();`
3. 新 `.c` 文件加入根目录 `CMakeLists.txt` 的 `GC_TASK_MODULES` / `GC_TASK_EXTRA_SOURCES`

## freertos.c 包含方式

```c
#include "tasks_port.h"
```

`tasks_port.h` 汇总各任务的 `T*_*.h`（CMake 已将各 `Task/T*` 目录加入 include 路径）。

---

## 验证通过后的 QA 归档（必遵）

自动化或手动联调 **PASS** 后，若过程中排查过故障，必须把报告写入 **对应任务的 `QA/` 目录**。

| 文档 | 内容 |
|------|------|
| **[QA_WORKFLOW.md](QA_WORKFLOW.md)** | 何时写、写哪里、标准动作 |
| **[QA/issue-report-template.md](QA/issue-report-template.md)** | 单篇问题报告模板 |
| `Task/T{N}_*/QA/README.md` | 各任务问题索引 |

示例：`Task/T5_Comm/QA/20260526-usb-host-session-blocks-cdc-send.md`
