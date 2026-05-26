# QA-20260526：不同串口工具下 PING 后 LED_USR 误灭（DTR 差异）

| 字段 | 内容 |
|------|------|
| 任务 | `T5_Comm`（`usb_cdc_interface.c`、`usbd_cdc_if.c`、`comm_led.c`） |
| 日期 | 2026-05-26 |
| 状态 | 已修复；**结论归纳** → [USB-CDC-LED-SESSION-LESSONS.md](./USB-CDC-LED-SESSION-LESSONS.md) |

---

## 1. 现象

- 打开 PC 串口后 `LED_USR` 常亮。
- 发送 PING 并收到 PONG 后，**部分串口助手**下 LED 会熄灭，**另一部分**仍保持亮。
- 与协议是否正确无关（PONG 正常）。

---

## 2. 根因

USB CDC 的 **`SET_CONTROL_LINE_STATE` 中 DTR 位** 由各串口软件自行实现，差异很大：

| 工具类型 | 常见行为 |
|----------|----------|
| 部分助手 / 下载器 | 打开端口时 DTR=1，**发完数据或配置后 DTR=0** |
| PuTTY / 部分终端 | 保持 DTR=1 直至关闭端口 |
| 仅发 HEX 的工具 | 可能只发 `SET_LINE_CODING`，从不置 DTR |

旧逻辑在 **DTR=0 时调用 `USB_CDC_SetConnected(0)`**，立即 `CommLed_OnUsbLink(0)` 灭灯，**早于** 1.5s 收包超时。  
因此「收到 PING 后仍灭」的工具，往往在 PING 前后额外发了一帧 **DTR 拉低**。

---

## 3. 修复（含 2026-05-26 二次：XCOM 空闲误灭）

| 改动 | 说明 |
|------|------|
| `USB_CDC_OnDtrDeassert()` | DTR=0 不立即灭灯；**500ms 防抖** 后才关「端口」 |
| `USB_CDC_HostLinkUp(from_dtr)` | Line Coding 与 DTR 分开；**不再**用「无 RX 3s」灭灯 |
| `s_host_port_open` | 端口打开即会话有效，**无数据也亮**（XCOM 连接但不发字节） |
| `USB_CDC_HostLinkDown` | 仅 USB `CDC_DeInit` |
| `CommLed_OnPingOk` | 刷新活动时间（仅统计，不决定灭灯） |

**LED 语义（当前）**

- 亮：PC 串口已打开（`SET_LINE_CODING` 或 **DTR=1** 保持）。
- 灭：拔 USB，或 **关串口后 DTR 拉低 ≥500ms**（不要求此前见过 DTR=1，适配 XCOM 关端口）。
- **不因**「连接后 3s 没发数据」而灭。

---

## 4. 验证建议

1. 烧录新固件后，用 **两种** 曾出现误灭的串口工具各测：开端口 → 发 PING → 观察 LED 保持亮 ≥3s。
2. 关闭端口且不拔 USB：约 3s 后 LED 应灭。
3. 自动化：`.\workflow\scripts\validate.ps1 -Profile pi-host-usb` 仍须 PASS。

---

## 5. 防再犯

- 勿再用 **DTR 单比特** 作为「PC 已关串口」的唯一依据。
- **勿**在 `CDC_SET_LINE_CODING` 时亮 LED（上电枚举即会触发）。

> **说明**：§3–§8 为排查迭代记录；最终行为与防再犯以 [USB-CDC-LED-SESSION-LESSONS.md](./USB-CDC-LED-SESSION-LESSONS.md) 为准。

## 7. DTR 解析根因（关端口不灭）

`CDC_SET_CONTROL_LINE_STATE` 标准请求 **wLength=0**，DTR 在 Setup 的 **wValue** 位 0。  
ST 库调用 `Control(cmd, (uint8_t *)req, 0)`，旧代码读 `pbuf[0/1]` → **永远收不到 DTR**。  
修复：从 `((USBD_SetupReqTypedef *)pbuf)->wValue` 取 DTR；`DTR=0` 立即 `serial close`。

## 8. 回退后最小补丁（2026-05-26）

| 项 | 做法 |
|----|------|
| 基线 | `fdd0e8a` 的 `SetConnected` + 协议发送不门禁 |
| 上电不亮 | `SET_LINE_CODING` 不调用 `SetConnected` |
| 开串口 | 仅 **DTR=1** 或 **RX 首包** |
| 空闲连接 | **DTR=1** 时无收包也亮 |
| 关串口 | **DTR=0** 防抖 500ms 灭灯，不 `SetConnected(0)` |
- 调试时看 RTT：`[CDC] DTR=0` 与 `host session timeout` 应区分出现。
