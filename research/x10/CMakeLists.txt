# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.20)
project(tst_x10_swap LANGUAGES C CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "X10 currently requires the Windows x64 MSVC toolchain")
endif()
set(X10_TARI_SOURCE "" CACHE PATH "Pinned extended TARI source with the X10 patches applied")
if(NOT EXISTS "${X10_TARI_SOURCE}/x10_cycle_search.hpp")
    message(FATAL_ERROR "Set X10_TARI_SOURCE to the patched TARI source tree")
endif()
set(TST_ENABLE_CUDA ON)
set(BUILD_TESTING OFF)
find_package(CUDAToolkit REQUIRED)
add_subdirectory(../.. tst)

set(ref "${X10_TARI_SOURCE}/third_party/cuckoo/src")
set(tst_include "${CMAKE_CURRENT_SOURCE_DIR}/../../include")
set(swap_cuda_object "${CMAKE_CURRENT_BINARY_DIR}/swap_sm86.obj")
add_custom_command(OUTPUT "${swap_cuda_object}"
    COMMAND "${CUDAToolkit_NVCC_EXECUTABLE}" -c -O3 -std=c++20 -arch=sm_86 --default-stream per-thread
        -DXBITS=7 -DIDXSHIFT=9 -DPROOFSIZE=32 -DGRAPH_UNION_SKIP=1 -DRECOVERY_SMALL_OUTPUT=1 -DSEEDA_CHECKPOINT=16
        -maxrregcount=64 -Xptxas -flcm=cg -Xcompiler /MD,/EHsc,/wd4244,/wd4267,/wd4334,/wd4018
        "-I${X10_TARI_SOURCE}" "-I${X10_TARI_SOURCE}/compat" "-I${ref}/cuckaroo" "-I${ref}/crypto" "-I${tst_include}"
        "${CMAKE_CURRENT_SOURCE_DIR}/swap_sm86.cu" -o "${swap_cuda_object}"
    DEPENDS swap_sm86.cu tail_pipeline.hpp "${X10_TARI_SOURCE}/x10_cycle_search.hpp"
        "${X10_TARI_SOURCE}/mean_c29.cu" "${X10_TARI_SOURCE}/compress.hpp"
        "${X10_TARI_SOURCE}/graph.hpp" "${X10_TARI_SOURCE}/gpu_compat.h" "${X10_TARI_SOURCE}/seeda_checkpoint.h"
        "${ref}/cuckaroo/cuckaroo.hpp" "${ref}/cuckaroo/bitmap.hpp" "${ref}/crypto/siphash.cuh"
        "${ref}/crypto/siphash.hpp" "${ref}/crypto/blake2.h"
        "${tst_include}/tst/cuda_execution.hpp" "${tst_include}/tst/cuda.hpp"
        "${tst_include}/tst/solver.hpp" "${tst_include}/tst/cuckaroo29s.hpp"
    VERBATIM)
set_source_files_properties("${swap_cuda_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)

add_executable(tst_x10_swap "${swap_cuda_object}" "${ref}/crypto/blake2b-ref.c")
set_target_properties(tst_x10_swap PROPERTIES LINKER_LANGUAGE CXX)
find_package(Threads REQUIRED)
target_link_libraries(tst_x10_swap PRIVATE tst_cuda CUDA::cudart_static Threads::Threads)
