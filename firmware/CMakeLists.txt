cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(PICO_BOARD pico2 CACHE STRING "Board type")

include(pico_sdk_import.cmake)
project(Lab7_StressMonitor C CXX ASM)
pico_sdk_init()

# Real hardware: EEG on ADC0 (GP26), GSR carrier on ADC1 (GP27), 1 kHz carrier out on GP16
add_executable(Lab7_StressMonitor Lab7_StressMonitor.c stress_core.c)
target_link_libraries(Lab7_StressMonitor pico_stdlib hardware_adc)
pico_enable_stdio_usb(Lab7_StressMonitor 1)
pico_enable_stdio_uart(Lab7_StressMonitor 0)
pico_add_extra_outputs(Lab7_StressMonitor)

# Simulation: no sensor needed, synthetic EDA+EEG session generated in the timer ISR
add_executable(Lab7_StressMonitor_SIM Lab7_StressMonitor.c stress_core.c)
target_compile_definitions(Lab7_StressMonitor_SIM PRIVATE LAB7_SIMULATE=1)
target_link_libraries(Lab7_StressMonitor_SIM pico_stdlib hardware_adc)
pico_enable_stdio_usb(Lab7_StressMonitor_SIM 1)
pico_enable_stdio_uart(Lab7_StressMonitor_SIM 0)
pico_add_extra_outputs(Lab7_StressMonitor_SIM)

# Diagnostic: raw ADC stats on GP26/GP27 with the same 1 kHz carrier on GP16
add_executable(Lab7_ADC_Diag Lab7_ADC_Diag.c)
target_link_libraries(Lab7_ADC_Diag pico_stdlib hardware_adc)
pico_enable_stdio_usb(Lab7_ADC_Diag 1)
pico_enable_stdio_uart(Lab7_ADC_Diag 0)
pico_add_extra_outputs(Lab7_ADC_Diag)

# Same as Lab7_StressMonitor but for a board wired with EEG on GP27 and GSR on GP26
add_executable(Lab7_StressMonitor_SWAP Lab7_StressMonitor.c stress_core.c)
target_compile_definitions(Lab7_StressMonitor_SWAP PRIVATE LAB7_SWAP_CH=1)
target_link_libraries(Lab7_StressMonitor_SWAP pico_stdlib hardware_adc)
pico_enable_stdio_usb(Lab7_StressMonitor_SWAP 1)
pico_enable_stdio_uart(Lab7_StressMonitor_SWAP 0)
pico_add_extra_outputs(Lab7_StressMonitor_SWAP)

# LED output test: onboard LED + GP15 on 2 s / off 3 s, no sensing
add_executable(Lab7_LED_Test Lab7_LED_Test.c)
target_link_libraries(Lab7_LED_Test pico_stdlib)
pico_enable_stdio_usb(Lab7_LED_Test 1)
pico_enable_stdio_uart(Lab7_LED_Test 0)
pico_add_extra_outputs(Lab7_LED_Test)
