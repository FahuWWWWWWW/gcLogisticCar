# 07 · 偏摆臂系统标定指南（现场快速标定）

> **实操手册** · 赛前30秒调试期必做项目
> 目标：建立圆环映射表，确保±1mm精度

---

## 7.1 标定流程总览

```
[步骤1] 底盘粗到位（里程计）
   ↓
[步骤2] 视觉扫描3圆环（建立映射表）
   ↓
[步骤3] 逐个验证（IK计算+实际移动）
   ↓
[步骤4] 保存配置（写入STM32 Flash）
```

**总耗时**：< 20s（赛前30s调试期内完成）

---

## 7.2 步骤1：底盘粗到位

### 7.2.1 手动标定暂存区中心坐标

**工具**：卷尺 + 场地图纸

```
暂存区尺寸：580mm × 150mm
中心坐标（世界系）：
    X_center = 场地X坐标（根据抽签位置）
    Y_center = 场地Y坐标
    
示例（假设暂存区在场地右上角）：
    X_center = 1800 mm
    Y_center = 1200 mm
```

### 7.2.2 底盘移动到中心

```c
/* STM32端：粗到位命令 */
void Move_To_Storage_Center(void)
{
    float X_target = 1800.0f;  // 根据现场标定
    float Y_target = 1200.0f;
    float theta_target = 0.0f;  // 朝向暂存区
    
    // 发送巡航命令
    Chassis_CruiseTo(X_target, Y_target, theta_target, 0.3f);
    
    // 等待到位（±50mm）
    while (!Chassis_IsAtPosition(50.0f)) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
```

---

## 7.3 步骤2：视觉扫描3圆环

### 7.3.1 树莓派相机拍摄

```python
# Pi端：圆环检测与映射
import cv2
import numpy as np

def calibrate_rings():
    # 1. 拍摄暂存区全景
    img = camera.capture()
    gray = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY)
    
    # 2. 检测所有圆环
    circles = cv2.HoughCircles(
        gray, cv2.HOUGH_GRADIENT, dp=1.2,
        minDist=50, param1=120, param2=18,
        minRadius=20, maxRadius=100
    )
    
    # 3. 按半径聚类（同心圆）
    groups = cluster_concentric_circles(circles)
    
    # 4. 识别圆环编号（OCR数字1/2/3）
    ring_map = {}
    for group in groups:
        center_px = group['center']  # (u, v)
        ring_id = recognize_digit(img, center_px)
        
        # 像素坐标 → 车体系坐标
        x_body, y_body = pixel_to_body(center_px)
        
        ring_map[ring_id] = {
            'x_body': x_body,
            'y_body': y_body,
            'center_px': center_px
        }
    
    return ring_map
```

### 7.3.2 像素坐标转车体系

```python
def pixel_to_body(u, v):
    """
    相机参数（标定值）：
        f = 3.04 mm（焦距）
        Z = 250 mm（相机到圆环面距离）
        (u0, v0) = (320, 240)（图像中心）
    """
    f = 0.00304  # m
    Z = 0.250    # m
    u0, v0 = 320, 240
    
    # 像素 → 归一化平面
    x_norm = (u - u0) / (f / pixel_size)
    y_norm = (v - v0) / (f / pixel_size)
    
    # 归一化平面 → 车体系（相机朝下）
    x_body = Z * y_norm  # 注意坐标系转换
    y_body = -Z * x_norm
    
    return x_body, y_body
```

---

## 7.4 步骤3：IK计算与验证

### 7.4.1 计算关节角度

```python
def compute_joint_angles(ring_map):
    """
    根据圆环位置计算偏摆臂关节角度
    """
    for ring_id, pos in ring_map.items():
        x, y = pos['x_body'], pos['y_body']
        
        # 逆运动学（见06文档公式6.2）
        theta_yaw = np.arctan2(y, x)
        L_ext = np.sqrt(x**2 + y**2)
        
        # 约束检查
        if abs(L_ext) > 200:
            print(f"警告：圆环{ring_id}超出伸缩范围！")
        if abs(theta_yaw) > np.deg2rad(90):
            print(f"警告：圆环{ring_id}超出旋转范围！")
        
        # 保存到映射表
        ring_map[ring_id]['theta_yaw'] = theta_yaw
        ring_map[ring_id]['L_ext'] = L_ext
    
    return ring_map
```

### 7.4.2 实际移动验证

