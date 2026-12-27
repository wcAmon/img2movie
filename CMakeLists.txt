# img2movie：看一張圖、把它做成立體場景、拍成影片的引擎。純 C++20，沒有第三方函式庫。
#   cmake -S . -B build -G Ninja && cmake --build build
# 需要：g++ 或 clang（C++20）、glslc（把著色器編成 SPIR-V）、Vulkan 標頭。執行時：支援硬體光追的顯示卡、ffmpeg（讀圖、輸出影片）
cmake_minimum_required(VERSION 3.20)
project(img2movie LANGUAGES C CXX)      # C 只有 SQLite 用到（site/：自己架的網站）
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
  set(I2M_ARCH "-march=armv8.2-a")
else()
  set(I2M_ARCH "-march=x86-64-v3")
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3 ${I2M_ARCH} -fno-math-errno")
add_compile_options(-Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -Wno-misleading-indentation)

# 著色器與網頁都編進執行檔裡
find_program(GLSLC glslc REQUIRED)
set(SH ${CMAKE_SOURCE_DIR}/engine/gfx/shaders)
set(GEN ${CMAKE_BINARY_DIR}/gen)
file(MAKE_DIRECTORY ${GEN})
file(GLOB SHDEPS CONFIGURE_DEPENDS ${SH}/*.glsl ${SH}/*.comp)
set(SPVS)
foreach(s pt filter post hair bake)
  add_custom_command(OUTPUT ${GEN}/${s}.spv COMMAND ${GLSLC} --target-env=vulkan1.3 -O -fshader-stage=compute ${SH}/${s}.comp -o ${GEN}/${s}.spv DEPENDS ${SHDEPS} VERBATIM)
  list(APPEND SPVS ${GEN}/${s}.spv)
endforeach()
add_custom_command(OUTPUT ${GEN}/shaders.inc COMMAND ${CMAKE_COMMAND} -DOUT=${GEN}/shaders.inc "-DIN=${SPVS}" -DPREFIX=SPV_ -DWORDS=1 -P ${CMAKE_SOURCE_DIR}/tools/embed.cmake DEPENDS ${SPVS} tools/embed.cmake VERBATIM)
file(GLOB WEBDEPS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/web/*)
add_custom_command(OUTPUT ${GEN}/web.inc COMMAND ${CMAKE_COMMAND} -DOUT=${GEN}/web.inc "-DIN=${WEBDEPS}" -DPREFIX=WEB_ -DWORDS=0 -P ${CMAKE_SOURCE_DIR}/tools/embed.cmake DEPENDS ${WEBDEPS} tools/embed.cmake VERBATIM)
# 原始碼的雜湊：改了程式，對應的快取就自動換鍵（不會讀到舊結果）
#   GEN_HASH 造形（模型快取）、SIM_HASH 造形＋動作模擬（布、頭髮快取）、ENGINE_HASH 會影響畫面的全部（影格快取）
set(E ${CMAKE_SOURCE_DIR}/engine)
file(GLOB SRC_GEN CONFIGURE_DEPENDS ${E}/gen/*.cpp ${E}/gen/*.h ${E}/geo/*.cpp ${E}/geo/*.h ${E}/core/noise.cpp ${E}/core/math.h)
file(GLOB HUMAN CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/human/*.bin)
list(APPEND SRC_GEN ${HUMAN})      # 人物底模、預設的臉換了，快取也要重算
file(GLOB SRC_ANIM CONFIGURE_DEPENDS ${E}/anim/*.cpp ${E}/anim/*.h)
file(GLOB SRC_LOOK CONFIGURE_DEPENDS ${E}/gfx/*.cpp ${E}/gfx/*.h ${E}/gfx/shaders/* ${E}/scene/*.cpp ${E}/scene/*.h)
function(source_hash name out)
  add_custom_command(OUTPUT ${GEN}/${out} COMMAND ${CMAKE_COMMAND} -DOUT=${GEN}/${out} -DNAME=${name} "-DIN=${ARGN}" -P ${CMAKE_SOURCE_DIR}/tools/hash.cmake DEPENDS ${ARGN} tools/hash.cmake VERBATIM)
endfunction()
source_hash(GEN_HASH genhash.inc ${SRC_GEN})
source_hash(SIM_HASH simhash.inc ${SRC_GEN} ${SRC_ANIM})
source_hash(ENGINE_HASH enginehash.inc ${SRC_GEN} ${SRC_ANIM} ${SRC_LOOK})
add_custom_target(gen DEPENDS ${GEN}/shaders.inc ${GEN}/web.inc ${GEN}/genhash.inc ${GEN}/simhash.inc ${GEN}/enginehash.inc)

file(GLOB_RECURSE ENG CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/engine/*.cpp)
list(FILTER ENG EXCLUDE REGEX "/engine/web/")             # 只給瀏覽器用的程式：由 web/live/build.sh 編成 WASM
file(GLOB LIVE CONFIGURE_DEPENDS ${E}/live/*.cpp)          # 打包和瀏覽器裡解開的要逐位元相同：不准把乘和加合併成一個指令（WASM 沒有那個指令）
set_source_files_properties(${LIVE} PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
add_library(i2m OBJECT ${ENG})                              # OBJECT：生成器靠靜態註冊，不能讓連結器丟掉
add_dependencies(i2m gen)
target_include_directories(i2m PUBLIC ${CMAKE_SOURCE_DIR} ${GEN})
target_link_libraries(i2m PUBLIC ${CMAKE_DL_LIBS} pthread)
target_compile_definitions(i2m PUBLIC I2M_ROOT="${CMAKE_SOURCE_DIR}")      # 找內建的動作片段（assets/motion）用

file(GLOB CLI CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/cli/*.cpp)
add_executable(img2movie ${CLI})
target_link_libraries(img2movie PRIVATE i2m)
add_subdirectory(site)                                      # 自己架的網站（img2movie-site）
file(GLOB TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
if(TESTS)
  add_executable(img2movie-tests ${TESTS} $<TARGET_OBJECTS:sitelib>)
  target_link_libraries(img2movie-tests PRIVATE i2m)
endif()
