# T3 里程计互补滤波 - 测试与标定指南

> **目标**：完成 Phase 0 里程计验收指标（Plan 3.9）  
> **前置条件**：T3 互补滤波已实现，自动化验证已通过  
> **参考文档**：`Plan/docs/00-chassis-odometry/03-fusion-algorithm.md`

---

## 📋 测试清单

### ✅ 已完成测试

- [x] **代码编译与烧录**：通过
- [x] **RTT 输出验证**：格式正确，包含 x/y/θ/vx/vy/slip/fault
- [x] **自动化验证**：`odom-fusion` profile PASS

### 🔄 待进行测试（按优先级排序）

1. **静止漂移测试**（可立即进行，无需实车运动）
2. **最大速度标定**（需要实车四轮接线）
3. **1×1m 方形闭合测试**（需要实车 + 场地）
4. **打滑检测测试**（需要实车）

---

## 1️⃣ 静止漂移测试（优先级：P0）

### 目的
验证 IMU 零偏和互补滤波稳定性

### 前置条件
- ✅ 固件已烧录
- ✅ J-Link 连接正常
- ⚠️ 设备保持**完全静止**

### 操作步骤

```powershell
# 1. 运行 5 分钟静止测试（修改 capture_seconds=300）
# 临时修改 workflow/profiles/odom-fusion.json:
#   "capture_seconds": 300

# 2. 执行验证
powershell -ExecutionPolicy Bypass -File "workflow\scripts\validate.ps1" -Profile odom-fusion -Probe JLink -SkipBuild

# 3. 分析漂移
powershell -ExecutionPolicy Bypass -File "workflow\scripts\analyze-odom-fusion.ps1" -TestType stationary
```

### 验收标准（Plan 3.9）
- ✅ **角度漂移 ≤ 0.5°**（5 分钟内）
- ✅ **无故障标志触发**（fault=0）

### 如果不达标
- 角度漂移 > 0.5°：
  1. 检查 IMU 是否完全静止（桌面振动会影响）
  2. 重新校准 IMU（运行 `imu-gyro-calibrate` profile）
  3. 考虑调整 α 参数（当前 0.95，可尝试 0.98）

---

## 2️⃣ 最大速度标定（优先级：P0）

### 目的
确定打滑检测阈值 `eps_v_mps`

### 前置条件
- ⚠️ **需要实车四轮接线**
- ⚠️ 电机 ID 已确认（0x01~0x04）
- ⚠️ T4 MMCL 麦轮 IK 已测试

### 操作步骤

```powershell
# 1. 烧录固件并启动 RTT 监控
powershell -ExecutionPolicy Bypass -File "workflow\scripts\rtt-capture.ps1" -Duration 60

# 2. 手动控制实车（通过 USB-CDC 或遥控）
# 执行以下动作各 5 秒：
#   - 全速前进（vx 最大）
#   - 全速后退（vx 最小）
#   - 全速左移（vy 最大）
#   - 全速右移（vy 最小）
#   - 全速旋转（观察四轮速度极差）

# 3. 分析最大速度
powershell -ExecutionPolicy Bypass -File "workflow\scripts\analyze-odom-fusion.ps1"
```

### 记录数据

从分析输出中记录：
```
最大速度: vx=_____ m/s, vy=_____ m/s
```

### 标定公式

```c
// 在 Task/T3_Odometry/chassis_odom.c 中修改：
odom->eps_v_mps = 0.3f * max(vx_max, vy_max);

// 示例：如果测得 vx_max=1.2 m/s, vy_max=1.0 m/s
// 则 eps_v_mps = 0.3 * 1.2 = 0.36 m/s
```

### 理论预估（参考）

基于 Emm_V5 规格：
- 电机最大转速：500 RPM
- 轮径：60 mm（需实测确认）
- 理论最大速度：v_max = 500 × 2π × 0.03 / 60 ≈ **1.57 m/s**
- 建议阈值：eps_v_mps ≈ **0.47 m/s**

---

## 3️⃣ 1×1m 方形闭合测试（优先级：P0）

### 目的
验证里程计精度（Phase 0 核心指标）

### 前置条件
- ⚠️ **需要实车 + 平整场地**
- ⚠️ 四轮速度读取正常
- ⚠️ MMCL 麦轮 IK 已验证
- ⚠️ 最大速度已标定

### 测试方案 A：手动控制（推荐先用此方法）

```powershell
# 1. 启动 RTT 监控
powershell -ExecutionPolicy Bypass -File "workflow\scripts\rtt-capture.ps1" -Duration 120

# 2. 手动控制实车走方形（每边 1m）：
#    起点 → 前进1m → 左移1m → 后退1m → 右移1m → 回到起点
#    速度建议：0.2~0.3 m/s（避免打滑）

# 3. 记录最终位姿
#    从 RTT 输出最后一行读取 x/y/θ
```

### 测试方案 B：自动化脚本（需要 Pi 通信）

