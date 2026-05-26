# 2027_GC_C 国特技术攻关方案 · 主索引

> 第十届中国大学生工程实践与创新能力大赛 · **智能+工程创新赛道 · 智能搬运赛项**
> 目标：**国家级特等奖（国特）**
> 主控：STM32F407VET6 + FreeRTOS · 上位机：树莓派 4B/5
> 底盘：X 形麦克纳姆轮 + Emm_V5 闭环步进 + HWT101CT · 结构：塔吊式

---

## 0. 赛规速查（精读自《2027 智能+命题》原文）

| 项 | 数值/约束 | 关键影响 |
| --- | --- | --- |
| 场地 | **2400 × 2400 mm**，灰色车道宽 400 mm，对称 4 个 450×450 mm 淡黄区 | 路径规划车道居中宽度仅留 50 mm 安全裕量 |
| 障碍 | **φ50 × 100 mm 黑色圆柱**，数量/位置随机抽签 | 必须在线感知或预扫障 |
| 启停区 | 300 × 300 mm（蓝色，2 处） | 出发尺寸与停车精度上限 |
| **初始尺寸** | **铅垂投影 ≤ 300×300 mm，高 ≤ 400 mm**（含软线） | 整车初始体积，机械臂必须可折叠 |
| 出发后 | **可自行展开，展开后尺寸不限** | 塔吊+伸缩臂可行 |
| 原料区 | **直径 300 mm 圆电动转盘**，总高 80–100 mm，3 物料 120° 分布 | **6–10 s/圈** 匀速，停止位有误差 |
| 暂存/粗加工区 | 580 × 150 mm，每区 3 个圆环 | 圆环 1.5 mm 线宽 |
| 圆环评分 | **15/10/7/5/3/1/0** 分（1 环 → 6 环外/倒地） | 1 环外径 = φ+3 mm，2 环 = φ1+5… |
| 物料 | ≤ 80 mm，≤ 100 g，6 色（红黄蓝绿黑浅蓝）每色 2 个 | 浅蓝是 PLA，其余 ABS（重心可能略不同） |
| 任务码 | 4 组 3 位数（如 `156+123+516+231`），二维码 80×80 mm A4 横放 | 第一/二批顺序与放置位 |
| 暂存区码垛 | 第二批必须放在 **同色第一批已正确放置的物料上** | 双层码垛 + 颜色一致约束 |
| 抓取约束 | **不允许夹持运输**，必须放上车再行驶 | 手爪 → 暂存盘的"二段式"抓放 |
| 控制约束 | **完全自主**，仅笔电"通讯"不"操作"，不允许遥控 | 调试用 USB/串口可，运行禁触 |

> 推荐把 **15-10-7-5-3-1-0** 表打印贴在调试桌：环越大分越低，**1 环精度（φ+3 mm 即直径误差 ±1.5 mm）** 是国特分水岭。

---

## 1. 文档树（按比赛环节分门别类）

