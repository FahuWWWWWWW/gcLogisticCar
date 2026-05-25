# 主机代码验证手段说明（必读）

> **适用范围**：`Hostcode/` 下任意子目录（如 `Comm/`、`Lidar/`、`CAN/` 等）  
> 在新增主机测试脚本、或主机需要验证从机（STM32）响应之前，**必须先完成本文档中的验证设计**，再写代码、再挂 workflow。

---

## 1. 为什么要先写「验证手段」

主机代码跑在 **树莓派或联调 PC** 上，从机在 **STM32 固件** 里。两边通过 USB / UART / CAN 等连接。若未事先定义：

- 物理接线与端口
- 帧格式与超时
- 什么叫「通过」、什么叫「失败」
- 失败时看 RTT 还是看串口日志

则容易出现：**脚本显示通过但车上行为不对**，或 **自动化 PASS 但比赛现场失败**。

因此规定流程：

```text
验证手段设计（本文档 + 子目录 VERIFICATION.md）
    → 主机测试代码（*.py）
    → workflow Profile（profiles/<id>.json）
    → 一次 validate PASS 作为准入
    → 若排障过：报告写入 Task/T{N}_*/QA/（见 Task/QA_WORKFLOW.md）
```

---

## 0. 验证通过后的 QA 归档（与 workflow 联动）

**自动化或手动验证 PASS 之后**，若过程中出现过故障并已修复，必须将排查结论写入 **对应 STM32 任务** 的 `QA/` 文件夹。

- 总规范：[`Task/QA_WORKFLOW.md`](../Task/QA_WORKFLOW.md)
- 报告模板：[`Task/QA/issue-report-template.md`](../Task/QA/issue-report-template.md)
- 通讯类示例：[`Task/T5_Comm/QA/`](../Task/T5_Comm/QA/)

主机侧 `Hostcode/` 的改动若暴露固件问题，报告落在 **`Task/T5_Comm/QA/`**（或相关任务），而非只写在 `Hostcode/`。

---

## 2. 新增子目录 / 新外设时的检查清单

在 `Hostcode/<新目录>/` 下建代码前，逐项确认并写入该目录的 **`VERIFICATION.md`**（可从 `Comm/VERIFICATION.md` 复制改）：

| 序号 | 项目 | 说明 | Comm 示例 |
|------|------|------|-----------|
| A | 从机职责 | STM32 哪段 Task/驱动处理 | `T5_Comm` + `pi_protocol` |
| B | 物理链路 | 谁连谁、线型、供电 | Pi USB ↔ STM32 USB-CDC |
| C | 主机端口 | Linux / Windows 如何识别 | `/dev/ttyACM0`、`COM15` |
| D | 协议/报文 | 帧头、长度、CRC、命令表 | `0xAA 0x55` + CRC16-CCITT |
| E | 请求-响应 | 每条命令的 ACK 条件 | `CMD=0x10` → `ACK=0x90` |
| F | 时序 | 上电等待、命令间隔 | 枚举 3s，命令间隔 150ms |
| G | 主机用例 | 最少几条冒烟、退出码 | 6/6，`exit 0` |
| H | RTT 终检 | 固件必须打印的字符串 | `[PI] Protocol initialized` |
| I | 禁止项 | 日志里不能出现 | `[PI] CRC error` |
| J | 失败处置 | 烧录/协议/RTT 谁失败停在哪 | workflow 烧录失败立即 exit 1 |
| K | Profile ID | `workflow/profiles/*.json` 名 | `pi-host-usb` |

**准入标准**：`.\workflow\scripts\validate.ps1 -Profile <id>` 在联调 PC 上 **PASS** 后，才建议将脚本部署到树莓派做现场复测。

---

## 3. 推荐验证手段（三层）

### 3.1 层 1 — 物理与链路

| 手段 | 做法 | 通过标准 |
|------|------|----------|
| 端口枚举 | `python rpi_usb_verify.py --list-ports`（或子目录等价脚本） | 能看到目标口 |
| 线缆 | 固定 USB 数据口，避免 Hub 干扰 | 反复插拔仍能枚举 |
| 供电 | 共地、STM32 独立供电稳定 | 无间歇断连 |

### 3.2 层 2 — 协议与从机响应（主机脚本）

| 手段 | 做法 | 通过标准 |
|------|------|----------|
| 单命令探活 | 先发 PING，再扩展 | 收到约定 ACK，SEQ 一致 |
| 负载边界 | 最小/典型/最大 LEN | 无 CRC 错、无超时 |
| 全量冒烟 | 脚本内 6~N 条用例 | 全部 PASS，`exit 0` |
| 负例（可选） | 故意错 CRC / 错 CMD | 从机拒收，主机不判 PASS |

主机脚本只根据 **退出码 + 日志** 判定；不替代人工上车观察。

### 3.3 层 3 — 固件侧交叉验证（RTT + workflow）

| 手段 | 做法 | 通过标准 |
|------|------|----------|
| RTT 并行采集 | J-Link + `overlap_with_host_test` | 协议测试期间能抓到 MCU 打印 |
| 模式匹配 | Profile `observability.rtt.patterns` | required 全命中，forbidden 无 |
| 报告归档 | `Logkeeper/verify-<profile>-*.txt` | 可复盘 host log + RTT 检查项 |

层 2 与层 3 **同时通过** 才认为「主机↔从机」在当前固件版本上验证完成。

---

## 4. 从机响应验证的写法规范

验证从机响应时，主机代码应 **一条用例只验证一件事**，并打印可机器读的摘要：

```text
[3/6] CRUISE_TO
  -> TX CMD=0x20 SEQ=2 payload=16B
  <- RX CMD=0xA0 SEQ=2 payload=1B
  PASS
```

判定逻辑建议：

1. **能发出** — 串口 write 无异常  
2. **能收到** — 在 timeout 内解析出完整帧  
3. **语义对** — CMD/ACK 符合协议表，SEQ 与请求一致（若协议要求）  
4. **状态对** — ACK payload 中 status 字节为 0（若协议定义）  

不要在主机里写死过多业务；业务状态以固件 RTT 与后续任务为准。

---

## 5. 与 workflow 的衔接

1. 在 `workflow/profiles/` 新建 `<profile-id>.json`  
2. `host_test.script` 指向 `Hostcode/<Dir>/<script>.py`  
3. `observability.rtt.patterns` 与 `VERIFICATION.md` 中 H/I 一致  
4. 执行：

```powershell
.\workflow\scripts\validate.ps1 -Profile <profile-id>
.\workflow\scripts\validate.ps1 -ListProfiles   # 确认已注册
```

树莓派上 **不跑 workflow**，只跑主机脚本；workflow 是开发机上的准入门禁。

---

## 6. 目录规划（扩展时）

```text
Hostcode/
├── HOST_VERIFICATION_GUIDE.md   ← 本文（通用规范）
├── README.md                    ← 目录索引
├── Comm/
│   ├── VERIFICATION.md          ← Comm 专用验证手段（已实现）
│   ├── README.md                ← Comm 使用说明
│   ├── rpi_proto.py
│   └── rpi_usb_verify.py
└── <新外设>/                    ← 新建前必须先有 VERIFICATION.md
    ├── VERIFICATION.md
    ├── README.md
    └── ...
```

---

## 7. 参考实现

当前唯一完整走通全流程的样例：

- 验证手段：`Comm/VERIFICATION.md`  
- 使用说明：`Comm/README.md`  
- Workflow：`workflow/profiles/pi-host-usb.json`  

新增外设请 **复制 Comm 的四件套**（VERIFICATION + README + 脚本 + Profile），再改协议与 patterns。