```python
# 在树莓派上运行（或通过 USB-CDC 手动发送）
import time
from pi_protocol import send_velocity_cmd, read_odom_state

# 速度：0.3 m/s，每边耗时 3.33 秒
speed = 0.3
duration = 1.0 / speed

# 前进 1m
send_velocity_cmd(vx=speed, vy=0, wz=0)
time.sleep(duration)
send_velocity_cmd(vx=0, vy=0, wz=0)
time.sleep(0.5)

# 左移 1m
send_velocity_cmd(vx=0, vy=speed, wz=0)
time.sleep(duration)
send_velocity_cmd(vx=0, vy=0, wz=0)
time.sleep(0.5)

# 后退 1m
send_velocity_cmd(vx=-speed, vy=0, wz=0)
time.sleep(duration)
send_velocity_cmd(vx=0, vy=0, wz=0)
time.sleep(0.5)

# 右移 1m
send_velocity_cmd(vx=0, vy=-speed, wz=0)
time.sleep(duration)
send_velocity_cmd(vx=0, vy=0, wz=0)

# 读取最终位姿
pose = read_odom_state()
print(f"闭合误差: x={pose.x:.3f}m, y={pose.y:.3f}m, θ={pose.theta:.2f}°")
```

### 验收标准（Plan 3.9）

- ✅ **位置误差 ≤ 5 cm**：√(x² + y²) ≤ 0.05 m
- ✅ **航向误差 ≤ 2°**：|θ| ≤ 2°

### 如果不达标

| 现象 | 可能原因 | 解决方案 |
|------|---------|---------|
| x/y 累积误差大 | 轮径参数不准 | 标定 `wheel_r_m`（当前 0.03m） |
| θ 累积误差大 | 轴距参数不准 | 标定 `L_half_m`/`W_half_m` |
| 单边误差大 | 某轮打滑 | 检查地面/轮胎，降低速度 |
| 随机误差大 | 互补滤波不稳定 | 调整 α 参数（0.90~0.98） |

---

## 4️⃣ 打滑检测测试（优先级：P1）

### 目的
验证打滑检测灵敏度和响应

### 操作步骤

```powershell
# 1. 启动 RTT 监控
powershell -ExecutionPolicy Bypass -File "workflow\scripts\rtt-capture.ps1" -Duration 60

# 2. 实车运行时，人为制造打滑：
#    - 抬起单轮悬空 2 秒
#    - 或在光滑地面上加速

# 3. 分析打滑事件
powershell -ExecutionPolicy Bypass -File "workflow\scripts\analyze-odom-fusion.ps1" -TestType slip
```

### 验收标准

- ✅ **slip_counter 快速增长**（0.5 秒内 ≥ 5）
- ✅ **fault=1 触发**（连续 5 帧打滑）
- ✅ **速度衰减明显**（vx/vy 约减半）

---

## 📊 参数调整参考

### 当前参数（chassis_odom.c:50-54）

```c
odom->alpha = 0.95f;              // 互补滤波权重
odom->eps_theta_rad = 0.00873f;   // 0.5° 角度残差阈值
odom->eps_v_mps = 0.30f;          // 速度极差阈值（需标定）
odom->beta_slip = 0.5f;           // 打滑时速度衰减系数
```

### 调参建议

| 参数 | 当前值 | 调整方向 | 影响 |
|------|--------|---------|------|
| `alpha` | 0.95 | 增大→0.98 | 更平滑，但响应慢 |
| `alpha` | 0.95 | 减小→0.90 | 响应快，但易受噪声影响 |
| `eps_theta_rad` | 0.5° | 增大→1.0° | 降低打滑检测灵敏度 |
| `eps_v_mps` | 0.30 | **必须标定** | 根据实测最大速度调整 |
| `beta_slip` | 0.5 | 减小→0.3 | 打滑时更保守（速度衰减更多） |

---

## 🔧 故障排查

### 问题：角度漂移超标

**症状**：静止 5 分钟，θ 变化 > 0.5°

**排查步骤**：
1. 确认设备完全静止（无桌面振动）
2. 检查 IMU 校准：`workflow/scripts/imu-gyro-calibrate.ps1`
3. 查看 RTT 输出中 `gz` 是否接近 0（应 < 0.1°/s）
4. 如果 gz 持续偏离 0，需要重新校准或更换 IMU

### 问题：闭合误差过大

**症状**：1×1m 方形，回到起点误差 > 10 cm

**排查步骤**：
1. 检查是否有打滑（RTT 中 `slip` 计数）
2. 降低运行速度（0.2 m/s 以下）
3. 检查地面是否平整、轮胎是否打滑
4. 标定几何参数（轮径、轴距）

### 问题：打滑检测不触发

**症状**：明显打滑但 `slip=0`

**排查步骤**：
1. 检查 `eps_v_mps` 是否过大（应为最大速度的 30%）
2. 检查 `eps_theta_rad` 是否过大（建议 0.5°~1.0°）
3. 确认 T2 轮速读取正常（四轮都有数据）

---

## 📝 测试记录模板

```markdown
### 测试日期：____年__月__日

#### 1. 静止漂移测试
- 测试时长：5 分钟
- 角度漂移：Δθ = _____ °
- 结果：[ ] PASS  [ ] FAIL

#### 2. 最大速度标定
- vx_max = _____ m/s
- vy_max = _____ m/s
- 标定后 eps_v_mps = _____ m/s

#### 3. 1×1m 闭合测试
- 最终位姿：x=_____ m, y=_____ m, θ=_____ °
- 位置误差：_____ cm
- 航向误差：_____ °
- 结果：[ ] PASS  [ ] FAIL

#### 4. 打滑检测测试
- 打滑触发时间：_____ 秒
- fault 标志：[ ] 触发  [ ] 未触发
- 速度衰减：vx 从 _____ 降至 _____ m/s
- 结果：[ ] PASS  [ ] FAIL
```

---

**下一步**：完成上述测试后，进入 Phase 1（EVT_POSE 推送 + MOV_* 命令执行）