> 命名规范：`kebab-case` + 两位零填充序号；每个核心难点独占一个子目录；目录内用 `README.md` 作为入口。
>
> - **docs/01–05** 顶层 5 个目录 = 第二阶段"国特级技术攻关方案"主线（按比赛执行流程：路径→抓→放→通信→机械）；
> - **docs/00-chassis-odometry/** = 第一阶段已完成的底盘运动子方案（运动学/历史/融合/RTOS）。

```text
2027_GC_C/方案计划/
├── README.md                                       ← 本文件（主索引）
├── docs/
│   ├── 00-chassis-odometry/                        ← 已完成的底盘运动子方案
│   │   ├── 01-kinematics-and-odometry.md
│   │   ├── 02-history-strategy-review.md
│   │   ├── 03-fusion-algorithm.md
│   │   └── 04-rtos-architecture.md
│   ├── 01-chassis-path-planning/                   ← 全场路径规划 + 终端视觉伺服
│   │   └── README.md
│   ├── 02-vision-dynamic-grasping/                 ← 动态转盘视觉协同抓取
│   │   └── README.md
│   ├── 03-precision-placement-stacking/            ← 圆环精准放置 + 暂存区码垛
│   │   └── README.md
│   ├── 04-rtos-comm-protocol/                      ← Pi↔STM32 通信、任务调度、故障应对
│   │   └── README.md
│   └── 05-mechanical-deployment/                   ← 尺寸限制与机械展开（硬件方案审查）
│       └── README.md
└── assets/
    ├── dataflow.mmd
    └── sequence.mmd
```

---

## 2. 第一部分 · 基础结构与硬件方案可行性审查

详见 [`docs/05-mechanical-deployment/`](docs/05-mechanical-deployment/README.md)。

**核心结论**（提前剧透）：

| 议题 | 结论 |
| --- | --- |
| 塔吊式结构 | **可行但有 4 大致命缺陷**（高重心、大旋转惯量、伸缩 Z 轴自重、悬臂挠度）→ 给出 **"低基座 + 双导轨升降柱 + 短伸缩偏摆臂"** 的优化形态 |
| 闭环步进+陀螺仪 | 步进高频振动会污染 IMU；提出 **"运动节拍隔离 + IMU 100 Hz 主频 + 编码器残差"** 的频率同步方案 |

---

## 3. 第二部分 · 核心技术难点攻关方案

| 难点 | 文档 | 一句话核心 |
| --- | --- | --- |
| 全场路径 + 末端视觉伺服 | [`docs/01-chassis-path-planning/`](docs/01-chassis-path-planning/README.md) | "粗里程计巡航 + 圆环视觉锁定" 两阶段，IBVS 把放置精度压到 **1 环（≤ φ+3 mm）** |
| 动态转盘视觉协同抓取 | [`docs/02-vision-dynamic-grasping/`](docs/02-vision-dynamic-grasping/README.md) | "**几何 + 时间预测**" 双模型，提前量 \(t_{lead}\) = 机械臂响应延迟 + 余量；同步触发抓取窗 |
| 精准放置与码垛 | [`docs/03-precision-placement-stacking/`](docs/03-precision-placement-stacking/README.md) | 一阶段 IBVS 对中 → 二阶段下放力位混合 → 码垛用"颜色+顶面圆心+高度阶梯"三验证 |

---

## 4. 第三部分 · 文档结构（已落地见上方树）

| 编号 | 文档 | 解决的问题 | 核心方案概述 |
| --- | --- | --- | --- |
| 01 | [`01-chassis-path-planning/`](docs/01-chassis-path-planning/README.md) | 长距离里程计累积误差 + 终端 mm 级精度 | 全场 A* + 局部车道贴线 + 终端 IBVS（圆环检测） |
| 02 | [`02-vision-dynamic-grasping/`](docs/02-vision-dynamic-grasping/README.md) | 6–10 s/圈 转盘 + 120° 物料 + 抓取窗匹配 | 顶视圆心拟合 + 角速度卡尔曼 + 抓取相位预测 |
| 03 | [`03-precision-placement-stacking/`](docs/03-precision-placement-stacking/README.md) | 6 环精分 + 第二批同色码垛 | 顶视圆环 Hough + 颜色+高度三验证 + 抓力闭环 |
| 04 | [`04-rtos-comm-protocol/`](docs/04-rtos-comm-protocol/README.md) | Pi-STM32 协同 + 任务调度 + 故障 | UART/USB-CDC 帧协议 + 3 类命令 + 超时-降级策略 |
| 05 | [`05-mechanical-deployment/`](docs/05-mechanical-deployment/README.md) | 300×300×400 限制下的展开 + 抓取空间矛盾 | 三段折叠（升降柱 → 旋转关节 → 偏摆臂），重心标定 |
| 00 | [`00-chassis-odometry/`](docs/00-chassis-odometry/) | 麦轮全场连续位姿 \((X,Y,\theta)\) | FK + 中点积分 + 互补滤波 + 残差打滑检测 + FreeRTOS 任务化 |

---

## 5. 阶段攻关时间线（W = 周）

| 阶段 | 周次 | 关键里程碑 |
| --- | --- | --- |
| Phase 0 | W1–W2 | 整机机械定型（折叠/展开），重心+惯量测量；底盘里程计跑通（1×1 m 闭合 ≤ 5 cm） |
| Phase 1 | W3–W4 | 任务码识别 + 大循环（启停区→二维码→原料→粗加工→暂存→启停区）静态成功率 ≥ 80% |
| Phase 2 | W5–W6 | 动态转盘抓取（6–10 s/圈 全速度区间）成功率 ≥ 90%；圆环放置进 1 环 ≥ 70% |
| Phase 3 | W7–W8 | 码垛稳定 ≥ 90%；障碍随机抽签下首跑成功率 ≥ 80% |
| Phase 4 | W9–W10 | 整机 2 次跑分，目标得分 ≥ **90 / 满分**；可靠性测试（连续 50 次零故障） |
| Phase 5 | W11+ | 决赛创新实践命题准备（备件、工具、临场设计能力） |

---

## 6. 已完成的子方案

[`docs/00-chassis-odometry/`](docs/00-chassis-odometry/) — 全场绝对定位的 5 篇文档：

1. **运动学与里程计建模** — X形麦轮IK/FK、中点积分、标定清单
2. **历史策略对比** — 2024/2025/2026三届演进、复用清单
3. **融合算法设计** — 互补滤波 + 残差打滑检测（可选升级）
4. **嵌入式架构重构** — FreeRTOS任务表 + 时序图 + 溢出处理
5. **极简FK实施计划** — 40行核心代码 + 1天标定流程 + 分阶段策略（推荐首选）

**推荐阅读顺序**：先看 `05-simple-fk-implementation.md`（快速落地），如精度不足再看 `03-fusion-algorithm.md`（升级方案）。

---

下一步阅读建议（按比赛执行链路）：

1. [`docs/05-mechanical-deployment/`](docs/05-mechanical-deployment/README.md) — 先把硬件/机械方向钉死
2. [`docs/01-chassis-path-planning/`](docs/01-chassis-path-planning/README.md) — 全场打通：里程计巡航 + 终端 IBVS
3. [`docs/02-vision-dynamic-grasping/`](docs/02-vision-dynamic-grasping/README.md) + [`03-precision-placement-stacking`](docs/03-precision-placement-stacking/README.md) — 抓放双闭环
4. [`docs/04-rtos-comm-protocol/`](docs/04-rtos-comm-protocol/README.md) — Pi↔STM32 系统级粘合剂
5. [`docs/00-chassis-odometry/`](docs/00-chassis-odometry/) — 已完成的底盘连续位姿子方案（运动学/融合/RTOS）

---

## 7. 实施进度跟踪（代码仓库）

方案文档在 `Plan/`；**固件实施进度、差距分析与 Sprint** 见 **[`Goal/`](../Goal/README.md)**（优先于 `docs/PROJECT-STATUS-SNAPSHOT.md`）。

### 7.1 实机执行器（与 Plan 分工对照）

> 拨码与接线已确认；细节见 **[`BSP/README.md`](../BSP/README.md)**。

| 节点 | 机构 | 控制 | 固件优先级 |
|------|------|------|------------|
| CAN 0x01–0x04 | 麦轮底盘 | Emm 速度环 | **P0 — 先让车转** |
| CAN 0x05 | 臂云台 | Emm 位置 | P1 |
| CAN 0x06 | 直线升降 | Emm 位置 | P1 |
| CAN 0x07 | 伸缩（备选） | 未接 | P2 |
| Servo_F | **伸缩（当前实车）** | PWM | P1（角→mm 标定） |
| Servo_M / S | 托盘 / 夹爪 | PWM | P1 |
| VL53 ×4（目标） | 防撞 | I2C1 | P1 **先 1 颗**验证 |
| LED_USR | USB 会话 | T5 | ✅ 已完成 |

**当前编码焦点**：[`Goal/PROJECT_PROGRESS.md`](../Goal/PROJECT_PROGRESS.md) §5「当前一周」①–③（CAN + BSP + T4 试转）。
