# RTT 命令合集

本文档整理当前工程已经编译导出的 RTT / Letter-Shell 命令，适用于上板后在 J-Link RTT Viewer 中调试 DAC 输出、ADC 采样和 FFT 分析链路。

## 1. RTT 终端约定

当前工程使用 RTT 物理通道 0，并通过 SEGGER RTT Terminal ID 做虚拟终端复用：

- Terminal 0：Shell 输入/回显，主要输入命令。
- Terminal 1：大批量日志/CSV 输出，例如 `fftmagall` 全频谱导出。
- Terminal 3：ADC/FFT 周期日志，例如后台 `[FFT]`、`[ADC3]` 输出。

建议先在 Terminal 0 输入：

```text
help
cmds
```

如果命令有回显但看不到 `fftstat` 等命令输出，请确认 `tool/RTT/rtt_channel.h` 中 `RTT_LOG_OUTPUT_ENABLE` 为 `1U`。

## 2. 当前硬件链路

当前工程上电后会执行：

- `PA4 / DAC_OUT1`：DAC1 通道 1 输出波形。
- `PA1 / ADC1_IN1`：高速 FFT 采样输入，TIM8 TRGO 触发，DMA 环形采样。
- `PA2 / ADC3_IN2`：低速轮询采样输入，每 3 秒左右采样一次。
- `TIM8`：同时作为 DAC 更新触发和 ADC1 采样触发。

验证 FFT 闭环时，推荐先将 `PA4(DAC_OUT1)` 接到 `PA1(ADC1_IN1)`，并确保开发板共地。

## 3. FFT 分析命令

### `fftstat`

查看 FFT 运行状态和信号特征。

```text
fftstat
```

重点字段：

- `backend`：当前 FFT 后端。
- `fs`：采样率。
- `points`：FFT 输入点数，当前为 8192。
- `df`：频率分辨率，默认约 100Hz/bin；可用 `fftrate df50` 切到最高 50Hz/bin 分辨率。
- `frame`：8192 点对应的理论采样帧时长。
- `processed`：已处理帧数。
- `dropped`：丢帧数。
- `cost/max/period`：单帧处理耗时、最大耗时、帧间隔。
- `peak/bin`：主峰频率和主峰 bin。
- `rms/vpp`：频域估算的有效值和峰峰值。
- `wave/thd/snr/h2..h6`：波形类型、THD、SNR、谐波特征。

典型闭环验证：

```text
fftstat
```

默认 DAC 输出为 5kHz 正弦时，`peak` 应接近 `5000Hz`，`processed` 应持续增加。若处于 `df500` 默认档，5kHz 对应约第 10 个 bin；若执行 `fftrate df100`，则对应约第 50 个 bin。

### Terminal 3 周期 `[FFT]` 日志字段

后台每 ~3 秒打印一条 `[FFT] ...`，字段顺序固定（带 `dc=` 与 `code=` 的版本）：

```text
[FFT] frame=N proc=N drop=N cost=Xms max=Xms period=Xms fs=NHz df=N.NNHz/bin
      ignore=N dc=NmV(code=N) peak_bin=N peak(avg8)=NN.NHz ideal100=NN.NHz
      vrms(avg8)=NN.NmV vrms(fft)=NN.NmV err=±N.N% vpp=N.NNNV thd=N.N%
      wave=sine|square|... mag=N flag(H/F)=h/f backend=...
```

