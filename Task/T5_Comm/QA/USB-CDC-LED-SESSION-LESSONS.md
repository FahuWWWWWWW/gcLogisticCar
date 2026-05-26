# T5_Comm · USB-CDC / LED_USR 联调经验归纳

> **读者**：改 `usb_cdc_interface.c`、`usbd_cdc_if.c`、`comm_led.c` 或排查串口助手现象前请先读本文。  
> 单篇事故报告见 [`README.md`](README.md) 索引；协议发送门禁见 [`20260526-usb-host-session-blocks-cdc-send.md`](20260526-usb-host-session-blocks-cdc-send.md)。

---

## 1. 模块分工（改哪里）

```text
PC 串口助手 / Hostcode
        │ USB CDC
        ▼
usbd_cdc_if.c     CDC_Control_FS：Line Coding、DTR(wValue)、收包入口
        │
usb_cdc_interface.c   会话状态、Send 队列、PollHostSession
        │
comm_led.c        LED_USR 亮灭与收帧闪烁
        │
pi_protocol*.c    帧解析与应答（与 LED 解耦）
```

| 需求 | 主要文件 |
|------|----------|
| 改 DTR / 开闭串口语义 | `USB_DEVICE/App/usbd_cdc_if.c` |
| 改亮灯条件 / 超时 | `usb_cdc_interface.c` + `comm_led.c` |
| 改 PING/ACK 内容 | `pi_protocol_dispatch.c` |
| 自动化验证 | `workflow/profiles/pi-host-usb.json` |

---

## 2. 当前 LED 语义（固件行为约定）

| 状态 | LED_USR |
|------|---------|
| 上电 / 仅 USB 枚举（2.5s 内 Line Coding） | **灭** |
| 用户打开串口（**DTR=1** 或 2.5s 后 Line Coding） | **常亮**（可不收发数据） |
| 收到合法协议帧 | **短闪**（约 120ms），随后恢复常亮 |
| 用户关闭串口（**DTR=0**） | **灭** |
| 拔 USB（`CDC_DeInit`） | **灭** |

RTT 关键字：`serial open (dtr|line_coding|rx)`、`serial close (dtr low)`、`[CDC] DTR=1 wValue=0x0001`。

---

## 3. 核心坑：`SET_CONTROL_LINE_STATE` 必须读 `wValue`

### 3.1 现象（曾出现）

- XCOM 勾选 DTR **似乎无效**
- 关端口后 LED **一直不灭**
- 自动化 6/6 正常，但 LED 与「端口已关」不同步

### 3.2 根因

USB CDC 1.1 规定：

- `SET_LINE_CODING`：数据阶段 7 字节波特率参数  
- `SET_CONTROL_LINE_STATE`：**wLength = 0**，DTR=bit0、RTS=bit1 在 **Setup 的 wValue**

ST 中间件在 `wLength==0` 时调用：

```c
Control(CDC_SET_CONTROL_LINE_STATE, (uint8_t *)req, 0);  // req 即 Setup 包
```

**错误写法**（曾长期存在）：

```c
uint16_t sig = pbuf[0] | (pbuf[1] << 8);  // length==0 时不成立
```

→ MCU **永远收不到 DTR**，亮/灭只能依赖 Line Coding 或收包，与 PC 端 DTR 勾选无关。

### 3.3 正确写法（`usbd_cdc_if.c`）

```c
if (length == 0U && pbuf != NULL) {
    wValue = ((USBD_SetupReqTypedef *)pbuf)->wValue;
} else if (pbuf != NULL && length >= 2U) {
    wValue = (uint16_t)pbuf[0] | ((uint16_t)pbuf[1] << 8);
}
uint8_t dtr = (wValue & 0x0001U) ? 1U : 0U;
```

**防再犯**：改 CDC 控制请求时对照 `Middlewares/.../usbd_cdc.c` 的 `USBD_CDC_Setup`，分清 **wLength=0（看 wValue）** 与 **wLength>0（看 data 缓冲）**。

---

## 4. 坑：`SET_LINE_CODING` 不能等同「用户打开串口」

| 时机 | 是否发 Line Coding | 若直接亮 LED |
|------|------------------|--------------|
| Windows 首次枚举 CDC | 会 | **一上电就亮**（误判） |
| 用户在 XCOM 点「打开」 | 常会再发一次 | 应亮 |

**做法**：

- 上电 **2.5s 内** 的 `USB_CDC_OnSetLineCoding()` **忽略**（`USB_CDC_BOOT_LINE_CODING_IGNORE_MS`）
- 2.5s 后的 Line Coding 视为开串口
- **更可靠**：以 **DTR=1** 为主（修 wValue 后 XCOM 勾选 DTR 即有效）

---

## 5. 坑：LED 会话与 `USB_CDC_Send` 必须解耦

### 5.1 现象

- 自动化 / RTT 有 `[PI] RX CMD`，主机 **recv timeout 0/6**
- 加 LED 后会话超时把 `g_cdc_connected` 清 0 → `USB_CDC_Send` 不再投递

### 5.2 原则（当前代码）

