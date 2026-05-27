# 工程管理建议（实时）

> **分析日期**：2026-05-26  
> **配套进度**：[PROJECT_PROGRESS.md](PROJECT_PROGRESS.md)  
> **适用对象**：队长、STM32、Pi 视觉、机械、集成  

本文是 **可执行的团队管理视图**（谁、何时、怎么验收），与技术细节分工互补。

---

## 1. 当前战略判断（给队长）

| 判断 | 建议 |
|------|------|
| 文档已国特级，代码仍在 Phase0 | **冻结大改方案**，把人力从写文档转向 **T3 里程计 + T5 命令落地** |
| 通讯自动化已 PASS | 把 workflow 当作 **MR 合并门禁**，新 Profile 跟模块走 |
| 最大风险 | **算法/驱动迟迟不进 Task**，Pi 视觉与 STM32 并行脱节 |
| 次要风险 | CubeMX 重生成覆盖 `freertos.c` USER CODE |
| 机会 | 偏摆臂战术（Plan 03/06）可缩短 5s——机械到位后 T6 要跟得上 |

**一句话目标（未来 3 周）**：  
> 先 **CAN 让底盘四轮转起来**（BSP P0），再让 Pi 通过 USB **看到位姿（EVT_POSE）** 并 **发 MOV**，闭合误差进 Plan Phase0 指标。