```c
/* STM32端：验证每个圆环 */
void Verify_Ring_Calibration(uint8_t ring_id)
{
    RingMap_t* ring = &g_ring_map[ring_id - 1];
    
    // 移动到目标位置
    Yaw_MoveTo(ring->theta_yaw);
    Extension_MoveTo(ring->L_ext);
    
    // 等待到位
    while (!Yaw_IsAtPosition() || !Extension_IsAtPosition()) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    // 请求Pi验证（拍照检查是否对准圆心）
    Send_To_Pi("VERIFY_RING", ring_id);
    
    // 等待Pi回复（误差应<5mm）
    float error_mm = Wait_For_Pi_Response();
    if (error_mm < 5.0f) {
        printf("圆环%d标定成功，误差%.2fmm\n", ring_id, error_mm);
    } else {
        printf("圆环%d标定失败，误差%.2fmm\n", ring_id, error_mm);
    }
}
```

---

## 7.5 步骤4：保存配置

### 7.5.1 写入STM32 Flash

```c
/* 保存到Flash（掉电不丢失） */
#include "stm32f4xx_hal_flash.h"

#define FLASH_ADDR_RING_MAP  0x080E0000  // 扇区11

void Save_Ring_Map_To_Flash(void)
{
    HAL_FLASH_Unlock();
    
    // 擦除扇区
    FLASH_EraseInitTypeDef erase;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = FLASH_SECTOR_11;
    erase.NbSectors = 1;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    
    uint32_t error;
    HAL_FLASHEx_Erase(&erase, &error);
    
    // 写入数据
    uint32_t addr = FLASH_ADDR_RING_MAP;
    uint32_t* data = (uint32_t*)g_ring_map;
    for (int i = 0; i < sizeof(g_ring_map)/4; i++) {
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr, data[i]);
        addr += 4;
    }
    
    HAL_FLASH_Lock();
    printf("圆环映射表已保存到Flash\n");
}
```

### 7.5.2 开机自动加载

```c
/* 启动时从Flash加载 */
void Load_Ring_Map_From_Flash(void)
{
    uint32_t* flash_data = (uint32_t*)FLASH_ADDR_RING_MAP;
    
    // 检查魔数（验证数据有效性）
    if (flash_data[0] == 0xDEADBEEF) {
        memcpy(g_ring_map, flash_data + 1, sizeof(g_ring_map));
        printf("从Flash加载圆环映射表成功\n");
    } else {
        printf("Flash无有效数据，使用默认值\n");
        // 使用默认映射表
        g_ring_map[0] = (RingMap_t){1, -10.0f, -193.0f, -0.26f, 193.3f};
        g_ring_map[1] = (RingMap_t){2,   0.0f,    0.0f,  0.00f,   0.0f};
        g_ring_map[2] = (RingMap_t){3,  10.0f,  193.0f,  0.26f, 193.3f};
    }
}
```

---

## 7.6 快速标定脚本（赛前30s）

```python
# Pi端：一键标定脚本
def quick_calibration():
    print("=== 开始快速标定 ===")
    
    # 1. 底盘粗到位（5s）
    print("[1/4] 底盘移动到暂存区中心...")
    stm32.send_command("MOVE_TO_STORAGE_CENTER")
    time.sleep(5)
    
    # 2. 视觉扫描（3s）
    print("[2/4] 视觉扫描3个圆环...")
    ring_map = calibrate_rings()
    print(f"检测到{len(ring_map)}个圆环")
    
    # 3. IK计算（<1s）
    print("[3/4] 计算关节角度...")
    ring_map = compute_joint_angles(ring_map)
    
    # 4. 发送到STM32并保存（2s）
    print("[4/4] 保存配置...")
    for ring_id, data in ring_map.items():
        stm32.send_ring_config(ring_id, data)
    stm32.send_command("SAVE_TO_FLASH")
    
    print("=== 标定完成！总耗时<15s ===")
    return ring_map
```

---

## 7.7 故障排查

| 问题 | 原因 | 解决 |
| --- | --- | --- |
| 检测不到3个圆环 | 光照/遮挡 | 调整相机高度，补光 |
| IK计算超出范围 | 底盘位置偏差>50mm | 重新粗到位 |
| 验证误差>5mm | 挠度/标定误差 | IBVS兜底，可接受 |
| Flash写入失败 | 扇区保护 | 检查HAL_FLASH_Unlock |

---

下一步：返回 [`README.md`](../README.md) 查看完整系统集成流程。
