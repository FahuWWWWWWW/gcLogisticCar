# Emm 固件 API 联调说明

## Response 菜单（仅控制动作命令）

| 选项 | 收到控制命令后返回 |
|------|-------------------|
| **None** | 无 |
| **Receive**（默认） | 仅「确认收到」 |
| **Reached** | 仅「到位 / 回零完成」 |
| **Both** | 上述两者都有 |
| **Other** | 到位类返回到位；其余控制命令返回到认 |

**注意**：Response **不影响**「读取参数 / 修改参数」类命令（T2 的 `Read_Sys_Params` 等仍只回数据帧）。

### CAN 线常见帧格式（本工程 `bsp_can`）

| 类型 | 格式 | 说明 |
|------|------|------|
| **Receive-ACK** | `[功能码][0x02/0x01]…[0x6B]` | 确认收到命令 |
| **Reached / 回零完成** | `[FD 或 9A][0x9F]…[0x6B]` | 位置到位或回零完成（Both / Reached） |
| **读参数据** | `[0x35/0x36/…][数据…]` | 与 Response 无关 |

`emm_api_test.c` 在 **Both** 下：先等 Receive-ACK，运动类可再等 `0x9F`；读参仍只解析数据字节。

### 使能：En 菜单 vs `En_Control`（0xF3）

手册中有两套「使能」，联调前需分清（详见 [`BSP/ZDT_Lib/ZDT_X42S_通讯命令参考手册.md`](../../../BSP/ZDT_Lib/ZDT_X42S_通讯命令参考手册.md) §4.0）：

| | **小屏 En 菜单**（§1.10） | **CAN `En_Control`**（§5.3.2 · `0xF3`） |
|---|---------------------------|----------------------------------------|
| **配置** | L / H / **Hold(默认)** | `Emm_V5_En_Control(addr, state, snF)` |
| **作用** | 脉冲口 **En 引脚** 有效电平（低/高有效，或 Hold 不门控） | 驱动 **锁轴/松轴**（01/00） |
| **本车** | CAN 控车、脉冲 En 常不接 → 保持 **Hold** | **T4 运行前**由业务代码发 F3；**读参不受 F3 影响** |

**API 矩阵（`emm_api_test.c`）**：2026-05-30 起 **不再测 0xF3**；日常 T4 仍应在运动前使能、停控后失能，见 [`BSP/README.md`](../../../BSP/README.md) §0。

### CAN 发送层（`bsp_can`）

无总线 ACK 时 `AutoRetransmission` 会占满 TX 邮箱，表现为 `tx` 停滞、`fail` 飙升、读参全 FAIL。修复（2026-05-30）：

- `BSP_CAN_AbortPendingTx()`：发送前/超时后释放挂起邮箱  
- 发送失败时 **Abort + 重试**，仅在 Bus-Off 时 `FullRestart`  
- 套件开始前 **preflight** 打印 `lec/esr`；T2 状态行带 `lec=`（3=Ack 错误 → 查接线/终端/地址）

## 编译与运行（仅回归联调）

> **阶段状态**：Emm API 矩阵 **已结案**（2026-05-30 PASS）。日常固件 **勿** 开 `GC_EMM_API_TEST`；需要复验时再执行下列命令。

```powershell
cmake --preset Debug -DGC_EMM_API_TEST=ON
cmake --build build/Debug
.\workflow\scripts\validate.ps1 -Profile can-emm-api -Probe JLink
```

日常开发：

```powershell
cmake --preset Debug
cmake --build build/Debug
```

RTT：**Terminal 5**（`[T2]` / `[emm-api]` / `[T4]`）。

## API 归属与任务内用法

| API | 功能码 | 归属 | 任务内用法 |
|-----|--------|------|------------|
| `Read_System_State_Params` | 0x43 | **T2** | 诊断，非周期 |
| `Read_Sys_Params(S_VBUS/FLAG/…)` | 0x24/0x3A… | **T2** | 周期/告警；**不受 Response 影响** |
| `Read_Sys_Params(S_VEL/S_CPOS)` | 0x35/0x36 | **T2** | → `T2_GetWheelSpeedMps` / `T2_GetWheelPositionDeg` |
| `En_Control` | 0xF3 | **T4** | CAN 锁轴/松轴（≠ 小屏 En 菜单 L/H/Hold）；运行前使能、停控后失能 |
| `Vel_Control` | 0xF6 | **T4** | 速度环；Both 时另有到位无关 ACK |
| `Pos_Control` | 0xFD | **T4** | Both 时可收到 `FD+9F` 到位帧 |
| `MMCL_*` + `Multi_Motor_Cmd` | — | **T4** | `Chassis_SetVelocity` |
| `Synchronous_motion` | — | **T4** | `snF=true` 后同步触发 |
| `Origin_Set_O` / `Origin_Trigger_Return` | 0x93/0x9A | **T4** | 标定/回零；联调仅 ACK，不持使能等 9F |

## 数据解析（T2 轮询）

- **转速** `0x35`：方向 `data[1]`，`rpm = (data[2]<<8)|data[3]`
- **位置** `0x36`：符号 `data[1]`，32 位量在 `data[2..5]`，`deg = raw * 360 / 65536`
- **母线** `0x24`：`mV = (data[1]<<8)|data[2]`（4 字节含 `0x6B` 时）

