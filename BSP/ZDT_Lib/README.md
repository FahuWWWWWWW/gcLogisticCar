# ZDT_Lib

张大头 ZDT 闭环步进 CAN 协议库（移植自官方 HAL 例程）。

| 文件 | 固件 | 说明 |
|------|------|------|
| `bsp_Emm_Lib.c/h` | **Emm** | 默认使用；`S_CPOS(0x36)` 可读实时位置（视觉定位） |
| `bsp_X_Lib.c/h` | X | 保留备查；速度参数量为 0.1RPM |

工程通过 `bsp_zdt_motor.h` 的 `BSP_ZDT_USE_EMM` 选择头文件；CMake 默认仅编译 `bsp_Emm_Lib.c`。

CAN 发送统一走 `BSP/bsp_can.c` 的 `can_SendCmd()`。
