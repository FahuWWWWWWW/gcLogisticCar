# 底盘姿态控制 - 快速参考

## 一键验证

```powershell
# 完整验证（编译 + 烧录 + 测试）
.\workflow\scripts\validate.ps1 -Profile chassis-yaw-control

# 快速实车测试（10秒，实时显示）
.\workflow\scripts\quick-yaw-test.ps1
```

## 验证标准

✓ **PASS**: 启动序列完整 + 数据点≥3 + 无异常  
⚠ **警告**: 误差>5° / PID输出>250RPM / 平均误差>3°  
✗ **FAIL**: 启动失败 / 无数据 / 有异常

## PID 参数位置

`Task/T4_Chassis_Ctrl/T4_Chassis_Ctrl.c`

```c
#define YAW_PID_KP 8.0f   // 比例
#define YAW_PID_KI 0.1f   // 积分
#define YAW_PID_KD 0.5f   // 微分
```

## 常见问题速查

| 现象 | 原因 | 调整 |
|------|------|------|
| 响应慢 | Kp 小 | Kp ↑ (12.0) |
| 振荡 | Kp 大 | Kp ↓ (6.0), Kd ↑ (1.0) |
| 稳态误差 | Ki 小 | Ki ↑ (0.2) |
| 输出限幅 | Kp 大 | Kp ↓ 或限幅 ↑ (500) |

## 实车测试步骤

1. **架空验证**: 轮子离地，检查电机转动
2. **低速测试**: 200 RPM，观察直线性
3. **目标速度**: 500 RPM，完整验证
4. **长时间**: 30秒，检查稳定性

## 输出文件

- 完整验证: `Logkeeper/verify-chassis-yaw-control-*.txt`
- 快速测试: `Logkeeper/quick-yaw-test-*.log`

## 详细文档

📖 [完整验证流程](../docs/CHASSIS_YAW_CONTROL_VERIFICATION.md)  
📖 [Profile 说明](chassis-yaw-control-README.md)  
📖 [项目规则](../../.augment/rules/2027_GC_C.md)
