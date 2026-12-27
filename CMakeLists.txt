# img2movie：看一張圖、把它做成立體場景、拍成影片的引擎。純 C++20，沒有第三方函式庫。
#   cmake -S . -B build -G Ninja && cmake --build build
# Linux 需要：g++ 或 clang（C++20）、Vulkan 標頭、glslc 或 glslang（把著色器編成 SPIR-V）。執行時：支援硬體光追的顯示卡
# Mac 需要：macOS 15 以後、Xcode 的命令列工具、Vulkan 標頭（只用到型別）、glslang（或 glslc）、spirv-cross（把著色器轉成 Metal 的）
#   brew install cmake ninja vulkan-headers glslang spirv-cross ffmpeg；放在別的地方就加 -DGLSLANG=… -DSPIRV_CROSS=… -DVULKAN_HEADERS=…
#   執行時：Apple M3 以後的顯示卡有硬體光追；M1、M2 也能算，慢很多
# 兩邊執行時都要 ffmpeg（讀圖、輸出影片）
cmake_minimum_required(VERSION 3.20)
project(img2movie LANGUAGES C CXX)      # C 只有 SQLite 用到（site/：自己架的網站）
if(APPLE)
  enable_language(OBJCXX)
  set(CMAKE_OBJCXX_STANDARD 20)
  set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(APPLE)
  set(I2M_ARCH "")                                          # Apple 的編譯器預設就是這種處理器
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
  set(I2M_ARCH "-march=armv8.2-a")
else()
  set(I2M_ARCH "-march=x86-64-v3")
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3 ${I2M_ARCH} -fno-math-errno")
set(CMAKE_OBJCXX_FLAGS_RELEASE "-O3 ${I2M_ARCH} -fno-math-errno -fobjc-arc")
add_compile_options(-Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -Wno-misleading-indentation)

# 著色器與網頁都編進執行檔裡
find_program(GLSLC glslc)
find_program(GLSLANG NAMES glslang glslangValidator)
if(NOT GLSLC AND NOT GLSLANG)
  message(FATAL_ERROR "找不到 glslc 或 glslang（編著色器用）。Mac：brew install glslang；Debian／Ubuntu：apt install glslc 或 glslang-tools。裝在別的地方就加 -DGLSLANG=路徑")
endif()
find_path(VULKAN_HEADERS vulkan/vulkan.h HINTS ENV VULKAN_SDK PATH_SUFFIXES include)
if(NOT VULKAN_HEADERS)
  message(FATAL_ERROR "找不到 Vulkan 的標頭。Mac：brew install vulkan-headers；Debian／Ubuntu：apt install libvulkan-dev。放在別的地方就加 -DVULKAN_HEADERS=資料夾")
endif()
set(SH ${CMAKE_SOURCE_DIR}/engine/gfx/shaders)
set(GEN ${CMAKE_BINARY_DIR}/gen)
file(MAKE_DIRECTORY ${GEN})
file(GLOB SHDEPS CONFIGURE_DEPENDS ${SH}/*.glsl ${SH}/*.comp ${CMAKE_SOURCE_DIR}/engine/gfx/metal/*.metal)
set(SPVS)
if(APPLE)
  find_program(SPIRV_CROSS spirv-cross)
  if(NOT SPIRV_CROSS)
    message(FATAL_ERROR "找不到 spirv-cross（把著色器轉成 Metal 的）：brew install spirv-cross，或加 -DSPIRV_CROSS=路徑")
  endif()
  foreach(s pt filter post hair bake)
    add_custom_command(OUTPUT ${GEN}/${s}.msl COMMAND ${CMAKE_COMMAND} -DIN=${SH}/${s}.comp -DOUT=${GEN}/${s}.msl -DGLSLC=${GLSLC} -DGLSLANG=${GLSLANG} -DCROSS=${SPIRV_CROSS} -P ${CMAKE_SOURCE_DIR}/tools/msl.cmake DEPENDS ${SHDEPS} tools/msl.cmake VERBATIM)
    list(APPEND SPVS ${GEN}/${s}.msl)
  endforeach()
else()
  foreach(s pt filter post hair bake)
    if(GLSLC)
      set(c ${GLSLC} --target-env=vulkan1.3 -O -fshader-stage=compute ${SH}/${s}.comp -o ${GEN}/${s}.spv)
    else()
      set(c ${GLSLANG} --quiet -V --target-env vulkan1.3 -S comp ${SH}/${s}.comp -o ${GEN}/${s}.spv)
    endif()
    add_custom_command(OUTPUT ${GEN}/${s}.spv COMMAND ${c} DEPENDS ${SHDEPS} VERBATIM)
    list(APPEND SPVS ${GEN}/${s}.spv)
  endforeach()
endif()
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
file(GLOB SRC_LOOK CONFIGURE_DEPENDS ${E}/gfx/*.cpp ${E}/gfx/*.h ${E}/gfx/shaders/* ${E}/gfx/metal/* ${E}/scene/*.cpp ${E}/scene/*.h)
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
if(APPLE)
  list(APPEND ENG ${E}/gfx/metal/vk.mm)
endif()
add_library(i2m OBJECT ${ENG})                              # OBJECT：生成器靠靜態註冊，不能讓連結器丟掉
add_dependencies(i2m gen)
target_include_directories(i2m PUBLIC ${CMAKE_SOURCE_DIR} ${GEN})
target_include_directories(i2m SYSTEM PUBLIC ${VULKAN_HEADERS})
target_link_libraries(i2m PUBLIC ${CMAKE_DL_LIBS} pthread)
if(APPLE)
  target_link_libraries(i2m PUBLIC "-framework Metal" "-framework Foundation")
endif()
target_compile_definitions(i2m PUBLIC I2M_ROOT="${CMAKE_SOURCE_DIR}")      # 找內建的動作片段（assets/motion）用

file(GLOB CLI CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/cli/*.cpp)
add_executable(img2movie ${CLI})
target_link_libraries(img2movie PRIVATE i2m)
if(EXISTS ${CMAKE_SOURCE_DIR}/site/CMakeLists.txt)          # Nomen Land 房間裡附的原始碼沒有帶網站伺服器
  add_subdirectory(site)                                    # 自己架的網站（img2movie-site）
endif()
file(GLOB TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
if(TESTS AND TARGET sitelib)
  add_executable(img2movie-tests ${TESTS} $<TARGET_OBJECTS:sitelib>)
  target_link_libraries(img2movie-tests PRIVATE i2m)
endif()
