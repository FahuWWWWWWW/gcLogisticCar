# OpenOCD 复用说明

当前工程可以把 J-Link、DAPLink、ST-Link 统一复用到同一套 OpenOCD 烧录流程里。

## 复用原则

1. `target` 固定使用 `stm32f4x.cfg`。
2. `interface` 按调试器类型切换：
   - J-Link: `interface/jlink.cfg`
   - DAPLink/CMSIS-DAP: `interface/cmsis-dap.cfg`
   - ST-Link: `interface/stlink.cfg`
3. 烧录镜像默认使用 `build/Debug/gcLogisticCar.elf`。
4. 如果后续切换到 `bin`，只需要改镜像格式和地址，不需要改整套流程。

## 推荐脚本

使用 `workflow/scripts/openocd-flash.ps1`：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File workflow/scripts/openocd-flash.ps1 -Interface JLink
powershell.exe -NoProfile -ExecutionPolicy Bypass -File workflow/scripts/openocd-flash.ps1 -Interface CMSISDAP
powershell.exe -NoProfile -ExecutionPolicy Bypass -File workflow/scripts/openocd-flash.ps1 -Interface STLink
```

## 适合复用的场景

1. 板子换了探针，但芯片还是 STM32F407。
2. 你想继续复用同一个工程输出，不想为每种调试器单独维护命令。
3. 需要在 VS Code 里切换不同烧录方式，但保持同一个构建产物。
