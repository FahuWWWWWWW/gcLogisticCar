# 验证档案 (Profiles)

每个 JSON 描述**一条外设/功能的自动化验证流水线**，与具体脚本实现解耦。

## 快速开始

```powershell
# 列出所有档案
.\workflow\scripts\validate.ps1 -ListProfiles

# 默认：树莓派 USB 协议
.\workflow\scripts\validate.ps1

# 指定档案
.\workflow\scripts\validate.ps1 -Profile boot-smoke
.\workflow\scripts\validate.ps1 -Profile pi-usb-protocol -ComPort COM15
```

## 新增外设档案（3 步）

1. 复制 `profile.template.json` → `my-sensor.json`
2. 修改 `host_test.script` 与 `observability.rtt.patterns`
3. 运行 `.\workflow\scripts\validate.ps1 -Profile my-sensor`

## 字段说明

| 区块 | 作用 |
|------|------|
| `target` | ELF 路径模板、`{preset}` 占位、J-Link 器件名 |
| `pipeline` | 是否编译/烧录、上电后等待秒数 |
| `host_test` | PC 侧脚本（python / powershell），退出码 0 为通过 |
| `observability.rtt` | J-Link RTT 采集 + 日志关键字门禁 |
| `debug_launch` | 失败时提示的 VS Code 启动配置名 |

## 内置档案

| id | 用途 |
|----|------|
| `pi-usb-protocol` | PC 端 `pi_protocol_test.py` |
| `pi-host-usb` | 树莓派 `Hostcode/Comm/rpi_usb_verify.py` |
| `boot-smoke` | 仅启动日志，无主机脚本 |
| `imu-smoke` | IMU **链路**：`IMU ok`、`valid=1`、`rxB>0` |
| `imu-rotate` | 调用 `imu-rotate-verify.ps1`（**角度**变化，约 90°） |
| `can-smoke` | CAN **500k**：T2 轮询读速、`wheel0 valid=1` |
| `can-four-motor-probe` | T4 四轮读参 VBUS/FLAG/VEL/CPOS |
| `can-four-motor-mmcl` | T4 MMCL 试转 + **F6+FF 回退**（推荐同步路径验收） |
| `can-motor-drive` | T4 四轮顺序 En/Vel/Stop |
| `chassis-yaw-control` | T4 航向 PID + 500RPM 直行 |

RTT 采集：烧录后立即启动 Logger，settle 秒数在采集中等待（与 T4 台架 6s 延迟对齐）。日志全文匹配使用 `[regex]::IsMatch`（非 PowerShell `-match` 首行限制）。

新增 Profile 前：在 `Hostcode/<模块>/VERIFICATION.md` 写好验证手段，见 `Hostcode/HOST_VERIFICATION_GUIDE.md`。

验证 **PASS** 且曾排障：见 [`Task/QA_WORKFLOW.md`](../../Task/QA_WORKFLOW.md)，报告写入对应 `Task/*/QA/`。