| 字段 | 含义 |
| --- | --- |
| `frame` | DMA 完成的总帧数（Full 回调累计） |
| `proc` | FFT 实际处理过的帧数 |
| `drop` | 处理来不及而被丢掉的帧数（`frame - proc - 当前在处理的`） |
| `cost / max` | 本帧 / 历史最大单帧处理耗时（ms） |
| `period` | 上一次进入 FFT 任务到本次的间隔（≈处理周期） |
| `fs / df` | 当前采样率与频率分辨率 |
| `ignore` | 峰值搜索时跳过的低频 bin 数（参见 `fftignore`） |
| **`dc=NmV(code=N)`** | **当前 FFT 帧的直流均值（PA1 上读到的电压与原始 ADC 码值），用于核对硬件连接** |
| `peak_bin` | 主峰整数 bin |
| `peak(avg8)` | 8 帧滑窗后的峰值频率（更稳，建议用于闭环判题） |
| `ideal100` | 把 `peak(avg8)` 折算到最近整数 bin 网格的"理论"频率 |
| `vrms(avg8)` | 时域 AC RMS 的 8 帧滑窗值 |
| `vrms(fft)` | 频域积分回算的 AC RMS（与时域校验） |
| `err` | `vrms(fft)` 与 `vrms(avg8)` 的相对误差 |
| `vpp` | 由主峰幅值 + 窗 coherent gain 反算的基波 Vpp |
| `thd` | 总谐波失真百分比 |
| `wave` | 启发式波形分类结果 |
| `mag` | 主峰幅值（未归一化 DFT 单边） |
| `flag(H/F)` | 上一次本任务期间观察到的 DMA 半 / 全完成中断状态 |
| `backend` | FFT 后端（`cmsis-cfft-f32` 或 `builtin-radix2-f32`） |

**快速诊断口诀**：

- `wave dc 1650` → 看 `dc≈1650mV`：**PA1 通路 OK**；偏差大说明硬件接线/上拉/负载有问题。
- `wave sine 5000 700 1650` → 看 `peak(avg8)≈5000Hz` 且 `mag` 在百万级：FFT 链路 OK。
- `drop` 持续高速增长：FFT 算不过来，先关 `fftmagall` 一类长输出，再看 `cost`。

### `fftrate`

查看或设置 FFT 采样率。

```text
fftrate
fftrate df50
fftrate df100
fftrate 819200
```

推荐档位：

- `df50`：`fs=409600Hz`，`df=50Hz/bin`，8192 点帧长约 `20.00ms`，适合精细测频。
- `df100`：`fs=819200Hz`，`df=100Hz/bin`，帧长约 `10.00ms`，适合与旧测试基线对齐。

高负载档位：

- `df200`：`fs=1.6384MHz`，可用但丢帧/THD 会明显上升，建议短时验证或确有必要时使用。
- `df500`：实测会导致系统卡死，当前固件不建议进入。

注意：该命令会尝试重配 TIM8 采样率。TIM8 当前同时服务 DAC 和 ADC1，修改采样率会同时影响波形发生和 FFT 采样。若后续必须稳定支持 4.096MHz，需要改采样架构（双 ADC/外部 ADC）和 FFT 实时处理策略，而不是只改 TIM8。

当前固件在 `fftrate` 成功后会自动同步 DAC DDS 相位增量；不再额外打印 `wave sync`，可用 `fftstat` 或示波器确认输出频率。

### `fftignore`

查看或设置峰值搜索时忽略的低频 bin 数，用于避开 DC 和极低频干扰。

```text
fftignore
fftignore 2
fftignore 5
```

默认建议保持 `2`。如果低频噪声把主峰抢走，可适当增大。

### `fftwin`

查看或设置 FFT 窗函数。

```text
fftwin
fftwin rect
fftwin hann
fftwin hamming
fftwin blackman
fftwin kaiser
fftwin gaussian
```

建议：

- `hann`：通用验证推荐。
- `rect`：相干采样验证时可用，频率必须刚好落在整数 bin 上。
- `blackman/kaiser/gaussian`：更强旁瓣抑制，但幅值和主瓣宽度会变化。

### `fftmag`

读取单个 FFT bin 幅值。

```text
fftmag <index>
```

示例：

```text
fftmag 50
```

默认 `df100` 档下，采样率 `819200Hz`、点数 `8192`，`df=100Hz/bin`，因此 5kHz 对应 bin 约为 `50`。切到 `df500` 档后，5kHz 对应 bin 约为 `10`。

