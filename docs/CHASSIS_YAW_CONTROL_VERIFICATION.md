# 底盘姿态控制自动化验证流程

## 目录

1. [功能概述](#功能概述)
2. [验证流程](#验证流程)
3. [使用方法](#使用方法)
4. [验证标准](#验证标准)
5. [调试指南](#调试指南)
6. [故障排查](#故障排查)

---

## 功能概述

### 实现内容

- **功能**: 车体以 500 RPM 向前移动，PID 控制器保持航向角在 0° 附近
- **控制频率**: 100 Hz
- **PID 参数**: Kp=8.0, Ki=0.1, Kd=0.5
- **输出限幅**: ±300 RPM
- **数据来源**: HWT101CT 陀螺仪（连续航向角）

### 文件清单

```
Task/T4_Chassis_Ctrl/
├── T4_Chassis_Ctrl.c          # 主任务（姿态控制逻辑）
├── T4_Chassis_Ctrl.h          # 接口定义
├── pid_controller.c           # PID 控制器实现
└── pid_controller.h           # PID 控制器接口

workflow/
├── profiles/
│   ├── chassis-yaw-control.json              # 验证档案
│   └── chassis-yaw-control-README.md         # 详细说明
└── scripts/
    ├── chassis-yaw-control-verify.ps1        # 完整验证脚本
    └── quick-yaw-test.ps1                    # 快速测试脚本
```

---

## 验证流程

### 流程图

```
┌─────────────┐
│  编译固件   │
└──────┬──────┘
       │
       ▼
┌─────────────┐
│  烧录固件   │
└──────┬──────┘
       │
       ▼
┌─────────────┐
│ 等待 3 秒   │ ← IMU 初始化 + 软件零点
└──────┬──────┘
       │
       ▼
┌─────────────┐
│ 采集 RTT    │ ← 15 秒，与主机测试并行
│ (15 秒)     │
└──────┬──────┘
       │
       ▼
┌─────────────┐
│ 分析日志    │ ← PowerShell 脚本
└──────┬──────┘
       │
       ▼
┌─────────────┐
│ 生成报告    │ ← PASS / FAIL + 建议
└─────────────┘
```

### 验证项

1. **启动序列** (必须)
   - [T4] Chassis idle
   - [T4] Waiting for IMU ready
   - [T4] IMU ready
   - [T4] Yaw control started

2. **数据采集** (必须)
   - 至少 3 个姿态数据点
   - 格式: `[T4] yaw=X.XX target=X.XX err=X.XX wz=X.X`

3. **误差分析** (评估)
   - 初始/最终/最大/平均误差
   - 收敛性: 最后 5 点平均 < 5°

4. **PID 输出** (评估)
   - 最大/平均角速度补偿
   - 是否达到限幅 (300 RPM)

5. **异常检测** (必须)
   - 无 HardFault / Bus-Off / assert failed

---

## 使用方法

### 方法 1: 完整自动化验证（推荐）

```powershell
# 进入工程根目录
cd E:\Learning\Competition\GC_Competition\2027_GC_C\gcLogisticCar\gcLogisticCar

# 运行完整验证（编译 + 烧录 + 测试）
.\workflow\scripts\validate.ps1 -Profile chassis-yaw-control

# 如果已编译，跳过编译步骤
.\workflow\scripts\validate.ps1 -Profile chassis-yaw-control -SkipBuild

# 指定 COM 口（如果需要）
.\workflow\scripts\validate.ps1 -Profile chassis-yaw-control -ComPort COM15
```

**输出**: `Logkeeper/verify-chassis-yaw-control-YYYYMMDD-HHMMSS.txt`

### 方法 2: 快速实车测试

适用于实车调试，实时显示数据：

```powershell
# 运行 10 秒快速测试
.\workflow\scripts\quick-yaw-test.ps1

# 自定义持续时间
.\workflow\scripts\quick-yaw-test.ps1 -Duration 20

# 指定输出文件
.\workflow\scripts\quick-yaw-test.ps1 -Duration 15 -Output test.log
```

**特点**:
- 实时显示航向角、误差、PID 输出
- 根据误差大小用颜色标识（绿/黄/红）
- 测试结束后给出快速评估

### 方法 3: 手动分析日志

如果已有 RTT 日志：

```powershell
.\workflow\scripts\chassis-yaw-control-verify.ps1 -RttLog Logkeeper/rtt-xxx.log
```

---

## 验证标准

### ✓ PASS 条件

| 检查项 | 标准 |
|--------|------|
| 启动序列 | 4 个关键日志全部出现 |
| 数据采集 | ≥ 3 个姿态数据点 |
| 异常检测 | 无 HardFault/Bus-Off/assert |

### ⚠ 警告（不影响 PASS）

| 现象 | 阈值 | 建议 |
|------|------|------|
| 误差未收敛 | 最后 5 点平均 ≥ 5° | 增加 Kp 或 Ki |
| PID 输出大 | 最大值 ≥ 250 RPM | 降低 Kp 或增加 Kd |
| 平均误差大 | ≥ 3° | 检查 IMU 零点 |

### ✗ FAIL 条件

- 启动序列不完整
- 未找到姿态数据
- 数据点 < 3
- 发现异常日志

---

## 调试指南

### PID 参数调整

**位置**: `Task/T4_Chassis_Ctrl/T4_Chassis_Ctrl.c`

```c
/* PID参数（需根据实际调试） */
#define YAW_PID_KP 8.0f             /* 比例系数 */
#define YAW_PID_KI 0.1f             /* 积分系数 */
#define YAW_PID_KD 0.5f             /* 微分系数 */
#define YAW_PID_INTEGRAL_MAX 100.0f /* 积分限幅 */
#define YAW_PID_OUTPUT_MAX 300.0f   /* 输出限幅（角速度RPM） */
```

### 调参策略

#### 问题 1: 响应慢，误差不收敛

**现象**: 
- 最后 5 点平均误差 > 5°
- 误差变化缓慢

**原因**: Kp 太小

**调整**:
```c
#define YAW_PID_KP 12.0f  // 增加 50%
```

**验证**: 重新编译并运行快速测试

#### 问题 2: 振荡，误差在正负之间快速切换

**现象**:
- 误差符号频繁变化
- PID 输出也频繁变化

**原因**: Kp 太大，Kd 不足

**调整**:
```c
#define YAW_PID_KP 6.0f   // 降低 25%
#define YAW_PID_KD 1.0f   // 增加 100%
```

#### 问题 3: 有稳态误差，无法归零

**现象**:
- 误差收敛到某个非零值（如 2°）
- 长时间不变

**原因**: Ki 太小

**调整**:
```c
#define YAW_PID_KI 0.2f   // 增加 100%
```

#### 问题 4: PID 输出达到限幅

**现象**:
- 最大 wz = 300 RPM（或接近）
- 误差仍然较大

**原因**: 限幅太小或 Kp 太大

**调整**:
```c
#define YAW_PID_OUTPUT_MAX 500.0f  // 增加限幅
// 或
#define YAW_PID_KP 6.0f            // 降低 Kp
```

### 调参流程

1. **先调 Kp**
   - 从小到大逐步增加
   - 观察响应速度和振荡
   - 找到临界点（开始振荡）
   - 取临界值的 60-80%

2. **再调 Kd**
   - 如果有振荡，增加 Kd
   - 从 0.5 开始，逐步增加到 1.0-2.0
   - 直到振荡消失

3. **最后调 Ki**
   - 如果有稳态误差，增加 Ki
   - 从 0.1 开始，逐步增加
   - 注意防止积分饱和

4. **验证稳定性**
   - 运行 30 秒以上
   - 观察长期稳定性
   - 检查是否有累积偏差

---

## 故障排查

### 问题 1: 未找到姿态数据

**现象**: 验证脚本报告"未找到姿态控制数据"

**排查步骤**:

1. 检查 RTT 连接
   ```powershell
   # 手动采集 RTT
   .\workflow\scripts\rtt-capture.ps1 -Duration 10
   # 查看日志内容
   Get-Content Logkeeper/rtt-*.log -Tail 50
   ```

2. 检查 IMU 是否就绪
   - 日志中应有 `[T4] IMU ready`
   - 如果卡在 `Waiting for IMU ready`，检查 IMU 连接

3. 检查任务是否启动
   - 日志中应有 `[T4] Yaw control started`
   - 如果没有，检查代码逻辑

### 问题 2: 编译失败

**现象**: `validate.ps1` 在编译阶段失败

**排查步骤**:

1. 手动编译
   ```powershell
   cmake --preset Debug
   cmake --build build/Debug
   ```

2. 检查错误信息
   - 缺少头文件: 检查 CMakeLists.txt
   - 链接错误: 检查函数定义

3. 清理重建
   ```powershell
   Remove-Item -Recurse -Force build/Debug
   cmake --preset Debug
   cmake --build build/Debug
   ```

### 问题 3: 烧录失败

**现象**: `validate.ps1` 在烧录阶段失败

**排查步骤**:

1. 检查探针连接
   ```powershell
   # J-Link
   JLink.exe -Device STM32F407VE -If SWD -Speed 4000
   ```

2. 手动烧录
   ```powershell
   .\workflow\scripts\flash.ps1
   ```

3. 尝试其他探针
   ```powershell
   .\workflow\scripts\validate.ps1 -Profile chassis-yaw-control -Probe STLink
   ```

### 问题 4: 车体不动或乱动

**现象**: 烧录成功，但车体行为异常

**排查步骤**:

1. 检查电机连接
   - CAN 总线是否正常
   - 电机 ID 是否正确 (1-4)

2. 检查 CAN 通信
   ```powershell
   .\workflow\scripts\validate.ps1 -Profile can-smoke
   ```

3. 检查 IMU 数据
   ```powershell
   .\workflow\scripts\validate.ps1 -Profile imu-smoke
   ```

4. 架空测试
   - 将车体架空
   - 观察电机是否转动
   - 检查转向是否正确

---

## 实车测试流程

### 阶段 1: 静态验证（架空）

**目的**: 验证代码逻辑，不涉及实际移动

**步骤**:

1. 将车体架空（轮子离地）
2. 运行完整验证
   ```powershell
   .\workflow\scripts\validate.ps1 -Profile chassis-yaw-control
   ```
3. 观察 RTT 日志
   - 启动序列是否完整
   - 误差是否收敛
   - PID 输出是否合理
4. 目视检查电机
   - 是否转动
   - 转向是否正确
   - 速度是否合理

**通过标准**: 验证脚本显示 PASS，电机转动正常

### 阶段 2: 低速测试（落地）

**目的**: 验证实际移动效果，降低风险

**步骤**:

1. 修改目标速度为 200 RPM
   ```c
   // Task/T4_Chassis_Ctrl/T4_Chassis_Ctrl.c
   Chassis_StartForwardWithYawControl(200.0f, 0.0f);
   ```
2. 重新编译烧录
3. 在平坦地面放置车体
4. 标记起始位置和方向
5. 运行快速测试
   ```powershell
   .\workflow\scripts\quick-yaw-test.ps1 -Duration 10
   ```
6. 观察车体
   - 是否直线前进
   - 航向是否稳定
   - 有无明显偏航

**通过标准**: 10 秒内偏航 < 10°

### 阶段 3: 目标速度测试

**目的**: 验证 500 RPM 目标速度下的性能

**步骤**:

1. 恢复目标速度为 500 RPM
2. 重新编译烧录
3. 运行完整验证
   ```powershell
   .\workflow\scripts\validate.ps1 -Profile chassis-yaw-control
   ```
4. 观察 15 秒内的表现

**通过标准**: 验证脚本显示 PASS，平均误差 < 3°

### 阶段 4: 长时间稳定性测试

**目的**: 验证长时间运行的稳定性

**步骤**:

1. 运行 30 秒测试
   ```powershell
   .\workflow\scripts\quick-yaw-test.ps1 -Duration 30
   ```
2. 观察误差趋势
   - 是否持续收敛
   - 有无累积偏差
   - PID 输出是否稳定

**通过标准**: 30 秒内无异常，误差保持在 ±5° 以内

---

## QA 归档

验证通过后，必须按照 `Task/QA_WORKFLOW.md` 归档：

1. 复制模板
   ```powershell
   Copy-Item Task/QA/issue-report-template.md Task/T4_Chassis_Ctrl/QA/20260530-yaw-control-verify.md
   ```

2. 填写内容
   - 验证日期和人员
   - 验证结果（PASS/FAIL）
   - PID 参数
   - 测试现象
   - 遇到的问题和解决方法

3. 更新索引
   - 编辑 `Task/T4_Chassis_Ctrl/QA/README.md`
   - 添加本次验证记录

---

## 相关文档

- [项目规则](../../.augment/rules/2027_GC_C.md)
- [Workflow 总览](../README.md)
- [QA 流程](../../Task/QA_WORKFLOW.md)
- [T4 任务说明](../../Task/T4_Chassis_Ctrl/README.md)
