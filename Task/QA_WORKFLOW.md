# Task 模块 — 验证通过后的 QA 归档规范

> **工作区级指导**：凡通过 **workflow 自动化** 或 **手动联调** 完成验证后，若过程中出现过故障、根因已定位或修复，必须把结论写入 **对应任务目录下的 `QA/` 文件夹**。

---

## 1. 何时必须写 QA 报告

满足 **全部** 条件时归档（验证通过但仍要记录）：

| 条件 | 说明 |
|------|------|
| 验证已通过 | `validate.ps1` **PASS**，或手动测试达到同等标准（如协议 6/6、功能验收项） |
| 过程中出现过问题 | 编译失败、烧录失败、超时、逻辑错误、回归、排查过 RTT/日志等 |
| 根因已明确 | 能说明「为什么坏 / 为什么好」，而非仅「改了一下就好了」 |

仅改注释、纯格式化、无故障的 PASS → **可不写**。

---

## 2. 写到哪里

```text
Task/T{N}_{Name}/QA/
├── README.md                          # 本任务 QA 索引（可选但推荐）
├── YYYYMMDD-简短英文slug.md           # 单次问题报告（一篇一事）
└── ...
```

| 改动涉及范围 | QA 目录 |
|--------------|---------|
| 仅某任务业务 | 该任务 `Task/T{N}_*/QA/` |
| 跨任务 / workflow / Hostcode | 主责任务 QA + 在 `Task/README.md` 或 `workflow/README.md` 加一行索引 |
| `T5_Comm` + `usbd_cdc_if.c` | 以 **T5_Comm/QA/** 为主（通讯主责） |

**禁止**只写在聊天里不落地文件。

---

## 3. 报告怎么写

1. 复制模板：[`Task/QA/issue-report-template.md`](QA/issue-report-template.md)
2. 保存为：`Task/T{N}_{Name}/QA/YYYYMMDD-问题简述.md`
3. 在本任务 `QA/README.md` 表格中增加一行索引
4. 若教训可复用，在模板「防再犯」段写清检查项

---

## 4. 自动化验证通过后的标准动作

```powershell
# 1. 跑验证（示例：树莓派主机 USB）
.\workflow\scripts\validate.ps1 -Profile pi-host-usb

# 2. 若本次排障过固件/脚本 → 按上面规范写 QA（即使最终 PASS）

# 3. 确认报告路径存在，例如：
#    Task/T5_Comm/QA/20260526-usb-host-session-blocks-cdc-send.md
```

**注意**：使用 `-SkipBuild` 通过时，若故障与**未烧录新 ELF** 有关，QA 中必须写明「验证通过前须完整 build+flash」。

---

## 5. 手动验证通过后的标准动作

与自动化相同：手测 PASS 后，若曾排查过，仍写 `Task/*/QA/*.md`。

手动步骤可参考：

- `Hostcode/Comm/MANUAL_TEST.md`
- `Hostcode/Comm/VERIFICATION.md`
- `workflow/README.md`

---

## 6. 各任务 QA 目录

| 任务 | QA 路径 |
|------|---------|
| T1_IMU_Rx | `Task/T1_IMU_Rx/QA/` |
| T2_Encoder_Rx | `Task/T2_Encoder_Rx/QA/` |
| T3_Odometry | `Task/T3_Odometry/QA/` |
| T4_Chassis_Ctrl | `Task/T4_Chassis_Ctrl/QA/` |
| T5_Comm | `Task/T5_Comm/QA/` |
| T6_Arm_Ctrl | `Task/T6_Arm_Ctrl/QA/` |
| T7_Path_Exec | `Task/T7_Path_Exec/QA/` |
| T8_Display | `Task/T8_Display/QA/` |
| T9_Watchdog | `Task/T9_Watchdog/QA/` |

各目录 `README.md` 仅维护本任务问题列表；流程以 **本文** 为准。

---

## 7. 与 Logkeeper 的关系

| 类型 | 位置 | 用途 |
|------|------|------|
| 原始日志 | `Logkeeper/verify-*.txt` | 一次验证的客观记录 |
| QA 报告 | `Task/*/QA/*.md` | 可读的根因、修复、防再犯 |

QA 中应引用 Logkeeper 文件名（如有），但不要只贴日志不写结论。
