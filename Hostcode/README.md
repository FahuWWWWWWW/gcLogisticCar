# Hostcode — 主机侧代码根目录

存放运行在 **树莓派**（或联调 PC）上的 Python/脚本，用于驱动、查询、验证 **从机 STM32** 的外设与协议。

```text
Hostcode/
├── README.md                      ← 本文件（目录说明）
├── HOST_VERIFICATION_GUIDE.md     ← ★ 新增主机代码前必读：验证手段总规范
├── Comm/                          ← USB-CDC 树莓派↔STM32 通讯（已实现）
│   ├── README.md                  ← Comm 安装与运行
│   ├── VERIFICATION.md            ← Comm 验证手段（协议/RTT/准入）
│   ├── rpi_proto.py
│   ├── rpi_usb_verify.py
│   └── requirements.txt
└── <未来外设>/                    ← 例如 Lidar/、CAN/ …
    ├── VERIFICATION.md            ← 必须先写
    ├── README.md
    └── ...
```

---

## 使用顺序（重要）

```text
1. 阅读 HOST_VERIFICATION_GUIDE.md
2. 在子目录编写 VERIFICATION.md（写清从机响应怎么验）
3. 编写主机测试代码
4. 添加 workflow/profiles/<id>.json
5. PC 上 validate PASS → 再部署到树莓派
```

**禁止**在未定义验证手段的情况下只提交 `.py` 文件。

---

## 当前可用模块

| 目录 | 说明 | 使用说明 | 验证手段 |
|------|------|----------|----------|
| **Comm/** | 树莓派 USB 协议 6/6 | [Comm/README.md](./Comm/README.md) | [Comm/VERIFICATION.md](./Comm/VERIFICATION.md) |

**Comm 专题文档**（协议/CRC/从机数据流/手测）：  
[Comm/MANUAL_TEST.md](./Comm/MANUAL_TEST.md) · [Comm/STM32_COMM_FLOW.md](./Comm/STM32_COMM_FLOW.md) · [Comm/PROTOCOL_REFERENCE.md](./Comm/PROTOCOL_REFERENCE.md) · [Comm/CRC_GUIDE.md](./Comm/CRC_GUIDE.md)

Workflow Profile：`pi-host-usb` → `.\workflow\scripts\validate.ps1 -Profile pi-host-usb`

---

## 新增 `Hostcode/<新文件夹>` 时

1. 复制 `Comm/VERIFICATION.md` → 改成你的总线/协议/传感器  
2. 复制 `workflow/profiles/profile.template.json`，改 `host_test.script` 与 `rtt.patterns`  
3. 复制 `Comm/README.md` 结构写使用说明  
4. 在本文 **当前可用模块** 表中登记一行  

详细检查表、三层验证（物理 / 协议 / RTT）见：  
**[HOST_VERIFICATION_GUIDE.md](./HOST_VERIFICATION_GUIDE.md)**

---

## 与工程其它部分的关系

| 位置 | 角色 |
|------|------|
| `Task/T5_Comm/` | STM32 从机固件 + PC 用 `pi_protocol_test.py` |
| `Hostcode/Comm/` | 树莓派主机正式脚本 |
| `workflow/profiles/` | 开发机自动化准入 |
| `Logkeeper/` | 验证报告与主机日志 |

---

## 验证通过后

联调 **PASS** 且曾排障时，按 [`Task/QA_WORKFLOW.md`](../Task/QA_WORKFLOW.md) 向对应 `Task/*/QA/` 提交问题报告（通讯问题 → `Task/T5_Comm/QA/`）。

## 快速命令

```powershell
# 列出 workflow 档案
.\workflow\scripts\validate.ps1 -ListProfiles

# Comm 主机验证（PC 联调）
.\workflow\scripts\validate.ps1 -Profile pi-host-usb
```

```bash
# 树莓派上仅跑主机脚本
cd Hostcode/Comm && python3 rpi_usb_verify.py
```