**执行器分工（已确认）**：见 [PROJECT_PROGRESS.md §3.5](PROJECT_PROGRESS.md#35-执行器与-bsp硬件已确认2026-05-26) / [BSP/README.md](../BSP/README.md) §0。

---

## 2. 推荐团队结构（最小 5 角色）

| 角色 | 人数 | 主战场 | 当前 Sprint 交付物 |
|------|------|--------|-------------------|
| **固件-底盘** | 1–2 | T1/T2/T3/T4 | P0-1～P0-3 闭合测试报告 |
| **固件-通讯集成** | 1 | T5 + dispatch 队列 + EVT | P0-4～P0-6 + MR |
| **固件-执行机构** | 1 | T6/T8 + CAN/舵机 | 臂空载回零（可与 P0 并行） |
| **上位机** | 1–2 | `Hostcode/` | `rpi_pose_subscribe.py` + Planning 航点脚本 |
| **机械/结构** | 1+ | 实机 + Plan/05 | Phase0：折叠 50 次 + 重心测量 |
| **队长/集成** | 1 | Goal 更新、MR 审查、赛程 | 每周更新 `PROJECT_PROGRESS.md` §2 |

一人多岗时：**先底盘+通讯**，臂与视觉可滞后 1 周。

---

## 3. 四周 Sprint 计划（2026-05-26 起算）

### Sprint 1（第 1 周）— 「先转 + 传感器进队列」

| ID | 任务 | 负责人建议 | 完成定义 |
|----|------|------------|----------|
| S1-0 | CAN Start/Filter + `bsp_can`/`X_V2` + **实机 can-smoke** | 底盘 | ✅ 代码就绪；**待 B4 实机** tx/rx；T4 试转仍待做 |
| S1-1 | HWT101 → T1 + 软件零点 + `imu-smoke` | 底盘 | ✅ RTT yaw/gz；KEY_USR 1s 可重做零点 |
| S1-2 | CAN 轮速 + T2 入 `Queue_EncoderData` | 底盘 | 🔴 当前 T2 仅读 S_VBUS 探测 |
| S1-3 | T3 FK + 接轮速 | 底盘 | 🟡 T3 100Hz IMU 积分已有；轮速=0 |
| S1-4 | MR 规范：每个 PR 附 validate 命令 | 队长 | 团队已读 `TEAM_DEVELOPMENT_GUIDE` §0 |

**周末验收**：手推小车 1m，RTT 打印 X/Y/θ 单调变化（误差暂不考核）。

---

### Sprint 2（第 2 周）— 「Phase0 里程计闭环」

| ID | 任务 | 完成定义 |
|----|------|----------|
| S2-1 | 互补滤波 + 残差门限（03 文档） | 1×1m 方形闭合 ≤5cm，QA 一篇 |
| S2-2 | `EVT_POSE` 50Hz 经 T5 发送 | Pi/PC 脚本收到 0x60 |
| S2-3 | dispatch：`SYS_RESET_POSE`、`MOV_VEL` 进 T4 队列 | 发 0x21 车动/停 |
| S2-4 | Profile `odom-smoke` | validate PASS |

**周末验收**：Plan Phase0 里程计项可勾选；**仍不要求**视觉。

---

### Sprint 3（第 3–4 周）— 「Phase1 最小巡航」

| ID | 任务 | 完成定义 |
|----|------|----------|
| S3-1 | T4 麦轮 IK + 速度 PID | 横移 0.3m  repeatable |
| S3-2 | T7 简化路径跟踪 + `MOV_CRUISE_TO` | 到点 ±50mm（尺量） |
| S3-3 | VL53 四向减速 | 障碍 20cm 内减速日志 |
| S3-4 | `Hostcode/Planning` 三点巡航 demo | 脚本全程无人工 |
| S3-5 | 任务码上屏 T8 + GM65 | 显示与赛规一致 |

**里程碑**：Plan **Phase1 起步**（静态大循环的一部分）。

---

### Sprint 4+（第 5 周起）— 按 Plan Phase2/3 排期

- 与 [`Plan/docs/02-vision-dynamic-grasping/README.md`](../Plan/docs/02-vision-dynamic-grasping/README.md)、[`03-precision-placement-stacking`](../Plan/docs/03-precision-placement-stacking/README.md) 对齐  
- 每完成子系统：新增 workflow Profile + `Task/*/QA`（若排障）

---

## 4. 例会制度（轻量、可坚持）

### 4.1 周会（60 min）

| 环节 | 时间 | 内容 |
|------|------|------|
| 进度 | 15 min | 对照 [PROJECT_PROGRESS.md](PROJECT_PROGRESS.md) §3 矩阵，更新百分比 |
| 阻塞 | 15 min | 硬件未到货 / Cube 冲突 / 示波器 CAN 等 |
| 本周承诺 | 15 min | 每人 1–3 条 Sx-x，写入 GitLab Issue |
| 风险 | 15 min | 是否落后 Phase 时间线 2 周 |

### 4.2 日站（15 min，赛前可改为每日）

每人三句：

1. 昨天合并了什么 MR  
2. 今天跑哪个 `validate -Profile`  
3. 卡在哪（硬件/软件/人）

### 4.3 合并门禁（无 Shared Runner 时必做）

MR 模板（粘贴到 GitLab Description）：

```markdown
## 改动范围
- Task: T?
- Hostcode: ?

## 验证（必填）
- [ ] cmake --build 通过
- [ ] 烧录最新 ELF
- [ ] `.\workflow\scripts\validate.ps1 -Profile ______ -ComPort ___` → PASS
- [ ] 若排障：Task/.../QA/YYYYMMDD-xxx.md

## Plan 对应
- Phase / 文档：00-chassis / 04-comm / ...
```

---

## 5. GitLab 与文档维护

| 动作 | 频率 | 负责人 |
|------|------|--------|
| 更新 `Goal/PROJECT_PROGRESS.md` §2–§3 | 每周 | 队长 |
| 更新 `Goal/ENGINEERING_MANAGEMENT.md` Sprint 表 | 每 Sprint 开始 | 队长 |
| 过时标注 `Plan/docs/PROJECT-STATUS-SNAPSHOT.md` 顶部 | 一次 | 队长（加「见 Goal/」） |
| QA 归档 | 每次排障 PASS 后 | 改动者 |

**分支建议**：

- `main`：仅合并通过门禁的集成  
- `feature/T3-odom-fusion`、`feature/T5-evt-pose` 等按 Task 命名  

---

## 6. 风险登记册（实时）

| ID | 风险 | 概率 | 影响 | 缓解 |
|----|------|------|------|------|
| R1 | T3 拖延导致 Pi 视觉无法联调 | 高 | 整体滞后 3–4 周 | Sprint1–2 只盯 P0，视觉用假位姿先写 Pi |
| R2 | CubeMX 覆盖 USER CODE | 中 | 编译/任务丢失 | 改 IOC 前分支；合并后全员 pull |
| R3 | 步进振动污染 IMU | 中 | 里程计漂移 | Plan 00：运动节拍隔离；T1 滤波 |
| R4 | 仅通讯 PASS 误以为整车可赛 | 中 | 赛前翻车 | MR 门禁禁止只跑 pi-host-usb 改底盘却不测 odom |
| R5 | 机械未折叠/重心超标 | 中 | 取消资格 | 机械并行 Phase0 清单（Plan/05） |
| R6 | 队员不熟悉 Git/MR | 低 | 代码冲突 | `TEAM_DEVELOPMENT_GUIDE` §0 |

---

## 7. 指标看板（建议每周填在 Issue 或表格）

| 指标 | Plan 目标 | 当前 | 目标日期（示例） |
|------|-----------|------|------------------|
| 1×1m 闭合误差 | ≤5 cm | 未测 | Sprint 2 末 |
| validate Profile 数 | 随模块增长 | 2（pi-*） | Sprint 2 末 → 3（+odom） |
| 协议命令真执行占比 | 100% | ~5%（仅 PING） | Sprint 3 末 ≥50% |
| EVT_POSE 稳定率 | 50Hz | 0 | Sprint 2 末 |
| 大循环静态成功率 | ≥80% | 0% | Phase1 末 |
| 动态抓取成功率 | ≥90% | 0% | Phase2 |

---

## 8. 与其它目录的关系（避免重复劳动）

```text
Plan/          → 写什么、为什么（方案真理源）
Task/          → 固件怎么做（实现）
Hostcode/      → Pi/PC 怎么测、怎么指挥
workflow/      → 怎么一键验收
Goal/          → 做到哪了、下一步干嘛、谁负责（本目录）
Logkeeper/     → 单次验证证据（不进 Git）
```

**不要**在 Plan 里抄进度百分比；**只**在 `Goal/PROJECT_PROGRESS.md` 维护。

---

## 9. 本周立即行动清单（复制到群公告）

- [ ] 队长：召开 30min 对齐会，确认 Sprint1 分工  
- [ ] 底盘：开分支 `feature/T1-imu` / `feature/T3-odom`，读 `05-simple-fk-implementation.md`  
- [ ] 通讯：开分支 `feature/T5-evt-pose`，设计 `Queue_CommMsg` 载荷格式（对齐 Plan 04）  
- [ ] 队长：GitLab 建 5 个 Issue 对应 S1-1～S1-4  
- [ ] 全员：合并任何 MR 必须附 validate 命令  
- [ ] 机械：对照 Plan/05 提交 Phase0 机械 checkpoint 照片/数据  

---

## 10. 更新记录

| 日期 | 变更 |
|------|------|
| 2026-05-26 | 首版：Sprint1–3、风险、例会、MR 门禁 |

*Sprint 结束时在 §3 勾选完成项，并同步 [PROJECT_PROGRESS.md](PROJECT_PROGRESS.md)。*
