# GC Workflow — 外设联调自动化

> 团队总流程（Git / MR / Task 分工 / 准入标准）：[`TEAM_DEVELOPMENT_GUIDE.md`](../TEAM_DEVELOPMENT_GUIDE.md)

一套 **Profile 驱动** 的验证框架：同一条流水线（编译 → 烧录 → 等待 → 主机测试 → RTT 终检），通过 JSON 档案切换不同外设，而不改 PowerShell 引擎。

```
workflow/
├── lib/Workflow.ps1          # 通用引擎（报告、RTT、门禁、友好输出）
├── profiles/                 # 各外设/功能的验证档案 ★ 扩展入口
│   ├── pi-usb-protocol.json  # PC 端 pi_protocol_test.py
│   ├── pi-host-usb.json      # 树莓派 Hostcode/Comm
│   ├── boot-smoke.json       # 仅启动日志冒烟
│   └── profile.template.json # 复制此文件新增外设
├── scripts/
│   ├── validate.ps1          # 一键验证（主入口）
│   ├── rtt-capture.ps1       # 单独采 RTT
│   ├── build.ps1 / flash.ps1 / openocd-flash.ps1
│   └── flash-dispatch.ps1
└── openocd/README.md
```

## 常用命令

```powershell
cd <工程根目录>

# 查看所有档案
.\workflow\scripts\validate.ps1 -ListProfiles

# USB 协议全量验证（默认档案）
.\workflow\scripts\validate.ps1
.\workflow\scripts\validate.ps1 -ComPort COM15

# 仅检查固件能否起来（无 Python 脚本）
.\workflow\scripts\validate.ps1 -Profile boot-smoke

# ST-Link 烧录 + 协议（跳过 RTT，因需 J-Link）
.\workflow\scripts\validate.ps1 -Probe STLink

# 已编译过
.\workflow\scripts\validate.ps1 -SkipBuild
```

报告输出：`Logkeeper/verify-<profile-id>-<时间>.txt`

## 验证通过后的 QA 归档（必做）

自动化显示 **PASS** 或手动达到同等标准后，若本次曾排查/修改过代码，必须把问题报告写入 **对应 Task 的 `QA/` 目录**（不能只在 Logkeeper 留日志）。

| 步骤 | 动作 |
|------|------|
| 1 | 确认 `validate.ps1` 或手测已通过 |
| 2 | 阅读 [`Task/QA_WORKFLOW.md`](../Task/QA_WORKFLOW.md) |
| 3 | 复制 [`Task/QA/issue-report-template.md`](../Task/QA/issue-report-template.md) → `Task/T{N}_*/QA/YYYYMMDD-slug.md` |
| 4 | 更新该任务 `QA/README.md` 索引表 |

固件问题 → 主责任务 `Task/T5_Comm/QA/` 等；跨模块时在主责 QA 中写清关联文件（如 `usbd_cdc_if.c`）。

## 新增外设档案（示例：激光雷达）

1. 复制 `profiles/profile.template.json` → `profiles/lidar-uplink.json`
2. 填写：
   - `host_test.script` → 你的 `Tool/tests/lidar_smoke.py`
   - `observability.rtt.patterns.required` → 固件里应打印的标记，如 `"lidar: init ok"`
   - `pipeline.settle.label` → `"等待雷达上电"`
3. 运行：`.\workflow\scripts\validate.ps1 -Profile lidar-uplink`

主机测试脚本约定：**退出码 0 = 通过**；需要串口/CAN 参数时由 `-ComPort` 或档案内 `extra_args` 传入。

新增主机脚本前请先阅读：`Hostcode/HOST_VERIFICATION_GUIDE.md` 与子目录 `VERIFICATION.md`。

## 探针与 VS Code 调试

| `-Probe` | RTT 终检 | 烧录方式 |
|----------|----------|----------|
| JLink | ✓ | `flash.ps1` |
| STLink | ✗ | OpenOCD |
| DAPLink | ✗ | OpenOCD |

失败时报告会提示 `debug_launch` 中对应的 VS Code 启动项名称。

## VS Code 任务

- **gcLogisticCar: verify** → 默认 `pi-usb-protocol` 档案
- **gcLogisticCar: capture RTT** → 独立 RTT 采集

## CubeMX

业务在 `Task/`；`freertos.c` 仅 USER CODE 转发。Cube 重生成后确认各 `T*_Task` 调用仍在。