| 变量 / 逻辑 | 用途 |
|-------------|------|
| `s_host_serial_open` + `CommLed_*` | **仅 LED / 会话显示** |
| `USB_CDC_Send` | **不检查** `g_cdc_connected`（避免应答被挡） |
| 超时 / `DTR=0` | 只清 `s_host_session_active`、灭灯，**不必**清 `g_cdc_connected` 才能发（发送路径已无门禁） |
| 时间基 | 会话相关一律 **`xTaskGetTickCount`**，禁止与 `HAL_GetTick` 混用 |

详见 [`20260526-usb-host-session-blocks-cdc-send.md`](20260526-usb-host-session-blocks-cdc-send.md)。

---

## 6. 坑：用「无收包超时」判断「端口仍打开」

### 6.1 典型误判

| 用户操作 | 错误逻辑下的 LED |
|----------|------------------|
| XCOM 打开但不发数据 | 3s 后灭（以为端口关了） |
| 只发一次 PING | 3s 后灭（未置 DTR 时仅靠 RX 亮） |
| 端口仍开着 | 与 LED 不一致 |

### 6.2 正确逻辑

- **DTR=1**（`s_host_dtr_asserted`）→ `USB_CDC_IsHostSessionActive()` 恒真，**无收包也亮**
- **DTR=0** → 立即 `usb_cdc_host_serial_close("dtr low")` 灭灯
- 无 DTR 的工具：可用 **首包 RX** 亮灯；是否用 RX 超时灭灯需按工具单独评估（当前以 DTR 为主）

---

## 7. 各串口工具行为差异（实测归纳）

| 工具 / 场景 | Line Coding | DTR 打开 | DTR 关闭 | 备注 |
|-------------|-------------|----------|----------|------|
| Windows 枚举 | 有（早） | 不一定 | 不一定 | 应用 2.5s 忽略 |
| XCOM 打开 | 常有 | 勾选 DTR 后应有 **wValue bit0=1** | 关端口应 **wValue=0** | 修 wValue 后勾选才有效 |
| Python pyserial | `open` + `dtr=True` | 有 | `close` / `dtr=False` 有 | 联调推荐 |
| 部分助手发完 PING | — | 可能 DTR 脉冲拉低 | — | 应用「DTR=0 立即灭灯」而非旧版 `SetConnected(0)` 挡发送 |

---

## 8. 推荐验证步骤

### 8.1 自动化（必跑）

```powershell
.\workflow\scripts\validate.ps1 -Profile pi-host-usb -ComPort COMx
```

要求：**6/6 PASS**。RTT 启动行可能因采集时机 FAIL，以主机测试为准。

### 8.2 手测 LED（XCOM）

1. 烧录**最新** ELF（改 `usbd_cdc_if` 后必须重烧）  
2. 插 USB，**3s 内不操作** → LED 灭  
3. 打开串口（勾选 DTR）→ LED 亮，不发数据保持亮  
4. 发 PING HEX → 闪一下仍亮  
5. 关闭串口 → LED **马上灭**  
6. RTT 应有 `DTR=1 wValue=0x0001` 与 `serial close (dtr low)`

### 8.3 终端快速开关（可选）

```powershell
python -c "import serial,time; p='COM15';
s=serial.Serial(p,115200); s.dtr=True; time.sleep(5);
s.dtr=False; s.close(); print('done')"
```

---

## 9. 修改检查清单（提交前自检）

- [ ] `CDC_SET_CONTROL_LINE_STATE` 是否从 **wValue** 取 DTR（`length==0`）？  
- [ ] `CDC_SET_LINE_CODING` 是否 **不会** 在上电枚举时误亮 LED？  
- [ ] `USB_CDC_Send` 是否仍 **不依赖** 会话/LED 标志？  
- [ ] 会话超时是否只用 **FreeRTOS tick**？  
- [ ] `DTR=0` 是否会 **灭灯** 且 RTT 有 `serial close`？  
- [ ] 是否跑过 `pi-host-usb` **6/6**？  
- [ ] 若排障过：是否更新 `QA/README.md` 并写/改一篇 QA 报告？

---

## 10. 相关文档

| 文档 | 内容 |
|------|------|
| [20260526-usb-host-session-blocks-cdc-send.md](20260526-usb-host-session-blocks-cdc-send.md) | 0/6 超时、tick 混用、Send 门禁 |
| [20260526-led-usr-dtr-vs-serial-tools.md](20260526-led-usr-dtr-vs-serial-tools.md) | 迭代过程记录（部分段落已被本文取代） |
| [../../QA_WORKFLOW.md](../../QA_WORKFLOW.md) | 验证 PASS 后如何写 QA |
| [../Hostcode/Comm/STM32_COMM_FLOW.md](../../../Hostcode/Comm/STM32_COMM_FLOW.md) | 协议数据流 |
| [../Plan/docs/04-rtos-comm-protocol/README.md](../../../Plan/docs/04-rtos-comm-protocol/README.md) | 命令字定义 |

---

*最后更新：2026-05-26 · 与当前 `usbd_cdc_if.c` / `usb_cdc_interface.c` 行为一致*
