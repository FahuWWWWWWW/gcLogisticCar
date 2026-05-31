# 底盘姿态控制验证流程

## 概述

验证 T4_Chassis_Ctrl 任务的姿态控制功能：
- 车体以 500 RPM 向前移动
- PID 控制器保持航向角在 0° 附近
- 检查误差收敛性和 PID 输出合理性

## 验证档案

**Profile**: `chassis-yaw-control.json`

### 验证内容

1. **启动序列检查**
   - T4 任务启动
   - 等待 IMU 就绪
   - 姿态控制启动

2. **数据采集**
   - 采集 15 秒 RTT 日志
   - 提取姿态控制数据（yaw, target, error, wz）
   - 至少需要 3 个数据点（每秒打印一次）

3. **误差分析**
   - 初始误差、最终误差、最大误差、平均误差
   - 收敛性判断：最后 5 个点平均误差 < 5°

4. **PID 输出分析**
   - 最大/平均角速度补偿
   - 检查是否达到限幅（300 RPM）

5. **异常检测**
   - HardFault、Bus-Off、assert failed 等

## 使用方法

### 1. 完整验证（推荐）

```powershell
# 编译 + 烧录 + 验证
.\workflow\scripts\validate.ps1 -Profile chassis-yaw-control

# 指定探针
.\workflow\scripts\validate.ps1 -Profile chassis-yaw-control -Probe JLink

# 跳过编译（已编译过）
.\workflow\scripts\validate.ps1 -Profile chassis-yaw-control -SkipBuild
```

### 2. 仅采集 RTT 日志

```powershell
.\workflow\scripts\rtt-capture.ps1 -Duration 15 -Output Logkeeper/chassis-yaw-test.log
```

### 3. 手动分析日志

```powershell
.\workflow\scripts\chassis-yaw-control-verify.ps1 -RttLog Logkeeper/rtt-chassis-yaw-control-YYYYMMDD-HHMMSS.log
```

## 验证标准

### ✓ PASS 条件

- [x] 启动序列完整（4 个关键日志）
- [x] 至少采集到 3 个姿态数据点
- [x] 无 HardFault/Bus-Off 等异常
- [x] 数据点数量 ≥ 3

### ⚠ 警告（不影响 PASS，但需关注）

- 误差未充分收敛（最后 5 点平均 ≥ 5°）
- PID 输出达到限幅（≥ 300 RPM）
- 平均误差较大（≥ 3°）

### ✗ FAIL 条件

- 启动序列不完整
- 未找到姿态控制数据
- 数据点不足（< 3）
- 发现异常日志

## 输出示例

```
=== 底盘姿态控制验证 ===
[INFO] 分析 RTT 日志: Logkeeper/rtt-chassis-yaw-control-20260530-120000.log

[检查 1/5] 启动序列
  ✓ 找到: [T4] Chassis idle
  ✓ 找到: [T4] Waiting for IMU ready
  ✓ 找到: [T4] IMU ready
  ✓ 找到: [T4] Yaw control started

[检查 2/5] 提取姿态控制数据
  ✓ 找到 12 条姿态数据

[检查 3/5] 误差收敛分析
  初始误差: 2.35°
  最终误差: 0.87°
  最大误差: 3.12°
  平均误差: 1.54°
  ✓ 误差已收敛（最后5个点平均 < 5°）

[检查 4/5] PID 输出分析
  最大角速度补偿: 18.7 RPM
  平均角速度补偿: 6.9 RPM
  ✓ PID 输出在合理范围内

[检查 5/5] 异常检测
  ✓ 未发现异常

=== 验证结果 ===
✓ PASS - 姿态控制功能正常
```

## 调试建议

### 误差不收敛

**现象**: 最后 5 个点平均误差 ≥ 5°

**可能原因**:
1. Kp 太小，响应慢
2. Ki 太小，无法消除稳态误差
3. IMU 零点漂移

**调整方向**:
```c
// Task/T4_Chassis_Ctrl/T4_Chassis_Ctrl.c
#define YAW_PID_KP 12.0f  // 增加 Kp（当前 8.0）
#define YAW_PID_KI 0.2f   // 增加 Ki（当前 0.1）
```

### PID 输出过大

**现象**: 最大角速度补偿 ≥ 250 RPM

**可能原因**:
1. Kp 太大，过度响应
2. Kd 太小，无法抑制振荡
3. 初始误差太大

**调整方向**:
```c
#define YAW_PID_KP 6.0f   // 降低 Kp
#define YAW_PID_KD 1.0f   // 增加 Kd（当前 0.5）
```

### 振荡

**现象**: 误差在正负之间快速切换

**可能原因**:
1. Kp 太大
2. Kd 不足
3. 控制频率太低

**调整方向**:
```c
#define YAW_PID_KP 5.0f   // 降低 Kp
#define YAW_PID_KD 1.5f   // 增加 Kd
```

### 平均误差大

**现象**: 平均误差 ≥ 3°

**可能原因**:
1. IMU 零点不准
2. Ki 太小
3. 机械结构不对称

**调整方向**:
1. 重新执行 IMU 零点标定
2. 增加 Ki 消除稳态误差
3. 检查机械安装

## 实车测试注意事项

### 安全措施

1. **架空测试**
   - 首次测试时将车体架空
   - 确认电机转向正确
   - 观察 PID 输出是否合理

2. **低速测试**
   - 先降低目标速度到 200 RPM
   - 确认姿态控制稳定后再提速

3. **紧急停止**
   - 确保 PD11 紧急停止按钮可用
   - 准备随时断电

### 测试步骤

1. **静态验证**（车体架空）
   ```powershell
   .\workflow\scripts\validate.ps1 -Profile chassis-yaw-control
   ```
   - 检查启动序列
   - 观察 RTT 日志中的误差和 PID 输出
   - 确认无异常

2. **动态验证**（车体落地）
   - 在平坦地面放置车体
   - 标记起始位置和方向
   - 运行 10 秒后观察：
     - 车体是否保持直线前进
     - 航向角是否稳定在 0° 附近
     - 是否有明显偏航

3. **长时间测试**
   - 运行 30 秒以上
   - 观察误差是否持续收敛
   - 检查是否有累积偏差

## QA 归档

验证通过后，按照 `Task/QA_WORKFLOW.md` 要求：

1. 复制 `Task/QA/issue-report-template.md`
2. 重命名为 `Task/T4_Chassis_Ctrl/QA/20260530-yaw-control-verify.md`
3. 填写验证结果、参数、现象
4. 更新 `Task/T4_Chassis_Ctrl/QA/README.md` 索引

## 相关文件

- Profile: `workflow/profiles/chassis-yaw-control.json`
- 验证脚本: `workflow/scripts/chassis-yaw-control-verify.ps1`
- 源代码: `Task/T4_Chassis_Ctrl/T4_Chassis_Ctrl.c`
- PID 控制器: `Task/T4_Chassis_Ctrl/pid_controller.c`
- 项目规则: `.augment/rules/2027_GC_C.md`
