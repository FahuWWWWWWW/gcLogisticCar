# 团队开发工作流指南

> **适用**：`gcLogisticCar` 及同结构的 STM32 + FreeRTOS + 树莓派/PC 主机 + CMake/workflow 工程。  
> **远程**：GitLab（示例：<https://gitlab.com/fahuwwwwwww-2027gc/FahuWWWWWWW-logistic-car>）  
> **工具**：Cursor / VS Code + **GitLens**（本地 Git）+ **GitLab 扩展**（看 MR）+ 内置「源代码管理」  
> **看不懂 MR / Runner？** 先看下面 [**§0 术语白话**](#0-术语白话小白向)。

---

## 0. 术语白话（小白向）

本节用**比赛队 + 嵌入式**场景解释 GitLab 常见词。不必背英文，先建立「像什么」的画面即可。

### 0.1 一张总图：代码放在哪、谁检查

```text
你的电脑（Cursor）                    GitLab 网站（云端仓库）
┌─────────────────────┐              ┌──────────────────────────┐
│ 工作区：改 .c / .py  │   push       │ 远程仓库 origin           │
│ 本地 Git 记每次提交   │ ──────────►  │ 大家都能 clone / pull     │
│ validate.ps1 烧板验证 │              │ MR = 「请队长合并我的分支」 │
└─────────────────────┘              └──────────────────────────┘
        ▲                                        │
        │         pull（把别人已合并的 main 拉下来）│
        └────────────────────────────────────────┘
```

**本团队**：质量检查主要在**你电脑上**跑 `validate.ps1`；**不用** GitLab 云端的 Runner 自动编译（见 [§9](#9-ci--runner-策略本团队不使用-shared-runner)）。

---

### 0.2 Git 相关（版本管理本身）

| 术语 | 白话理解 | 在本项目里 |
|------|----------|------------|
| **Git** | 给整个工程文件夹做的「时光机 + 修改记录本」 | 根目录有 `.git` 隐藏文件夹 |
| **仓库 / Repository** | 被 Git 管理的那一个项目文件夹 | `gcLogisticCar/` 整个目录 |
| **提交 / Commit** | 拍一张快照并写一句说明：「我改了什么、为什么」 | `git commit -m "fix(T5): …"` |
| **分支 / Branch** | 从主线上分出去的一条平行时间线，方便各自改代码不互相踩 | `main`、`feature/T5-led` |
| **main** | 全队默认的「正式版」分支，能烧、能比赛的集成分支 | 合并目标通常是 `main` |
| **远程 / Remote** | 放在网上的那份仓库副本，名字常叫 `origin` | GitLab 上的 logistic-car 项目 |
| **推送 / Push** | 把你本机的新提交上传到 GitLab | `git push` |
| **拉取 / Pull** | 把 GitLab 上别人已合并的更新下载到本机 | 合并 MR 后你要 `git pull` |
| **克隆 / Clone** | 第一次把远程仓库整包下载到电脑 | 新队友入门第一步 |
| **.gitignore** | 告诉 Git「这些文件不要上传」的名单 | `build/`、`Logkeeper/` 不进库 |

**类比**：Git ≈ 全队共用一本**带目录的实验记录本**；每次 commit 是**贴一页「今日改动摘要」**；分支 ≈ 每人先在自己的**草稿纸**上写，写稳了再抄进**正本（main）**。

---

### 0.3 GitLab 相关（网站 + 协作）

| 术语 | 白话理解 | 在本项目里 |
|------|----------|------------|
| **GitLab** | 托管 Git 仓库的网站（类似「带审批功能的网盘 + 代码历史」） | gitlab.com 上你们组的项目 |
| **MR / Merge Request** | **合并请求**：「我这条分支改完了，请审查后合进 main」 | 在 GitLab 网页或扩展里点 Create MR |
| **合并 / Merge** | 审查通过后，把你的分支改动正式写进 `main` | 队长或审查人点 Merge |
| **审查 / Review** | 队友看 diff、问问题、要求补测 | MR 评论区 + 本地再跑 validate |
| **保护分支** | 设置 `main` 不能直接 push，必须走 MR | 建议在 GitLab 项目里开启 |
| **Issue** | 任务单 / Bug 单（可选） | 「T6 抓取超时」可开 Issue 跟踪 |

**MR 和直接 push 的区别**：

```text
❌ 直接 push 到 main：像没经队长检查就把稿子塞进正本，容易把全队代码搞挂。
✅ 先 push 到 feature 分支 → 开 MR → 审查 + 本地验证 PASS → 再 Merge 到 main。
```

**MR 描述里建议写什么**（本团队无云端 CI，靠文字证明）：

- 改了哪些目录（如 `Task/T5_Comm`）
- 本机跑的命令：`validate.ps1 -Profile pi-host-usb -ComPort COM15`
- 结果：PASS / FAIL；FAIL 则先别合并
- 若排障过：链接 `Task/.../QA/xxx.md`

---

### 0.4 CI / Pipeline / Runner（容易晕的一组）

这三个词经常一起出现，可以想成**「自动批改作业的流水线」**——但本团队**不用云端那条线**。

| 术语 | 白话理解 | 本团队 |
|------|----------|--------|
| **CI**（Continuous Integration） | 每次有人 push，自动跑一遍「编译/测试」检查有没有明显错误 | **不靠 GitLab CI**；靠每人本地 `validate.ps1` |
| **Pipeline**（流水线） | CI 里按顺序执行的多道工序（例如：安装依赖 → 编译 → 跑测试） | 可不配置；网页上 Pipeline 为空是正常的 |
| **Runner**（执行器） | **真正干活的机器**：在云上或实验室某台电脑上执行 Pipeline 里的命令 | **不使用 Shared Runner** |
| **Shared Runner** | GitLab 提供的**公共打工电脑**，多项目共用，适合纯软件编译 | **我们不用**（也接不了你们的 J-Link） |
| **Self-hosted Runner** | 你们自己注册的一台电脑当打工仔 | 以后可选；当前不必 |

**和 `validate.ps1` 的关系**（最重要）：

```text
GitLab Pipeline（云端 Runner）     vs     workflow/validate.ps1（本机）
─────────────────────────────            ────────────────────────────────
在 GitLab 服务器上跑 cmake              在你电脑上：编译 → 烧录 → USB 测 → RTT
看不到你的 STM32 板子                    能接 J-Link、COM 口
本团队：不启用                           本团队：这才是「真正的准入考试」
```

所以：**没有 Pipeline 绿灯 ≠ 不能合并**；你们用 **MR + 本机 validate PASS** 代替。

---

### 0.5 Cursor 里三个名字（GitLens / 源代码管理 / GitLab 扩展）

| 工具 | 干什么 | 什么时候用 |
|------|--------|------------|
| **源代码管理**（左侧分支图标） | 暂存、提交、推送、拉取 | 每天改完代码要 upload 时 |
| **GitLens** | 看某行谁改的、文件历史、对比两次提交 | 查「这行为啥这样写」、 blame |
| **GitLab 扩展** | 在编辑器里看 MR、Issue、跳转 GitLab 网页 | 开 MR、看审查评论 |

三者**不重复**：提交用源代码管理；查历史用 GitLens；走审批流程用 GitLab 扩展。

---

### 0.6 和本指南其它章节的对应

| 你想做的事 | 先看术语 | 再看章节 |
|------------|----------|----------|
| 第一次加入仓库 | Clone、Pull、`.gitignore` | §3.2、[§8](#8-新外设--子项目接入清单) |
| 自己改一块功能 | Branch、Commit、Push | §3、§4 |
| 交给队长合并 | MR、Review、Merge | §3.3、§5 |
| 为什么不用 Runner | Pipeline、Shared Runner | §9 |
| 烧板怎么算过关 | `validate.ps1`（不是 Pipeline） | §4.3、workflow README |

---

## 1. 一条结论（怎么协作）

| 层级 | 做什么 | 用什么 |
|------|--------|--------|
| 需求与方案 | 赛规、架构、接口 | `Plan/` |
| 固件业务 | 按 CubeMX 任务分模块 | `Task/T{N}_*/` |
| 主机/联调 | 协议脚本、手测说明 | `Hostcode/<模块>/` |
| 准入验证 | 编译→烧录→主机测→RTT | `workflow/scripts/validate.ps1` |
| 知识沉淀 | 排障并 PASS 后写报告 | `Task/*/QA/` |
| 版本协作 | 分支 + MR，保护 `main` | GitLab |

**日常闭环**：`Plan 对齐 → 分支开发 → validate PASS → QA 归档（若排障）→ MR 合并 → main 可烧录发布`。

---

## 2. 仓库地图（谁改哪里）

```text
gcLogisticCar/
├── Plan/                 # 方案与赛规（产品/算法/机械共识）
├── Task/                 # ★ 固件业务（按 T1…T9 分责）
│   └── T{N}_*/QA/        # 该任务联调问题库
├── Hostcode/             # 树莓派/PC 侧脚本与验证文档
├── workflow/             # Profile 驱动的自动化验证
├── Core/ Drivers/ USB_DEVICE/ Middlewares/   # CubeMX 生成区（慎改）
├── Tool/                 # 第三方库（勿留嵌套 .git）
├── .vscode/              # 共享 tasks/launch；settings.json 本机忽略
├── Logkeeper/            # 验证日志（gitignore，本地留存）
└── build/                # 构建产物（gitignore）
```

| 角色建议 | 主目录 | 说明 |
|----------|--------|------|
| 底盘/里程计 | T2/T3/T4 | 与 `Plan/docs/01`、`00-chassis` 对齐 |
| 通讯/协议 | T5 + `Hostcode/Comm` | 改响应见 `pi_protocol_dispatch.c` |
| 机械臂/路径 | T6/T7 | 与 Plan §3 对齐 |
| 显示/看门狗 | T8/T9 | 辅助与可靠性 |
| 集成/CI | `workflow/profiles` | 新增外设先加 Profile |
| 队长/架构 | `Plan/`、`Task/README.md` | 接口与任务边界 |

---

## 3. Git / GitLab 协作流

### 3.1 分支策略（推荐）

```text
main          ← 可烧录、validate 过的集成分支（受保护）
  └── feature/T5-comm-led-timeout
  └── fix/T4-chassis-pid
  └── host/lidar-smoke-script
```

| 规则 | 说明 |
|------|------|
| 不在 `main` 上直接堆实验 | 开 `feature/*` 或 `fix/*` |
| MR 合并前 | 至少相关 Profile **PASS**（或 MR 描述里写清手测项） |
| 提交信息 | 写「为什么」：`fix(T5): unify host session tick with FreeRTOS` |
| 大文件 | 勿提交 `build/`、`*.elf`、`Logkeeper/`（见 `.gitignore`） |

### 3.2 成员日常命令

```powershell
cd <工程根目录>
git fetch origin
git checkout main
git pull

git checkout -b feature/你的模块-简述
# … 改代码、验证 …
git add -A
git status   # 确认无 build/Logkeeper 误入
git commit -m "feat(T6): add grasp state machine stub"
git push -u origin feature/你的模块-简述
```

在 GitLab 创建 **Merge Request** → 指定审查人 → 通过后合并到 `main`。

### 3.3 Cursor 里三个入口别混

- **源代码管理**：`add / commit / push`（主入口）
- **GitLens**：历史、Blame、对比（只读增强）
- **GitLab 扩展**：MR、Issue、Pipeline 状态（平台协作）

### 3.4 克隆新仓库 / 新车队项目

1. GitLab 建项目 → `git clone` 或 `git remote add origin <url>`
2. 复制本仓 `.gitignore`（按项目改 `Logkeeper`、预设名）
3. 每人本地保留自己的 `.vscode/settings.json`（路径、J-Link、OpenOCD）
4. 第三方库若以 `git clone` 放入 `Tool/`，**删除子目录 `.git`** 再提交（避免 submodule 误用）

---

## 4. 单功能开发闭环（固件 + 主机）

```mermaid
flowchart LR
  A[Plan/任务 README 对齐] --> B[Task 或 Hostcode 改代码]
  B --> C[CMake 编译]
  C --> D[烧录 ELF]
  D --> E[validate.ps1 或手测]
  E -->|FAIL| F[RTT / Logkeeper / QA 排查]
  F --> B
  E -->|PASS| G{曾排障?}
  G -->|是| H[写 Task/QA 报告]
  G -->|否| I[commit + push + MR]
  H --> I
```

### 4.1 改 STM32 业务

1. 只改对应 **`Task/T{N}_*/`**（及 CMake 列出的额外 `.c`）
2. **CubeMX 重生成** 后：检查 `freertos.c` 的 `USER CODE` 仍调用 `T*_Task()`；新文件加入 `CMakeLists.txt`
3. 编译：`cmake --preset Debug` 或 VS Code 任务 / `workflow/scripts/build.ps1`
4. 烧录：J-Link → `flash.ps1`；ST-Link/DAP → OpenOCD 路径

### 4.2 改树莓派 / PC 主机

1. 先读 [`Hostcode/HOST_VERIFICATION_GUIDE.md`](Hostcode/HOST_VERIFICATION_GUIDE.md)
2. 在 `Hostcode/<模块>/` 写 `VERIFICATION.md` + 脚本（退出码 0 = 通过）
3. 复制 [`workflow/profiles/profile.template.json`](workflow/profiles/profile.template.json) → 新 Profile
4. 运行：`.\workflow\scripts\validate.ps1 -Profile <id> -ComPort COMx`

### 4.3 验证命令速查

| 场景 | 命令 |
|------|------|
| 默认 USB 协议 | `.\workflow\scripts\validate.ps1` |
| Hostcode 6/6 | `.\workflow\scripts\validate.ps1 -Profile pi-host-usb -ComPort COM15` |
| CAN 台架（J-Link RTT） | `.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink` |
| CAN 现场（无线 DAP + OpenOCD RTT） | `.\workflow\scripts\validate.ps1 -Profile can-smoke-field -Probe DAPLink` |
| 仅启动冒烟 | `.\workflow\scripts\validate.ps1 -Profile boot-smoke` |
| 已编译跳过构建 | `.\workflow\scripts\validate.ps1 -SkipBuild`（**仅当 ELF 已是最新**） |
| DAP / 观测下一步 | [`workflow/docs/NEXT_STEPS.md`](workflow/docs/NEXT_STEPS.md) |
| 手测 | `Hostcode/Comm/MANUAL_TEST.md` |

报告：`Logkeeper/verify-*.txt`（本地，不进 Git）。

---

## 5. 合并准入（Definition of Done）

合并到 `main` 前，MR 描述中应能回答：

| 检查项 | 要求 |
|--------|------|
| 影响模块 | 列出 `Task/T*`、`Hostcode/*`、`USB_DEVICE` 等 |
| 构建 | Debug 预设编译无 error |
| 烧录 | 目标板可启动，无 HardFault 循环 |
| 验证 | 相关 `validate.ps1 -Profile …` **PASS**，或等价手测清单已勾选 |
| 回归 | 未破坏已有 Profile（通讯改动的至少跑 `pi-host-usb`） |
| 排障记录 | 若曾 FAIL 再 PASS → 链接 `Task/*/QA/*.md` |
| CubeMX | 若动 `.ioc`，注明重生成步骤与 `freertos.c` 检查结果 |

---

## 6. QA 知识库（团队记忆）

规范全文：[`Task/QA_WORKFLOW.md`](Task/QA_WORKFLOW.md)

**何时写**：验证 PASS，且过程中出现过故障并已定位。

**写哪里**：`Task/T{N}_{Name}/QA/YYYYMMDD-slug.md` + 更新该目录 `QA/README.md`。

**禁止**：只在微信群/聊天里说完不落地。

---

## 7. CubeMX 与「安全区」约定

| 区域 | 团队规则 |
|------|----------|
| `Core/Src/freertos.c` | 仅 `USER CODE`：一行 `T*_Task(argument);` + `T5_Comm_PlatformInit()` |
| `Task/` | 业务主战场 |
| `USB_DEVICE/`、`Drivers/` | 通讯/驱动改动需 T5 或硬件负责人 Review |
| `gcLogisticCar.ioc` | 引脚/USB/时钟变更必须 MR 说明，合并后全员重新编译 |

---

## 8. 新外设 / 子项目接入清单

复制到新比赛仓库时，按顺序做：

1. [ ] `Plan/` 或顶层 README 写赛规与接口
2. [ ] CubeMX 工程 + `Task/T1…Tn` 目录与 `tasks_port.h`
3. [ ] 根 `CMakeLists.txt` 注册 Task 源文件
4. [ ] `Hostcode/<模块>/VERIFICATION.md` + 测试脚本
5. [ ] `workflow/profiles/<id>.json` + `validate.ps1 -ListProfiles` 可见
6. [ ] `.gitignore` 排除 `build/`、`Logkeeper/`
7. [ ] GitLab：保护 `main`、要求 MR（本团队不配置 Shared Runner / 云端 CI）
8. [ ] 本指南链接进 `TEAM_DEVELOPMENT_GUIDE.md`（改远程 URL）

---

## 9. CI / Runner 策略（本团队：不使用 Shared Runner）

本团队 **不启用 GitLab Shared Runner**，也不在云端跑带硬件的流水线。版本质量靠 **本地 + MR 人工准入**。

| 项目 | 做法 |
|------|------|
| GitLab 用途 | 代码托管、分支、MR 审查、Issue；**不依赖 Pipeline 绿灯** |
| 编译 / 烧录 / 协议 | 提交者本机：`cmake --build` + `workflow/scripts/validate.ps1` |
| MR 合并依据 | 审查人确认：相关 Profile **PASS**（或手测清单），必要时附 `Logkeeper/verify-*.txt` 路径或截图 |
| `.gitlab-ci.yml` | **可不建**；若误建且触发失败，在项目 **Settings → CI/CD → Runners** 关闭 Shared Runner 或删除该文件 |

```text
push →（无云端 CI）→ 开 MR → 作者说明验证命令与结果 → 审查人本地可复现 → 合并 main
```

日后若实验室有常开 Windows/Linux 机，可再注册 **Self-hosted Runner**（仅编译、仍不烧录），与 Shared Runner 无关；当前阶段不必配置。

---

## 10. 环境与分工建议

| 项目 | 建议 |
|------|------|
| 探针 | 团队统一 J-Link 或 ST-Link 文档；Profile 里 `requires_probe` 写清 |
| COM 口 | Profile 用 `-ComPort` 参数，不写死到 Git |
| Python | `Hostcode/Comm/requirements.txt`，Pi 上 `pip install -r` |
| 路径 | `workflow/profiles/*.json` 里 J-Link 路径可保留模板，每人本地 override 用环境变量或本地 json（**勿提交含密码文件**） |

---

## 11. 相关文档索引

| 文档 | 用途 |
|------|------|
| 本文 §0 | Git / MR / Runner 术语白话 |
| [Plan/README.md](Plan/README.md) | 赛规与技术方案总索引 |
| [Task/README.md](Task/README.md) | 任务模块与 CubeMX 约定 |
| [workflow/README.md](workflow/README.md) | 自动化验证框架 |
| [workflow/docs/NEXT_STEPS.md](workflow/docs/NEXT_STEPS.md) | 无线 DAP / RTT 下一步（跟车复测、M3） |
| [workflow/docs/OBSERVABILITY_JLINK_RTT_VS_DAP_SERIAL.md](workflow/docs/OBSERVABILITY_JLINK_RTT_VS_DAP_SERIAL.md) | J-Link / DAP / 串口观测选型 |
| [Hostcode/HOST_VERIFICATION_GUIDE.md](Hostcode/HOST_VERIFICATION_GUIDE.md) | 主机侧验证设计 |
| [Hostcode/Comm/STM32_COMM_FLOW.md](Hostcode/Comm/STM32_COMM_FLOW.md) | USB/协议数据流 |
| [Task/QA_WORKFLOW.md](Task/QA_WORKFLOW.md) | QA 归档规范 |
| [Task/T5_Comm/QA/](Task/T5_Comm/QA/) | 通讯类问题示例 |

---

## 12. 常见问题

**Q：validate PASS 但车上行为不对？**  
A：检查是否 `-SkipBuild` 未烧新 ELF；对照 `Hostcode/.../VERIFICATION.md` 是否覆盖了真实比赛路径。

**Q：两人同时改 `freertos.c`？**  
A：尽量只改各自 Task 目录；CubeMX 合并由一人执行并广播「ioc 已更新」。

**Q：换电脑克隆后编译失败？**  
A：安装 Cube CLT / arm-none-eabi-gcc，配置本地 `.vscode/settings.json`  toolchain 路径。

**Q：GitLab Pipeline / Shared Runner？**  
A：本团队 **不用** Shared Runner。不要指望 MR 上自动编译；合并前作者/审查人在本机跑 `validate.ps1` 并在 MR 中写明 Profile 与结果。带板验证始终在本地完成。

---

*文档版本：与 gcLogisticCar 仓库结构同步；扩展新 Profile 或新 Task 时请同步更新本节索引。*
