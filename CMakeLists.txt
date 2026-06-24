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
    T10_GM65_Scan
)

set(GC_TASK_SOURCES "")
set(GC_TASK_INCLUDE_DIRS Task Task/include)

foreach(MOD ${GC_TASK_MODULES})
    list(APPEND GC_TASK_SOURCES Task/${MOD}/${MOD}.c)
    list(APPEND GC_TASK_INCLUDE_DIRS Task/${MOD})
endforeach()

set(GC_TASK_EXTRA_SOURCES
    Task/T5_Comm/usb_cdc_interface.c
    Task/T5_Comm/comm_led.c
    Task/T5_Comm/json_protocol.c
    Task/T5_Comm/json_protocol_dispatch.c
    Task/T5_Comm/pi_protocol/pi_protocol.c
    Task/T5_Comm/pi_protocol/pi_protocol_dispatch.c
    Task/T3_Odometry/odom_state.c
    Task/T3_Odometry/chassis_odom.c
    Task/T2_Encoder_Rx/emm_api_test.c
    Task/T4_Chassis_Ctrl/pid_controller.c
    Task/T4_Chassis_Ctrl/chassis_drive.c
    Task/T4_Chassis_Ctrl/chassis_bench.c
    Task/T4_Chassis_Ctrl/chassis_square_path.c
    Task/T4_Chassis_Ctrl/chassis_calib.c
    Task/T7_Path_Exec/position_controller.c
    Task/T7_Path_Exec/waypoint_controller.c
    Task/T7_Path_Exec/path_follow_test.c
    Task/T8_Display/hmi_uart.c
    Task/T8_Display/hmi_protocol.c
    Task/T8_Display/qr_queue.c
)

list(APPEND GC_TASK_INCLUDE_DIRS Task/T5_Comm/pi_protocol)

# ---------- BSP 模块（P0：CAN + ZDT_Lib 步进电机 + IMU + RingBuffer）----------
set(GC_BSP_SOURCES
    BSP/bsp_can.c
    BSP/ZDT_Lib/bsp_Emm_Lib.c
    BSP/bsp_ringbuffer.c
    BSP/bsp_imu.c
    BSP/bsp_gm65.c
    BSP/bsp_delay.c
    BSP/bsp_fifo.c
    BSP/bsp_vl53l0x.c
    BSP/bsp_servo.c
)

set(GC_BSP_INCLUDE_DIRS
    BSP
    BSP/ZDT_Lib
    Tool/RingBuffer/lwrb/src/include
    Tool/RingBuffer/lwrb/src/include/lwrb
)

target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    Tool/RTT/SEGGER_RTT.c
    Tool/RTT/SEGGER_RTT_printf.c
    Tool/RTT/rtt_log.c
    Tool/RingBuffer/lwrb/src/lwrb/lwrb.c
    ${GC_TASK_SOURCES}
    ${GC_TASK_EXTRA_SOURCES}
    ${GC_BSP_SOURCES}
    3rdparty/cJSON/cJSON.c
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    Tool/RTT
    3rdparty/cJSON
    ${GC_TASK_INCLUDE_DIRS}
    ${GC_BSP_INCLUDE_DIRS}
)

