# T5_Comm — QA 问题库

本目录收录 **T5 通讯 / USB-CDC / 协议 / LED 指示** 相关联调问题与已验证修复。

---

## 必读（经验归纳）

| 文档 | 用途 |
|------|------|
| **[USB-CDC-LED-SESSION-LESSONS.md](./USB-CDC-LED-SESSION-LESSONS.md)** | **总览**：DTR `wValue`、Line Coding、LED 与 Send 解耦、工具差异、验证清单 |
| [../README.md](../README.md) | T5 模块入口与 LED 行为表 |

流程规范：[`Task/QA_WORKFLOW.md`](../../QA_WORKFLOW.md)  
报告模板：[`Task/QA/issue-report-template.md`](../../QA/issue-report-template.md)

---

## 索引（单篇事故）

| 日期 | 文档 | 摘要 | 状态 |
|------|------|------|------|
| 2026-05-26 | [20260526-usb-host-session-blocks-cdc-send.md](./20260526-usb-host-session-blocks-cdc-send.md) | 会话 tick 混用、`g_cdc_connected` 挡 `USB_CDC_Send` → 0/6 超时 | 已修复 |
| 2026-05-26 | [20260526-led-usr-dtr-vs-serial-tools.md](./20260526-led-usr-dtr-vs-serial-tools.md) | LED 与多串口工具迭代过程（结论见 LESSONS 文） | 已修复 |

---

## 新增条目

1. 先读 [USB-CDC-LED-SESSION-LESSONS.md](./USB-CDC-LED-SESSION-LESSONS.md) 是否已有同类坑  
2. 复制 [`Task/QA/issue-report-template.md`](../../QA/issue-report-template.md) → `YYYYMMDD-slug.md`  
3. 更新上表
