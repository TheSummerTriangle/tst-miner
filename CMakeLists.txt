cmake_minimum_required(VERSION 3.20)
project(tst_miner VERSION 0.1.0 LANGUAGES C CXX)

add_library(tst_blake2 STATIC third_party/swap-c29/blake2b-ref.c)
target_include_directories(tst_blake2 PUBLIC third_party/swap-c29)
set_target_properties(tst_blake2 PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)

add_library(tst_consensus STATIC src/consensus/cuckaroo29s.cpp src/consensus/text.cpp)
target_compile_features(tst_consensus PUBLIC cxx_std_20)
set_target_properties(tst_consensus PROPERTIES CXX_EXTENSIONS NO)
target_include_directories(tst_consensus PUBLIC include)
target_link_libraries(tst_consensus PRIVATE tst_blake2)
if(MSVC)
    target_compile_options(tst_consensus PRIVATE /W4 /permissive-)
else()
    target_compile_options(tst_consensus PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

add_executable(tst-verify src/cli/verify.cpp)
target_link_libraries(tst-verify PRIVATE tst_consensus)

add_library(tst_solver STATIC src/solver/cpu_reference.cpp)
target_compile_features(tst_solver PUBLIC cxx_std_20)
set_target_properties(tst_solver PROPERTIES CXX_EXTENSIONS NO)
target_link_libraries(tst_solver PUBLIC tst_consensus)
if(MSVC)
    target_compile_options(tst_solver PRIVATE /W4 /permissive-)
else()
    target_compile_options(tst_solver PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()
add_executable(tst-solve src/cli/solve.cpp)
target_link_libraries(tst-solve PRIVATE tst_solver)

include(CTest)
if(BUILD_TESTING)
    add_library(swap_oracle STATIC third_party/swap-c29/cuckaroo29s.cpp tests/oracle/oracle.cpp)
    target_compile_features(swap_oracle PRIVATE cxx_std_20)
    target_include_directories(swap_oracle PRIVATE include tests/oracle)
    target_link_libraries(swap_oracle PRIVATE tst_blake2)
    add_executable(tst-consensus-tests tests/consensus_tests.cpp)
    target_include_directories(tst-consensus-tests PRIVATE tests/oracle src/consensus)
    target_link_libraries(tst-consensus-tests PRIVATE tst_consensus swap_oracle)
    add_test(NAME consensus-differential COMMAND tst-consensus-tests)
    set_tests_properties(consensus-differential PROPERTIES TIMEOUT 30)
    add_test(NAME authoritative-positive-fixtures
        COMMAND tst-consensus-tests --positive-fixture ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/swap-positive.txt)
    set_tests_properties(authoritative-positive-fixtures PROPERTIES TIMEOUT 30)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME independent-arithmetic-and-cli
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_cli.py
        $<TARGET_FILE:tst-verify> $<TARGET_FILE:tst-consensus-tests>)
    set_tests_properties(independent-arithmetic-and-cli PROPERTIES TIMEOUT 30)
    # A deliberately reduced verifier, never a mainnet consensus oracle.
    # The admitted official source has a hardcoded EDGEBITS constant: change only
    # that constant in build-directory copies; retain all original notices/code.
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/third_party/swap-c29/cuckaroo29s.cpp" reduced_source)
    if(NOT reduced_source MATCHES "#define EDGEBITS 29")
        message(FATAL_ERROR "Pinned official oracle constant changed")
    endif()
    foreach(bits IN ITEMS 10 12)
        string(REPLACE "#define EDGEBITS 29" "#define EDGEBITS ${bits}" generated "${reduced_source}")
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/reduced-oracle")
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/reduced-oracle/cuckaroo${bits}.cpp" "${generated}")
        add_library(swap_reduced_${bits} STATIC
            "${CMAKE_CURRENT_BINARY_DIR}/reduced-oracle/cuckaroo${bits}.cpp" tests/oracle/reduced.cpp)
        target_compile_features(swap_reduced_${bits} PRIVATE cxx_std_20)
        target_compile_definitions(swap_reduced_${bits} PRIVATE
            Cuckaroo29S=SwapReduced${bits} siphash_keys=SwapReducedKeys${bits}
            TST_REDUCED_VERIFY=tst_reduced_verify${bits})
        target_include_directories(swap_reduced_${bits} PRIVATE include)
        target_link_libraries(swap_reduced_${bits} PRIVATE tst_blake2)
    endforeach()
    add_executable(tst-solver-tests tests/solver_tests.cpp)
    target_compile_definitions(tst-solver-tests PRIVATE
        TST_REDUCED_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/reduced-10-v1.txt")
    target_include_directories(tst-solver-tests PRIVATE tests/oracle)
    target_link_libraries(tst-solver-tests PRIVATE tst_solver swap_oracle swap_reduced_10 swap_reduced_12)
    add_test(NAME solver-reference COMMAND tst-solver-tests)
    set_tests_properties(solver-reference PROPERTIES TIMEOUT 30)
    add_test(NAME solver-offline-cli COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_solver_cli.py $<TARGET_FILE:tst-solve>)
    set_tests_properties(solver-offline-cli PROPERTIES TIMEOUT 30)

endif()