### `fftmagr`

批量读取一段 FFT bin 幅值。

```text
fftmagr <start> <end> [step]
```

示例：

```text
fftmagr 45 55
fftmagr 0 200 5
```

用于观察主峰附近泄漏、谐波或噪声底。

### `fftmagall`

导出全部单边频谱幅值 CSV 到 Terminal 1。`mag` 字段不是原始 DFT 百万级幅值，而是已经按当前窗函数 coherent gain 补偿后的 **ADC 峰值码值**：

```text
mag = 2 * raw_dft_mag / (8192 * coherent_gain)
```

这样上位机不会把原始 DFT 幅值误判为 INT32 饱和，也更便于把频谱幅值换算成电压。

```text
fftmagall
```

输出格式：

```text
#FFT_MAG_CSV_BEGIN,frame=...,points=...
#fs_hz=819200,N=8192,window=hann,cg_x1e6=499939,scale_x1e9=488341,unit=adc_peak_code
#mag = raw_dft_mag * scale_x1e9 / 1e9
k,mag
0,...
1,...
...
#FFT_MAG_CSV_END
```

注意：该命令会临时把 RTT 上行设置为阻塞模式，输出 4097 个频点，期间 CPU 会被占用一段时间。建议只在需要导出频谱曲线时使用。

### `fftavg`

设置或查看 `fftmagall` 专用的频谱功率平均。该功能只影响 `fftmagall` 导出的 CSV，不影响实时 `[FFT]` 日志、`fftstat`、`fftpeaks`。

```text
fftavg
fftavg 64
fftavg 1
```

| 参数 | 含义 |
|------|------|
| 不带参数 | 查看当前平均状态 |
| `1` | 关闭平均，`fftmagall` 导出最近一帧 |
| `2..256` | 清空缓存并开始累计 N 帧功率平均 |

推荐流程：

```text
sigbase
wave sine 5000 1000 1650
fftavg 64
# 等待 fftavg 显示 state=ready，或至少 count 接近 64
fftavg
fftmagall
```

`fftmagall` 头部会增加：

```text
#avg_state=ready,avg_target=64,avg_count=64,avg_type=power
```

如果 `avg_state=collecting`，说明还没攒满目标帧数，当前导出的是已有帧数的部分平均；如果 `avg_state=off`，说明导出的是单帧频谱。

### `fftthrottle`

查看或设置 THD/SNR/谐波特征提取节流系数，控制每隔多少帧做一次全量特征计算，以降低 `cost`。

```text
fftthrottle
fftthrottle 4
fftthrottle 1
```

| 参数 | 含义 |
|------|------|
| `0` 或 `1` | 不节流，每帧全量计算（cost 最高，约 286ms） |
| `4` | 默认，每 4 帧计算一次 THD/SNR/谐波（cost 下降约 120ms） |
| `8`~`16` | 测量环境稳定时进一步降低 cost |

注意：`peak/rms/vpp` 不受节流影响，仍然每帧更新。`fftstat` 中 `throttle=N` 字段反映当前系数。

---

### `fftpeaks`

打印最近一帧的 top-5 主要峰列表，用于双音/多音信号识别。

```text
fftpeaks
fftpeaks 4
```

| 参数 | 含义 |
|------|------|
| 不带参数 | 打印当前 top-5 峰 |
| `<exclude_bins>` | 同时更新排斥窗半径（默认 4 bin = ±400Hz@df100） |

示例输出：

```text
[FFTPEAKS] frame=100 exclude=4 count=2
  [1] bin=50  freq=5000Hz  amp=707.3mV
  [2] bin=83  freq=8300Hz  amp=212.1mV
```

---

### `fftfine`

显示主峰整数 bin 粗频率与 Jacobsen 细化频率的对比，用于评估非整数 bin 信号的频率精度。

