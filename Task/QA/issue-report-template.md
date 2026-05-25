# QA-YYYYMMDD：问题标题（一句话）

| 字段 | 内容 |
|------|------|
| 任务 | `T{N}_{Name}` |
| 日期 | YYYY-MM-DD |
| 状态 | 已修复 / 已规避 / 待观察 |
| 验证 | `validate.ps1 -Profile xxx` PASS / 手动 xxx |
| 关联提交/文件 | `path/to/file.c`（可选） |

---

## 1. 现象

- 用户/自动化看到什么（例如：主机 0/6 超时、LED 不灭、编译失败）
- Logkeeper 报告（如有）：`Logkeeper/verify-xxx.txt`

---

## 2. 排查过程（摘要）

1. 第一步查了什么 → 结论  
2. 第二步 …  

关键日志/RTT 片段（可选）：

```text
粘贴 3～10 行关键 RTT 或串口输出
```

---

## 3. 根因

用 1～3 句话说明**真正原因**（不是表面现象）。

---

## 4. 修复说明

| 文件 | 改动要点 |
|------|----------|
| `...` | ... |

---

## 5. 验证复现

```powershell
# 验证命令
.\workflow\scripts\validate.ps1 -Profile ...
```

**结果**：PASS / 6/6 / 其他通过标准

---

## 6. 防再犯

- [ ] 检查项 1（例如：会话超时与 `HAL_GetTick` 不可混用）
- [ ] 检查项 2
- [ ] 修改 `usb_cdc` 相关代码后必须完整 build+flash，勿仅 `-SkipBuild`

---

## 7. 关联文档

- （可选）`Hostcode/Comm/...`、`workflow/...`
