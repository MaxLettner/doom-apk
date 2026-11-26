cmake_minimum_required(VERSION 3.22.1)
project(doom C)

set(GLUE_DIR ${ANDROID_NDK}/sources/android/native_app_glue)
file(GLOB DOOM_SOURCES doomgeneric/*.c)

add_library(native_app_glue STATIC ${GLUE_DIR}/android_native_app_glue.c)
add_library(doom SHARED android_main.c ${DOOM_SOURCES})
target_include_directories(doom PRIVATE doomgeneric ${GLUE_DIR})
target_compile_definitions(doom PRIVATE NORMALUNIX LINUX _DEFAULT_SOURCE)
# 1990s code: its warnings are noise
target_compile_options(doom PRIVATE -O2 -w)
# keeps the glue's entry point that NativeActivity looks up
target_link_options(doom PRIVATE -u ANativeActivity_onCreate)
target_link_libraries(doom native_app_glue android log m)