```text
fftfine
```

示例输出（12345Hz 输入，df=100Hz）：

```text
[FFTFINE] df=100.00Hz bin=123 raw=12300.0Hz fine=12345.2Hz avg8=12344.9Hz delta=+0.452bin
```

字段说明：
- `raw` = `bin × df`（未插值）
- `fine` = Jacobsen 复域估计后频率（精度 <±5Hz@df100）
- `delta` = 细化偏移量（bin 小数）

---

### `acrms`

做时域 AC RMS 与频域 RMS 的一致性校验。

```text
acrms
```

输出会包含：

- `time`：由采样时域数据估算的 AC RMS。
- `fft`：由频谱积分估算的 AC RMS。
- `diff`：两者差值和百分比。

如果误差很大，通常需要检查：直流偏置、窗函数、采样率、频谱截断、ADC 输入是否过载。

## 4. 现场工作流命令（新）

### `sigcheck`

一条命令输出现场核心摘要：当前采样率/df/cost + peak/rms/wave。

```text
sigcheck
```

典型输出：

```text
[SIGCHECK] fs=819200Hz df=100.00Hz frame=10.00ms cost=165ms period=166ms drop=250 throttle=4
[SIGCHECK] peak=5000Hz(avg=5000Hz) rms=707mV vpp=2.000V ignore=2
[SIGCHECK] wave=sine thd=0.3% snr=48dB
```

---

### `sigbase`

一键恢复稳定测量基线：`df100 + Hann 窗 + ignore=2 + throttle=4 + 同步 DDS`。

```text
sigbase
```

用于：换信号后状态混乱，想快速回到已知稳定配置。

---

### `sigfine`

一键切换到精测档：`df50 + Hann 窗 + ignore=2 + throttle=4 + 同步 DDS`。

```text
sigfine
```

df50 分辨率 50Hz/bin，采样率 409.6kHz，帧长 20ms，频率精度更高。

---

### `calstat`

打印当前校准参数快照：ADC vref、直流偏置、交流修正系数、DAC 物理限幅。

```text
calstat
```

典型输出：

```text
[CALSTAT] vref=3300mV  adc_range=0..3300mV  adc_codes=0..4095
[CALSTAT] dc_offset=1650mV  dc_trim=+0mV  ac_trim_ratio=1.001
[CALSTAT] dac_rail=0..3300mV  dac_max_vpp=3300mV  target_rms=1000mV
[CALSTAT] tip: if peak_rms drifts >5%, re-measure VDDA, update ADC3_VREF_MV in main.c
```

---

### `siglimit`

打印当前档位的有效带宽上限和推荐测量范围。

```text
siglimit
```

典型输出（df100 档）：

```text
[SIGLIMIT] fs=819200Hz  df=100.00Hz/bin  frame=10.00ms  points=8192
[SIGLIMIT] nyquist=409600Hz  rec_max=204800Hz(fs/4)  min_meas=300.00Hz  min_sep=200.00Hz
[SIGLIMIT] rms_input_range=0..3300mV  vpp_max=3300mV  ignore_bins=2
[SIGLIMIT] WARN: at df100 ADC runs near 12-bit reliable limit; amplitude accuracy may degrade above 80kHz
```

---

### `highrate`

打印高采样率架构选项摘要（详细方案见 `高采样率架构方案.md`）。

```text
highrate
```

---

## 5. DAC 波形命令（原第4节）

### `wave`

设置 DAC 输出波形。

```text
wave dc <dc_mv>
wave <sine|square|triangle|saw> <freq_hz> <vrms_mv> <dc_mv> [duty]
```

示例：

```text
wave dc 1650
wave sine 5000 1000 1650
wave square 1000 700 1650 500
wave triangle 2000 500 1650
wave saw 1000 500 1650
```

参数说明：

