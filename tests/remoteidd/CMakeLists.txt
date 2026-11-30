cmake_minimum_required(VERSION 3.13)

# Also allow the portable contracts to be built without the Apollo runtime,
# GoogleTest, or platform-specific dependencies.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(remoteidd_contracts LANGUAGES CXX)
    enable_testing()
endif()

foreach(contract NamedFrameContractTest DisplayBindingTest)
    add_executable(${contract} "${CMAKE_CURRENT_SOURCE_DIR}/${contract}.cpp")
    set_target_properties(${contract} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    # The standalone contracts use assert; retain checks in release builds too.
    if(MSVC)
        target_compile_options(${contract} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${contract} PRIVATE -UNDEBUG)
    endif()
    add_test(NAME ${contract} COMMAND ${contract})
    set_tests_properties(${contract} PROPERTIES TIMEOUT 30)
endforeach()