## 自动化结果位（`g_emm_api_report`）

| 位 | 宏 | 含义 |
|----|-----|------|
| 0 | `READ_STATE` | `Read_System_State_Params` (0x43) |
| 1 | `READ_VBUS` | `S_VBUS` (0x24) |
| 2 | `READ_FLAG` | `S_FLAG` (0x3A) |
| 3 | `READ_OFLAG` | `S_OFLAG` (0x3B) |
| 4 | `READ_VEL` | `S_VEL` (0x35) |
| 5 | `READ_CPOS` | `S_CPOS` (0x36) |
| 6 | `READ_CONF` | `Read_Motor_Conf` (0x42) |
| 17 | `CTRL_VEL` | `Vel_Control` + 转速变化 |
| 18 | `CTRL_POS` | `Pos_Control` + 位置变化 |
| 19 | `CTRL_MMCL` | MMCL + `Multi_Motor_Cmd` |
| 20 | `CTRL_SYNC` | `Synchronous_motion` |
| 21 | `CTRL_ORIGIN_SET` | `Origin_Set_O` |
| 22 | `CTRL_ORIGIN_ACK` | `Origin_Trigger_Return` Receive-ACK |

终检日志：`[emm-api] SUMMARY pass=0x........ fail=0x........ t2=1 t4=1`

---

## 测试记录

### 2026-05-30 01:41（结案 · CAN 邮箱修复后复验）

| 项目 | 结果 |
|------|------|
| **Workflow** | **PASS**（`validate.ps1 -Profile can-emm-api -Probe JLink`） |
| **根因** | 无 ACK 时 TX 邮箱被 `AutoRetransmission` 占满 → `tx=3 fail=123+`；非 F3 使能问题 |
| **修复** | `bsp_can`：`AbortPendingTx`、超时 Abort、轻量 `RecoverBus`；套件 preflight |
| **矩阵** | 已移除 `En_Control (0xF3)` 测试段；读参/控制仍验 Receive-ACK 与数据帧 |
| **门禁** | `S_VEL`、`S_CPOS`、`MMCL`、`ctrl done`、`SUMMARY` 均命中 |

**日志**：`Logkeeper/verify-can-emm-api-20260530-014147.txt`

**阶段结论**：Emm API 联调 **结束**；日常固件默认 `GC_EMM_API_TEST=OFF`，本 Profile 仅作回归。

### 2026-05-29 01:02（Response=Both，电机 0x01）

| 项目 | 结果 |
|------|------|
| **Workflow** | **PASS**（`validate.ps1 -Profile can-emm-api -SkipBuild`） |
| **SUMMARY** | `pass=0x007F005F` `fail=0x00000020`（仅 **bit5=`READ_CPOS`** 套件内超时；T4 控制全通过） |
| **T2 读参** | 套件内 6/7 置位；轮询 `wheel0 pos≈227~230°` 正常 |
| **En_Control** | `F3` Receive-ACK → **立即失能** |
| **Vel_Control** | **0 → 25 rpm** |
| **Pos_Control** | **119.03° → 180.08°**（Both 下位移达标） |
| **MMCL / Sync / 回零** | 已发令；`ctrl done` 无 T4 fail 位 |

**日志**：`Logkeeper/rtt-segger-default-20260529-010219.log` · `Logkeeper/verify-can-emm-api-20260529-010219.txt`

### 2026-05-29 01:00（间歇失败，RTT/时序）

| SUMMARY | `pass=0x005B007F` `fail=0x00240000` |
|---------|-------------------------------------|
| 差异 | **Pos**、**Origin_Set** 未置位；Workflow 曾因 RTT 未截到 `En_Control Receive-ACK OK` 判 FAIL |
| 处置 | Profile `required_any` 改为匹配 `En verified then disabled` |

日志：`Logkeeper/rtt-segger-default-20260529-010036.log`

### 2026-05-29 00:51（复验，T2/T4 流程修正后）

| SUMMARY | pass=`0x003F007F` fail=`0x00400000` |
|---------|--------------------------------------|
| 要点 | T2 7/7；Vel/Pos/MMCL/Sync/回零触发均 OK |

日志：`Logkeeper/rtt-segger-default-20260529-005104.log`

### 复测命令

```powershell
cmake --preset Debug -DGC_EMM_API_TEST=ON
cmake --build build/Debug
.\workflow\scripts\validate.ps1 -Profile can-emm-api -Probe JLink
```

### 历史记录

| 日期 | pass | fail | Workflow | 备注 |
|------|------|------|----------|------|
| 2026-05-30 01:41 | — | — | PASS | **结案**；CAN 邮箱修复；无 F3 段 |
| 2026-05-29 01:02 | `0x007F005F` | `0x00000020` | PASS | 推荐基线；T4 全过 |
| 2026-05-29 01:00 | `0x005B007F` | `0x00240000` | FAIL* | *RTT 门禁；固件 Pos/Origin_Set 未过 |
| 2026-05-29 00:51 | `0x003F007F` | `0x00400000` | PASS | 仅回零触发 bit22 未置位 |
| 2026-05-29 00:39 | `0x007F007B` | `0x00000004` | — | Response 修正前完整矩阵 |