- `dc_mv`：直流偏置或 DC 输出电压，单位 mV。
- `freq_hz`：目标频率，单位 Hz。
- `vrms_mv`：交流分量有效值，单位 mV。
- `duty`：方波占空比，单位千分比，`500` 表示 50%。

注意：当前 DAC 是 0~3.3V 单端输出，建议使用 `1650mV` 作为虚地偏置，避免波形削顶。

## 5. 扫频命令

### `sweep status`

查看扫频状态。

```text
sweep status
```

### `sweep stop`

停止当前扫频。

```text
sweep stop
```

### `sweep start`

线性扫频。

```text
sweep start <wave> <f_start> <f_stop> <f_step> [step_ms] [vrms_mv] [dc_mv] [duty]
```

示例：

```text
sweep start sine 1000 10000 500 200 700 1650
sweep start square 1000 5000 250 200 500 1650 500
```

### `sweep log`

对数扫频。

```text
sweep log <wave> <f_start> <f_stop> <log_points> [step_ms] [vrms_mv] [dc_mv] [duty]
```

示例：

```text
sweep log sine 100 100000 50 200 700 1650
```

说明：

- `wave` 支持 `sine|square|triangle|saw`。
- `step_ms` 默认 `100`。
- `vrms_mv` 默认 `700`。
- `dc_mv` 默认 `1650`。
- `duty` 默认 `500`。
- 扫频会占用波形发生器；手动执行 `wave ...` 会先停止活动扫频。

## 6. Letter-Shell 基础命令

这些命令来自 Letter-Shell 内核，当前工程会随 `shell.c` 编译进固件：

```text
help
help <cmd>
cmds
clear
```

可能存在但通常不常用：

```text
users
vars
keys
setVar
```

说明：

- `help`：显示帮助。
- `help <cmd>`：查看单条命令帮助。
- `cmds`：列出所有已导出命令。
- `clear`：清屏。

## 7. 推荐验证流程

### 7.1 DAC 到 ADC1 的 FFT 闭环

硬件连接：

```text
PA4(DAC_OUT1) -> PA1(ADC1_IN1)
GND -> GND
```

RTT 命令：

```text
wave sine 5000 1000 1650
fftstat
fftmag 50
fftmagr 45 55
acrms
```

期望现象：

- `fftstat` 的 `peak` 接近 `5000Hz`。
- `processed` 持续增加。
- `dropped` 不应快速增长。
- `wave` 应接近 `sine`。
- `fftmag 50` 附近幅值应明显高于周边 bin。

### 7.2 查看完整频谱

```text
fftmagall
```

在 Terminal 1 保存 CSV 段落，用于后续画频谱图或分析谐波。

### 7.3 切换窗函数观察泄漏

```text
fftwin hann
fftstat
fftmagr 40 60
fftwin rect
fftstat
fftmagr 40 60
```

如果信号频率不是整数 bin，`rect` 下会看到更明显的频谱泄漏。

## 8. 常见问题

### 输入命令没有输出

先确认：

```text
help
cmds
```

如果 Shell 回显正常但应用命令没有日志，检查 `RTT_LOG_OUTPUT_ENABLE` 是否为 `1U`。

### `fftstat` 的 `peak` 不接近设定频率

检查：

- `PA4` 是否真的接到 `PA1`。
- 是否共地。
- DAC 输出是否削顶。
- 当前 `fftrate` 是否仍为预期采样率。
- `fftignore` 是否设得过大。
- 是否处于扫频状态。

### `dropped` 快速增长

说明 FFT 处理赶不上采样帧率或 RTT 输出过多。可先减少高频日志、避免连续执行 `fftmagall`，再观察 `cost/max/period`。

### 波形幅值不准

检查：

- VDDA/DAC 参考是否接近 3.3V。
- `APP_WAVE_AC_VRMS_TRIM_RATIO` 是否需要标定。
- 输入是否超过 ADC 0~3.3V 范围。
- 外围电路是否有分压、滤波或负载过重。
