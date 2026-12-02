# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.5)

set(ENV{IDF_PATH} "${CMAKE_CURRENT_LIST_DIR}/build-files/esp-idf")
set(ENV{IDF_TOOLS_PATH} "${CMAKE_CURRENT_LIST_DIR}/build-files/esp-idf")
set(ENV{PATH} "${CMAKE_CURRENT_LIST_DIR}/build-files/esp-idf/tools/xtensa-esp-elf/esp-14.2.0_20241119/xtensa-esp-elf/bin:${CMAKE_CURRENT_LIST_DIR}/build-files/esp-idf/python_env/idf5.5_py3.14_env/bin:$ENV{PATH}")
include(build-files/esp-idf/tools/cmake/project.cmake)
project("BlueRetro$ENV{BR_HW}$ENV{BR_SYS}")

idf_component_get_property(ssd1306_lib chill-sam__ssd1306 COMPONENT_LIB)
target_compile_options(${ssd1306_lib} PRIVATE -include string.h)

idf_component_get_property(led_strip_lib espressif__led_strip COMPONENT_LIB)
target_compile_options(${led_strip_lib} PRIVATE -DRMT_ENCODER_FUNC_ATTR=IRAM_ATTR)