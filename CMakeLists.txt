cmake_minimum_required(VERSION 3.20)
project(voice_commander LANGUAGES C ASM)

find_package(MikroC.Core REQUIRED)
find_package(MikroSDK.Board REQUIRED)
find_package(MikroSDK.Driver REQUIRED)

file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS "src/*.c")
add_executable(${PROJECT_NAME} ${APP_SOURCES})
if(DEFINED MIKROBUS_STARTUP_FILE AND EXISTS "${MIKROBUS_STARTUP_FILE}")
  target_sources(${PROJECT_NAME} PRIVATE "${MIKROBUS_STARTUP_FILE}")
endif()
target_include_directories(${PROJECT_NAME} PRIVATE src)
target_link_libraries(${PROJECT_NAME} PRIVATE MikroC.Core MikroSDK.Board MikroSDK.Driver m)
set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX ".elf")

# The recognizer runs all the time: optimize it even in Debug builds. The setup's
# -mfpu=fpv4-sp-d16 hides the Cortex-M85 vector unit (Helium), -mfpu=auto brings it back.
set_source_files_properties(src/kws.c PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math;-mfpu=auto")
