cmake_minimum_required(VERSION 3.16)
project(DeviceLink VERSION 1.4.0 LANGUAGES C)

# A project that adds this folder with add_subdirectory links device_link_comm and the adapters it needs.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(own_build ON)
else()
    set(own_build OFF)
endif()
option(DEVICE_LINK_BUILD_TESTS "Build the tests" ${own_build})
if(NOT DEFINED DEVICE_LINK_MAX_PAYLOAD)
    set(DEVICE_LINK_MAX_PAYLOAD "64" CACHE STRING "Largest payload of a frame in bytes, 16 to 250; sets the RAM use")
endif()

function(device_link_library name)
    cmake_parse_arguments(arg "" "" "SOURCES;INCLUDE;LINK" ${ARGN})
    add_library(${name} STATIC ${arg_SOURCES})
    target_include_directories(${name} PUBLIC ${arg_INCLUDE})
    target_link_libraries(${name} PUBLIC ${arg_LINK})
    target_compile_features(${name} PUBLIC c_std_99)
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes)
    endif()
endfunction()

device_link_library(device_link_ringbuf SOURCES c/ringbuf/src/ringbuf.c INCLUDE c/ringbuf/include)
device_link_library(device_link_comm SOURCES c/comm/src/comm.c c/comm/src/crc16.c c/comm/src/frame.c INCLUDE c/comm/include)
target_compile_definitions(device_link_comm PUBLIC COMM_MAX_PAYLOAD=${DEVICE_LINK_MAX_PAYLOAD})
device_link_library(device_link_cdc SOURCES c/adapters/comm_cdc/comm_cdc.c INCLUDE c/adapters/comm_cdc
    LINK device_link_comm device_link_ringbuf)
# comm_uart and the drivers need the headers of a chip; a firmware project compiles them itself.

if(own_build)
    find_package(Doxygen QUIET)
    if(DOXYGEN_FOUND)
        add_custom_target(docs
            COMMAND ${CMAKE_COMMAND} -E make_directory build/docs
            COMMAND ${DOXYGEN_EXECUTABLE} docs/doxygen/Doxyfile
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            COMMENT "API reference: build/docs/html/index.html"
            VERBATIM)
    endif()
endif()

if(DEVICE_LINK_BUILD_TESTS)
    enable_testing()
    foreach(test "ringbuf:c/ringbuf/tests/test_ringbuf.c" "comm:c/comm/tests/test_comm.c" "cdc:c/tests/test_comm_cdc.c")
        string(REPLACE ":" ";" parts "${test}")
        list(GET parts 0 name)
        list(GET parts 1 source)
        add_executable(test_${name} ${source})
        target_include_directories(test_${name} PRIVATE c/tests)
        target_link_libraries(test_${name} PRIVATE device_link_${name})
        if(MSVC)
            target_compile_options(test_${name} PRIVATE /utf-8)
        endif()
        add_test(NAME ${name} COMMAND test_${name})
    endforeach()

    # The UART adapter with each driver header, used from C++ as a firmware project does; the driver itself is a fake.
    enable_language(CXX)
    foreach(chip stm32f4 avr)
        add_executable(test_uart_${chip} c/tests/test_comm_uart.cpp c/tests/fake_uart.c c/adapters/comm_uart/comm_uart.c)
        target_include_directories(test_uart_${chip} PRIVATE
            c/tests c/tests/fake_chip c/adapters/comm_uart c/drivers/${chip}/uart c/drivers/avr/tick)
        target_link_libraries(test_uart_${chip} PRIVATE device_link_comm device_link_ringbuf)
        target_compile_features(test_uart_${chip} PRIVATE cxx_std_17)
        if(MSVC)
            target_compile_options(test_uart_${chip} PRIVATE /utf-8)
        endif()
        add_test(NAME uart_${chip} COMMAND test_uart_${chip})
    endforeach()
endif()
