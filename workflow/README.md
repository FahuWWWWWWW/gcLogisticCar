# GC Workflow — 外设联调自动化



> 团队总流程（Git / MR / Task 分工 / 准入标准）：[`TEAM_DEVELOPMENT_GUIDE.md`](../TEAM_DEVELOPMENT_GUIDE.md)  

> 无线 DAP / RTT：**[`docs/NEXT_STEPS.md`](docs/NEXT_STEPS.md)** · [`docs/CHASSIS_IK_FIELD_DEBUG.md`](docs/CHASSIS_IK_FIELD_DEBUG.md) · [`docs/OBSERVABILITY_JLINK_RTT_VS_DAP_SERIAL.md`](docs/OBSERVABILITY_JLINK_RTT_VS_DAP_SERIAL.md)



一套 **Profile 驱动** 的验证框架：同一条流水线（编译 → 烧录 → 等待 → 主机测试 → RTT/日志终检），通过 JSON 档案切换不同外设，而不改 PowerShell 引擎。



```

workflow/

├── lib/Workflow.ps1              # 通用引擎（J-Link / OpenOCD RTT、门禁、报告）

├── profiles/

│   ├── can-smoke.json            # 台架 CAN 冒烟（J-Link RTT）

│   ├── can-smoke-field.json      # 现场 CAN 冒烟（DAP + openocd-rtt）

│   ├── pi-usb-protocol.json      # PC 端 USB 协议

│   └── profile.template.json

├── scripts/

│   ├── validate.ps1              # ★ 主入口

│   ├── build.ps1 / flash.ps1

│   ├── openocd-flash.ps1         # ST-Link / CMSIS-DAP 烧录

│   ├── openocd-dap-attach-test.ps1

│   └── openocd-dap-rtt-capture.ps1

└── docs/

    ├── NEXT_STEPS.md             # 下一步任务清单

    ├── OBSERVABILITY_*.md

    └── DAP_M1_VERIFY_REPORT.md

```



## 常用命令



```powershell

cd <工程根目录>



.\workflow\scripts\validate.ps1 -ListProfiles



# 默认 USB 协议

.\workflow\scripts\validate.ps1 -ComPort COM15



# 台架 CAN（J-Link）

.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink



# 现场无线 DAP（OpenOCD RTT，须编译+烧录）

.\workflow\scripts\validate.ps1 -Profile can-smoke-field -Probe DAPLink

# 现场看底盘逆解（上电会动车）

.\workflow\scripts\validate.ps1 -Profile chassis-ik-field -Probe DAPLink

.\workflow\scripts\field-dap-rtt-observe.ps1 -Flash -Seconds 120

# 仅启动冒烟

.\workflow\scripts\validate.ps1 -Profile boot-smoke -Probe DAPLink



# 已编译、仅重烧录+采日志

.\workflow\scripts\validate.ps1 -Profile can-smoke-field -Probe DAPLink -SkipBuild

```



报告：`Logkeeper/verify-<profile-id>-<时间>.txt`（`Logkeeper/` 在 `.gitignore`）



## 探针与 RTT 后端



| `-Probe` | 烧录 | RTT `backend` | 典型 Profile |

|----------|------|---------------|--------------|

| **JLink** | `flash.ps1` | `jlink`（默认，JLinkRTTLogger） | `can-smoke`, `odom-fusion` |

| **DAPLink** | `openocd-flash.ps1` @ `adapter_speed_khz` | `openocd-rtt`（TCP 19021） | `can-smoke-field` |

| **STLink** | OpenOCD | 档案若要求 JLink 则跳过 RTT | 主机测试为主 |



档案字段示例（`can-smoke-field.json`）：



```json

"pipeline": { "flash": { "adapter_speed_khz": 1000 } },

"observability": {

  "rtt": {

    "requires_probe": "DAPLink",

    "backend": "openocd-rtt",

    "speed_khz": 1000,

    "connect_delay_sec": 4,

    "capture_seconds": 45

  }

}

```



## 验证通过后的 QA 归档（必做）



| 步骤 | 动作 |

|------|------|

| 1 | 确认 `validate.ps1` PASS 或同等手测 |

| 2 | [`Task/QA_WORKFLOW.md`](../Task/QA_WORKFLOW.md) |

| 3 | 问题报告 → `Task/T{N}_*/QA/YYYYMMDD-slug.md` |

| 4 | 更新该任务 `QA/README.md` |



现场 DAP 联调建议归档到 **`Task/T2_Encoder_Rx/QA/`** 或 **`T4_Chassis_Ctrl/QA/`**，并引用 `Logkeeper` 报告路径。



## 新增外设档案



1. 复制 `profiles/profile.template.json` → `my-peripheral.json`

2. 配置 `host_test` / `observability.rtt.patterns` / `backend`

3. `.\workflow\scripts\validate.ps1 -Profile my-peripheral`



主机脚本：**退出码 0 = 通过**。详见 [`profiles/README.md`](profiles/README.md)、[`Hostcode/HOST_VERIFICATION_GUIDE.md`](../Hostcode/HOST_VERIFICATION_GUIDE.md)。



## VS Code 任务



- **gcLogisticCar: verify** → 默认 `pi-usb-protocol`

- **gcLogisticCar: capture RTT** → 独立 RTT 采集



失败时报告提示 `debug_launch` 中对应启动项（如 `gcLogisticCar: Debug (DAPLink)`）。



## CubeMX



业务在 `Task/`；`freertos.c` 仅 USER CODE 转发。重生成 Cube 后确认各 `T*_Task` 调用仍在。

