# QA-20260526：主机会话逻辑导致 USB 应答发不出（0/6 超时）

| 字段 | 内容 |
|------|------|
| 任务 | `T5_Comm`（含 `usb_cdc_interface.c`、`usbd_cdc_if.c`、`comm_led.c`） |
| 日期 | 2026-05-26 |
| 状态 | 已修复（归纳见 [USB-CDC-LED-SESSION-LESSONS.md](./USB-CDC-LED-SESSION-LESSONS.md) §5） |
| 验证 | `validate.ps1 -Profile pi-host-usb` **PASS**（6/6 + RTT） |
| 失败报告 | `Logkeeper/verify-pi-host-usb-20260526-054512.txt`（及同日前几次） |
| 通过报告 | `Logkeeper/verify-pi-host-usb-20260526-055018.txt` |

---

## 1. 现象

- 自动化：`Hostcode/Comm/rpi_usb_verify.py` **6/6 全部 recv timeout**，主机测试 exit≠0。
- RTT 终检仍 **PASS**（约 53 行），且可见全部 `[PI] RX CMD=0x10` … `0x23`，说明 **MCU 已收包并进入 Dispatch**。
- 用户侧：加 `LED_USR` 主机会话指示后，协议应答异常；烧录未重编译时（`-SkipBuild`）易误判为「固件仍坏」。

---

## 2. 排查过程（摘要）

1. 跑 `validate.ps1 -Profile pi-host-usb` → 0/6，RTT patterns 全过。  
   → 区分：**协议栈在跑，主机收不到 CDC 回包**。

2. 读 `Logkeeper/rtt-segger-default-*.log`：每条命令均有 `[PI] RX CMD=...`。  
   → 排除「未进 `RPI_Proto_Dispatch`」。

3. 对照 `USB_CDC_Send()`：发现 `!USB_CDC_IsConnected()` 时 **return 0**，`RPI_Proto_SendFrame` 仍返回长度，主机侧表现为超时。

4. 追溯 `g_cdc_connected` 何时被清 0：  
   - 为 LED 增加 `USB_CDC_PollHostSession()` 后，会话超时逻辑有误。  
   - `NoteHostActivityFromISR()` 使用 `xTaskGetTickCountFromISR()`，超时判断曾用 `HAL_GetTick()`（TIM6），**时间基不一致** → 立即判超时。  
   - 超时分支曾执行 `g_cdc_connected = 0`，直接阻断发送。

5. 移除 `CDC_Init_FS` 中 `SetConnected(1)` 后，部分主机 DTR 晚于首包，`g_cdc_connected` 长期为 0，加剧发送被挡（在尚未去掉 Send 门禁时）。

6. **完整重新编译并烧录** 后配合 Send 路径修复 → 6/6 恢复。

---

## 3. 根因（结论）

1. **主因**：会话超时误用 `HAL_GetTick` 与 FreeRTOS tick 混算，导致 `PollHostSession` 立刻认为会话失效，并将 **`g_cdc_connected` 置 0**，`USB_CDC_Send` 不再向 TX 队列投递数据。  
2. **次因**：`USB_CDC_Send` 依赖 `g_cdc_connected`，与「仅用于 LED/会话显示」的语义缠在一起。  
3. **操作陷阱**：排障中使用 `-SkipBuild`，Flash 未更新，表面像「修了仍失败」。

MCU 协议解析正常，故障在 **CDC 发送门禁 + 会话计时**，非 CRC/帧格式问题。

---

## 4. 修复说明

| 文件 | 改动要点 |
|------|----------|
| `usb_cdc_interface.c` | 超时统一 `xTaskGetTickCount` / `pdMS_TO_TICKS`；超时**只清会话/灭灯**，**不再清 `g_cdc_connected`** |
| `usb_cdc_interface.c` | `USB_CDC_Send` **移除** `g_cdc_connected` 判断 |
| `usb_cdc_interface.c` | 首包 RX 时若未置位则 `g_cdc_connected=1`；`NoteHostActivity` 统一 FreeRTOS tick |
| `usbd_cdc_if.c` | `CDC_SET_LINE_CODING` 时 `SetConnected(1)`；`CDC_Init` 不再提前置连接 |
| `comm_led.c` | LED 跟 `USB_CDC_IsHostSessionActive()`，与发送路径解耦 |

---

## 5. 验证复现

```powershell
.\workflow\scripts\validate.ps1 -Profile pi-host-usb
```

**结果**：

- 主机 6/6，exit 0  
- RTT：`lines=62 failed=0`  
- 报告：`Logkeeper/verify-pi-host-usb-20260526-055018.txt`

---

## 6. 防再犯

- [ ] 修改 `usb_cdc_interface.c` / `comm_led.c` / `usbd_cdc_if.c` 后，验证前必须 **完整 build + flash**（勿在未编译时仅用 `-SkipBuild` 下结论）
- [ ] 会话超时、LED 轮询 **禁止混用 `HAL_GetTick` 与 `xTaskGetTickCount(FromISR)`**
- [ ] **`g_cdc_connected`（DTR/主机就绪）** 与 **会话活跃（LED/无收包超时）** 分列；超时不得阻断 `USB_CDC_Send`
- [ ] 自动化 FAIL 但 RTT 有 `[PI] RX CMD=` 时，优先查 **TX 队列 / `USB_CDC_Send` / `CDC_Transmit_FS`**
- [ ] 排障时保留 `Logkeeper/verify-*.txt` 与 `rtt-segger-default-*.log` 文件名写入 QA

---

## 7. 关联文档

- `Task/T5_Comm/STM32_COMM_FLOW.md` — 收发任务分工  
- `Hostcode/Comm/MANUAL_TEST.md` — 手动验证步骤  
- `Task/QA_WORKFLOW.md` — 验证通过后 QA 归档规范  