option(GC_EMM_API_TEST "上电运行 Emm API 矩阵（T2 读参 + T4 控制）" OFF)
option(GC_C1_DIAG_PROBE "上电 T2 跑 C1 诊断（读配置参+速度命令对比）" OFF)
option(GC_FOUR_WHEEL "日常四轮轮询（T2_BENCH_SINGLE_MOTOR=0）" ON)
option(GC_FOUR_MOTOR_PROBE "上电四轮读参探测（T2_BENCH_SINGLE_MOTOR=0）" OFF)
option(GC_MOTOR_DRIVE_TEST "上电四轮驱动自测 En/Vel/Stop（T2_BENCH_SINGLE_MOTOR=0）" OFF)
option(GC_FOUR_MOTOR_MMCL_TEST "上电四轮 MMCL 同步试转（T4 专测，T2 延后轮询）" OFF)
option(GC_CAN_SMOKE_SPIN "can-smoke：上电 F6 四轮同步试转并采样 S_VEL（T2 延后轮询）" OFF)
option(GC_CHASSIS_YAW_CONTROL "上电 T4 姿态控制 500RPM（勿与 MMCL 测试同开）" OFF)
option(GC_CHASSIS_SQUARE_PATH "上电 T4 小场地 10s 方形路径（陀螺仪航向）" OFF)
option(GC_CHASSIS_CALIB_C4 "上电 T4 C4 分档 RPM 测速（标定 eps_v）" OFF)
option(GC_CHASSIS_CALIB_C5 "上电 T4 C5 1m 方形闭合（尺量验收）" OFF)
option(GC_CHASSIS_IK_TEST "上电 IK 序列测试（前/后/横移/自旋）" OFF)
option(GC_PATH_FOLLOW_TEST "上电 T7 路径跟踪测试（硬编码航点序列）" OFF)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE)
if(GC_EMM_API_TEST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE T2_EMM_API_TEST_ON_BOOT=1)
endif()
if(GC_C1_DIAG_PROBE)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_C1_DIAG_ENABLE=1
        T2_BENCH_SINGLE_MOTOR=0)
endif()
if(GC_MOTOR_DRIVE_TEST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_BENCH_SEQ_ON_BOOT=1)
elseif(GC_FOUR_MOTOR_MMCL_TEST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_BENCH_SYNC_ON_BOOT=1)
elseif(GC_CAN_SMOKE_SPIN)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_BENCH_SPIN_ON_BOOT=1)
elseif(GC_FOUR_MOTOR_PROBE)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_BENCH_PROBE_ON_BOOT=1)
elseif(GC_CHASSIS_CALIB_C5)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_CALIB_C5_ON_BOOT=1
        GC_CHASSIS_IK_RTT_LOG=1
        T4_CALIB_C5_BOOT_DELAY_MS=2800
        T5_LEG_RPM=50
        ODOM_TRACK_SCALE=4.094)
elseif(GC_CHASSIS_CALIB_C4)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_CALIB_C4_ON_BOOT=1
        GC_CHASSIS_IK_RTT_LOG=1
        T4_CALIB_C4_BOOT_DELAY_MS=2800)
elseif(GC_CHASSIS_SQUARE_PATH)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_SQUARE_ON_BOOT=1
        GC_CHASSIS_IK_RTT_LOG=1
        T4_SQUARE_LEG_RPM=28
        T4_SQUARE_TURN_WZ_RPM=44
        T4_SQUARE_LEG_MS=1700
        T4_SQUARE_TURN_MAX_MS=1700
        T4_SQUARE_YAW_TOL_DEG=2
        T4_SQUARE_PAUSE_MS=120
        T4_SQUARE_BOOT_DELAY_MS=2800)
elseif(GC_CHASSIS_YAW_CONTROL)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_YAW_ON_BOOT=1
        GC_CHASSIS_IK_RTT_LOG=1
        T4_CHASSIS_YAW_FORWARD_RPM=22)
elseif(GC_CHASSIS_IK_TEST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T4_CHASSIS_BENCH_IK_ON_BOOT=1
        GC_CHASSIS_IK_RTT_LOG=1)
elseif(GC_PATH_FOLLOW_TEST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        T7_PATH_FOLLOW_TEST_ON_BOOT=1
        ODOM_TRACK_SCALE=4.094)
elseif(GC_FOUR_WHEEL)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        T2_BENCH_SINGLE_MOTOR=0
        ODOM_TRACK_SCALE=4.094)
endif()

list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    m
)

# RTT_LogPrintfEx 使用 snprintf 的 %f
target_link_options(${CMAKE_PROJECT_NAME} PRIVATE -u _printf_float)
