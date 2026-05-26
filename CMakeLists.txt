cmake_minimum_required(VERSION 3.22)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

set(CMAKE_PROJECT_NAME gcLogisticCar)
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

enable_language(C ASM)

add_executable(${CMAKE_PROJECT_NAME})
add_subdirectory(cmake/stm32cubemx)

target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE)

# ---------- Task 模块（目录名 = 主文件名 = CubeMX 任务名）----------
set(GC_TASK_MODULES
    T9_Watchdog
    T1_IMU_Rx
    T2_Encoder_Rx
    T3_Odometry
    T4_Chassis_Ctrl
    T5_Comm
    T6_Arm_Ctrl
    T7_Path_Exec
    T8_Display
)

set(GC_TASK_SOURCES "")
set(GC_TASK_INCLUDE_DIRS Task)

foreach(MOD ${GC_TASK_MODULES})
    list(APPEND GC_TASK_SOURCES Task/${MOD}/${MOD}.c)
    list(APPEND GC_TASK_INCLUDE_DIRS Task/${MOD})
endforeach()

set(GC_TASK_EXTRA_SOURCES
    Task/T5_Comm/usb_cdc_interface.c
    Task/T5_Comm/comm_led.c
    Task/T5_Comm/pi_protocol/pi_protocol.c
    Task/T5_Comm/pi_protocol/pi_protocol_dispatch.c
)

list(APPEND GC_TASK_INCLUDE_DIRS Task/T5_Comm/pi_protocol)

# ---------- BSP 模块（P0：CAN + X_V2 步进电机驱动 + IMU + RingBuffer）----------
set(GC_BSP_SOURCES
    BSP/bsp_can.c
    BSP/X_V2/X_V2.c            # 完整的 X_V2 协议实现（推荐）
    BSP/bsp_ringbuffer.c       # 环形缓冲区封装（基于 lwrb）
    BSP/bsp_imu.c              # HWT101CT 陀螺仪驱动
    BSP/bsp_delay.c            # 调度器感知延时辅助
    BSP/bsp_i2c.c              # I2C / INA219 驱动
    BSP/bsp_fifo.c             # 旧版 FIFO（兼容保留）
    BSP/bsp_led.c              # LED 指示灯
    BSP/bsp_servo.c            # 舵机控制
)

set(GC_BSP_INCLUDE_DIRS
    BSP
    BSP/X_V2
    Tool/RingBuffer/lwrb/src/include
)

target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    Tool/RTT/SEGGER_RTT.c
    Tool/RTT/SEGGER_RTT_printf.c
    Tool/RingBuffer/lwrb/src/lwrb/lwrb.c
    ${GC_TASK_SOURCES}
    ${GC_TASK_EXTRA_SOURCES}
    ${GC_BSP_SOURCES}
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    Tool/RTT
    ${GC_TASK_INCLUDE_DIRS}
    ${GC_BSP_INCLUDE_DIRS}
)

target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE)

list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
)
