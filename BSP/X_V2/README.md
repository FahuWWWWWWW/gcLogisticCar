# X_V2 步进电机驱动协议库

## 概述

本目录包含 **张大头 X_V2 协议**的完整实现，用于控制 X42S/Y42 闭环步进电机驱动器。

- **X_V2.c/X_V2.h**：完整的官方协议实现（2696行，包含所有功能）
- **emm_v5.c/emm_v5.h**：旧版简化实现（已废弃，建议迁移到 X_V2）

---

## 为什么选择 X_V2？

### X_V2 的优势
1. **功能完整**：包含所有 X42S/Y42 协议功能
   - 力矩模式（限速/限流）
   - 速度模式（限流）
   - 位置模式（直通限速、梯形曲线、限流版本）
   - 回零参数修改（碰撞回零返回角度等）
   - PID 参数读写
   - 多电机命令（MMCL）批量发送

2. **多机同步**：支持 MMCL 批量命令，适合 4 轮底盘同步控制
3. **参数标准**：与官方协议文档完全一致
4. **维护性好**：官方持续更新，社区支持完善

### emm_v5 的问题
- 功能缺失：缺少梯形曲线位置控制、回零参数修改、PID 调参等
- 参数不一致：`Emm_V5_Vel_Control` 参数顺序与 X_V2 不同
- 枚举错误：使用了未定义的枚举值（S_VER, S_RL 等）

---

## 快速开始

### 1. 包含头文件

```c
#include "X_V2.h"
```

### 2. 基本使用示例

#### 速度控制（与 emm_v5 兼容）

```c
// X_V2 版本（推荐）
X_V2_Vel_Control(
    0x01,    // 电机地址
    0,       // 方向：0=CW, 1=CCW
    1000,    // 加速度 (RPM/s)
    100.0f,  // 速度 (RPM)
    false    // 多机同步标志
);

// 旧 emm_v5 版本（参数顺序不同，不推荐）
// Emm_V5_Vel_Control(0x01, 0, 1000, 8, false);  // 参数顺序：addr, dir, vel, acc, snF
```

#### 梯形曲线位置控制（X_V2 独有）

```c
X_V2_Traj_Pos_Control(
    0x01,    // 电机地址
    0,       // 方向：0=CW, 1=CCW
    2000,    // 加速度 (RPM/s)
    2000,    // 减速度 (RPM/s)
    200.0f,  // 最大速度 (RPM)
    360.0f,  // 位置角度 (度)
    1,       // 绝对位置模式
    false    // 多机同步标志
);
```

#### 多机同步运动（4 轮底盘）

```c
// 方法 1：使用多机同步标志
X_V2_Vel_Control(0x01, 0, 1000, 100.0f, true);  // 电机1，设置同步标志
X_V2_Vel_Control(0x02, 0, 1000, 100.0f, true);  // 电机2，设置同步标志
X_V2_Vel_Control(0x03, 0, 1000, 100.0f, true);  // 电机3，设置同步标志
X_V2_Vel_Control(0x04, 0, 1000, 100.0f, true);  // 电机4，设置同步标志
X_V2_Synchronous_motion(0x00);                   // 触发所有电机同步启动

// 方法 2：使用 MMCL 批量命令（更高效）
X_V2_MMCL_Vel_Control(0x01, 0, 1000, 100.0f, false);
X_V2_MMCL_Vel_Control(0x02, 0, 1000, 100.0f, false);
X_V2_MMCL_Vel_Control(0x03, 0, 1000, 100.0f, false);
X_V2_MMCL_Vel_Control(0x04, 0, 1000, 100.0f, false);
X_V2_Multi_Motor_Cmd(0x00);  // 一次性发送所有命令
```

---

## 迁移指南（emm_v5 → X_V2）

### 函数名映射表

| emm_v5 函数                      | X_V2 函数                        | 备注                     |
| -------------------------------- | -------------------------------- | ------------------------ |
| `Emm_V5_Vel_Control`             | `X_V2_Vel_Control`               | **参数顺序不同，需修改** |
| `Emm_V5_Pos_Control`             | `X_V2_Traj_Pos_Control`          | **参数类型不同，需修改** |
| `Emm_V5_En_Control`              | `X_V2_En_Control`                | 完全兼容                 |
| `Emm_V5_Stop_Now`                | `X_V2_Stop_Now`                  | 完全兼容                 |
| `Emm_V5_Synchronous_motion`      | `X_V2_Synchronous_motion`        | 参数不同（X_V2 需要地址）|
| `Emm_V5_Read_Sys_Params`         | `X_V2_Read_Sys_Params`           | 完全兼容                 |
| `Emm_V5_Reset_CurPos_To_Zero`    | `X_V2_Reset_CurPos_To_Zero`      | 完全兼容                 |

### 关键差异

#### 1. 速度控制参数顺序

```c
// emm_v5（旧）
Emm_V5_Vel_Control(addr, dir, vel, acc, snF);
//                              ↑    ↑
//                            速度  加速度

// X_V2（新）
X_V2_Vel_Control(addr, dir, acc, vel, snF);
//                          ↑    ↑
//                        加速度 速度
```

#### 2. 位置控制参数类型

```c
// emm_v5（旧）- 使用脉冲数
Emm_V5_Pos_Control(addr, dir, vel, acc, clk, raF, snF);
//                                      ↑
//                                   脉冲数 (uint32_t)

// X_V2（新）- 使用角度 + 梯形曲线
X_V2_Traj_Pos_Control(addr, dir, acc, dec, vel, pos, raf, snF);
//                                   ↑    ↑    ↑    ↑
//                                 加速度 减速度 速度 角度(float)
```

---

## 项目集成说明

### 依赖关系

```
X_V2.c
  └── can_SendCmd()  ← 由 bsp_can.c 提供
```

### 编译配置

确保 CMakeLists.txt 中包含：

```cmake
target_sources(stm32cubemx INTERFACE
    ${CMAKE_SOURCE_DIR}/BSP/emm_v5/X_V2.c
)
```

---

## 常用 API 速查

### 运动控制
- `X_V2_Vel_Control()` - 速度模式
- `X_V2_Traj_Pos_Control()` - 梯形曲线位置模式
- `X_V2_Bypass_Pos_LV_Control()` - 直通限速位置模式
- `X_V2_Stop_Now()` - 立即停止

### 系统管理
- `X_V2_En_Control()` - 使能/失能电机
- `X_V2_Reset_CurPos_To_Zero()` - 位置清零
- `X_V2_Read_Sys_Params()` - 读取系统参数

### 回零功能
- `X_V2_Origin_Trigger_Return()` - 触发回零
- `X_V2_Origin_Modify_Params()` - 修改回零参数

---

## 技术支持

- 官方淘宝店：https://zhangdatou.taobao.com
- CSDN 博客：https://blog.csdn.net/zhangdatou666
- QQ 交流群：262438510

---

**最后更新**：2025-01-XX · GC_2027_C 项目适配
