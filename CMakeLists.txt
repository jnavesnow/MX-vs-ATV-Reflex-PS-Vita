# librxcore.a + a headless smoke test for PS Vita.
#   cmake -S reflex-vita -B reflex-vita/build -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
#   cmake --build reflex-vita/build -j8
# The original tree is read only: sources are copied into the build folder and edited there (compat/patch_sources.py).
cmake_minimum_required(VERSION 3.16)

if(NOT CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{VITASDK})
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "")
endif()

project(rxcore_vita C CXX)
if(NOT VITA)
  message(FATAL_ERROR "Configure with the VitaSDK toolchain file (set VITASDK).")
endif()
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(REFLEX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../OpenReflex-main" CACHE PATH "OpenReflex checkout (read only)")
set(CORE "${REFLEX_ROOT}/core")
set(COMPAT "${CMAKE_CURRENT_SOURCE_DIR}/compat")
set(GEN "${CMAKE_CURRENT_BINARY_DIR}/gen")
set(RX_VITA_HEAP_MB 224 CACHE STRING "Size of the emulated game heap in MiB")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Re-generate when the originals or the patch script change.
file(GLOB_RECURSE CORE_INPUTS CONFIGURE_DEPENDS
  "${CORE}/src/*" "${CORE}/game/*" "${CORE}/api/*" "${CORE}/include/*" "${CORE}/data/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CORE_INPUTS} "${COMPAT}/patch_sources.py" "${CMAKE_CURRENT_SOURCE_DIR}/speedups.py" "${CMAKE_CURRENT_SOURCE_DIR}/solid.py" "${CMAKE_CURRENT_SOURCE_DIR}/trim.py" "${CMAKE_CURRENT_SOURCE_DIR}/faster.py" "${CMAKE_CURRENT_SOURCE_DIR}/lot.py" "${CMAKE_CURRENT_SOURCE_DIR}/challenge.py" "${CMAKE_CURRENT_SOURCE_DIR}/party.py")
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${COMPAT}/patch_sources.py" "${CORE}" "${GEN}.new" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/speedups.py" "${GEN}.new" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/trim.py" "${GEN}.new" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/faster.py" "${GEN}.new" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/solid.py" "${GEN}.new" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/lot.py" "${GEN}.new" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/challenge.py" "${GEN}.new" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/party.py" "${GEN}.new" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${Python3_EXECUTABLE} -I "${CORE}/tools/gen_fnsig.py" "${GEN}.new/rx_fnsig.c" --strict
  WORKING_DIRECTORY "${CORE}" COMMAND_ERROR_IS_FATAL ANY)

# files that came out the same keep their dates, so only what changed is compiled again
execute_process(COMMAND rsync -rc --delete "${GEN}.new/" "${GEN}/" COMMAND_ERROR_IS_FATAL ANY)

file(GLOB RX_SOURCES
  "${GEN}/src/*.c" "${GEN}/src/*.cpp" "${GEN}/src/f80/*.cpp"
  "${GEN}/game/*.c" "${GEN}/api/*.c")
list(APPEND RX_SOURCES "${GEN}/rx_fnsig.c" "${COMPAT}/rx_vita_mem.c")

add_library(rxcore STATIC ${RX_SOURCES})
target_include_directories(rxcore PUBLIC "${GEN}/include" "${COMPAT}" PRIVATE "${GEN}/src" "${GEN}/game")
target_compile_definitions(rxcore PRIVATE RX_VITA_HEAP_MB=${RX_VITA_HEAP_MB}u _GNU_SOURCE)
# Floating point must match the original: no contraction, no fast-math.
target_compile_options(rxcore PRIVATE -O3 -mcpu=cortex-a9 -mfpu=neon
  -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing)
set_target_properties(rxcore PROPERTIES C_STANDARD 11 CXX_STANDARD 17 C_EXTENSIONS ON)

# Per-file defines the upstream build applies (tools/native_tu_flags.tsv).
file(STRINGS "${CORE}/tools/native_tu_flags.tsv" TU_FLAGS)
foreach(line IN LISTS TU_FLAGS)
  if(line MATCHES "^([^\t]+)\t-D(.+)$")
    set_property(SOURCE "${GEN}/${CMAKE_MATCH_1}" APPEND PROPERTY COMPILE_DEFINITIONS "${CMAKE_MATCH_2}")
  endif()
endforeach()

# the second core, for the practice lot (compat/rx_vita_lot.c), every name of its own with L_ before it
set(LOT_SOURCES ${RX_SOURCES})
list(REMOVE_ITEM LOT_SOURCES "${COMPAT}/rx_vita_mem.c")
add_library(rxlot STATIC ${LOT_SOURCES} "${COMPAT}/rx_vita_lot.c")
target_include_directories(rxlot PRIVATE "${GEN}/include" "${COMPAT}" "${GEN}/src" "${GEN}/game")
target_compile_definitions(rxlot PRIVATE RX_VITA_LOT RX_VITA_HEAP_MB=65u _GNU_SOURCE)
target_compile_options(rxlot PRIVATE -O2 -mcpu=cortex-a9 -mfpu=neon -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -w)
set_target_properties(rxlot PROPERTIES C_STANDARD 11 CXX_STANDARD 17 C_EXTENSIONS ON)
set(LOT_LIB "${CMAKE_CURRENT_BINARY_DIR}/liblot_named.a")
add_custom_command(OUTPUT "${LOT_LIB}" DEPENDS rxlot COMMAND sh "${COMPAT}/lot_names.sh" "$<TARGET_FILE:rxlot>" "${LOT_LIB}" "${CMAKE_NM}" "${CMAKE_OBJCOPY}" VERBATIM)
add_custom_target(lot_named DEPENDS "${LOT_LIB}")

set(PAD 0 CACHE STRING "bytes added until the Vita tools can place their data")
set(RX_TRIM 0 CACHE STRING "stages left out, see trim.py")
set(TICKS 1500 CACHE STRING "")
add_executable(smoke_test drive.c)
target_include_directories(smoke_test PRIVATE "${GEN}/game" "${GEN}/src")
target_compile_definitions(smoke_test PRIVATE RXSMOKE_VITA_MEM RX_TRIM_DEFAULT=${RX_TRIM} TICKS=${TICKS} RX_VITA_HEAP_MB=${RX_VITA_HEAP_MB}u)
# Functions register themselves in constructors: without whole-archive the linker drops most of them.
target_link_libraries(smoke_test
  -Wl,--whole-archive rxcore -Wl,--no-whole-archive
  z pthread m stdc++)
set_target_properties(smoke_test PROPERTIES LINKER_LANGUAGE CXX)

vita_create_self(smoke_test.self smoke_test UNSAFE)
# ATTRIBUTE2=12 asks for the extended memory budget.
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")
vita_create_vpk(smoke_test.vpk RXSM00001 smoke_test.self VERSION "01.00" NAME "rxcore smoke test")

# the game: the core with the renderer in app/
# the order matters: what lies between first.c and last.c begins anew when a race follows the menus (app/soft.inc)
set(SOFT app/main.c app/settings.c ui/ui.c ui/events.c ui/store.c ui/models.c net/photon.c net/online.c net/party.c net/send.c)
add_executable(reflex app/first.c ${SOFT} app/last.c app/soft.c net/wake.c sound/mix.c sound/events.c sound/engine.c sound/sound.c)
set_source_files_properties(${SOFT} PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/app/soft.h")
target_include_directories(reflex PRIVATE app ui net "${GEN}/api" "${GEN}/game" "${GEN}/src")
target_compile_definitions(reflex PRIVATE RX_VITA_HEAP_MB=${RX_VITA_HEAP_MB}u)
target_compile_definitions(reflex PRIVATE OMX_PAD=${PAD})
target_compile_options(reflex PRIVATE -O3 -mcpu=cortex-a9 -mfpu=neon -ffast-math -w)
target_link_libraries(reflex -Wl,--whole-archive rxcore "${LOT_LIB}" -Wl,--no-whole-archive vita2d
  SceDisplay_stub SceGxm_stub SceAudio_stub SceSysmodule_stub SceCtrl_stub SceAppMgr_stub SceCommonDialog_stub ScePgf_stub ScePvf_stub ScePower_stub SceNet_stub SceNetCtl_stub SceRtc_stub freetype png jpeg z pthread m stdc++)
set_target_properties(reflex PROPERTIES LINKER_LANGUAGE CXX)
add_dependencies(reflex lot_named)
set_target_properties(reflex PROPERTIES LINK_DEPENDS "${LOT_LIB}")
target_link_options(reflex PRIVATE -Wl,--wrap=_malloc_r -Wl,--wrap=_realloc_r -Wl,--wrap=_calloc_r -Wl,--wrap=_memalign_r -Wl,--wrap=abort -Wl,--wrap=_read_r -Wl,--wrap=_free_r -Wl,--wrap=sceIoOpen -Wl,--wrap=sceIoDopen -Wl,--wrap=sceIoClose -Wl,--wrap=sceIoDclose) # app/guard.inc
option(CHECKED "tools/checked.sh: says what the hardware may not forgive" OFF)
if(CHECKED)
  target_sources(reflex PRIVATE compat/checked.c)
  target_compile_definitions(reflex PRIVATE CHECKED)
  target_compile_options(reflex PRIVATE -O2 -fsanitize=alignment,bounds -fsanitize-recover=all)
  set_source_files_properties(compat/checked.c PROPERTIES COMPILE_OPTIONS "-fno-sanitize=all")
  target_link_options(reflex PRIVATE -Wl,--wrap=sceKernelCreateThread -Wl,--wrap=sceKernelExitThread -Wl,--wrap=sceKernelExitDeleteThread)
endif()
vita_create_self(reflex.self reflex UNSAFE)
set(OWN "") # what comes from the game itself is not in the public project: the program runs without
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/build/packs/lot.pack")
  list(APPEND OWN FILE "${CMAKE_CURRENT_SOURCE_DIR}/build/packs/lot.pack" lot.pack)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/start.pal")
  list(APPEND OWN FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/start.pal" start.pal)
endif()
vita_create_vpk(reflex.vpk RXVW00001 reflex.self VERSION "01.27" NAME "Reflex"
  ${OWN}
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/icon0.png" sce_sys/icon0.png
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/pic0.png" sce_sys/pic0.png
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/bg.png" sce_sys/livearea/contents/bg.png
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/startup.png" sce_sys/livearea/contents/startup.png
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/template.xml" sce_sys/livearea/contents/template.xml)
