project(test_runner)

file(GLOB TEST_SOURCES
     "src/*_test.cpp"
)

#Debug purposes to debug only one test
# set(TEST_SOURCES "src/dummy_test.cpp")

add_executable(${PROJECT_NAME}
    ${TEST_SOURCES}
    test_runner.cpp
    common_fake.c
    spy/settings_io.cpp
    ../Middlewares/Third_Party/LoRaWAN/Crypto/lorawan_aes.c
    ../Core/Src/utils.c
)

target_link_libraries(${PROJECT_NAME}
    air_utils
    bsp_cpputest
    button_hold
    cayenne_lpp_c
    cmd_line
    CppUTest
    CppUTestExt
    crc16
    encrypt_p2p_payload
    gnss_trace
    log_
    lwgps
    meshtastic
    power_schedule
    queue
    rf_test
    settings
    stm32_bootloader_host_protocol
)

target_include_directories(${PROJECT_NAME}
    PRIVATE
        .
        ./../Middlewares/Third_Party/LoRaWAN
        ./../Middlewares/Third_Party/LoRaWAN/Mac
        ./../Middlewares/Third_Party/LoRaWAN/Mac/Region/
        ./../Middlewares/Third_Party/LoRaWAN/Utilities/
)
target_precompile_headers(${PROJECT_NAME}
    PRIVATE
        ${CMAKE_BINARY_DIR}/out/generated/include/version.h
)

option(TEST_CRASH_DIAGNOSTICS "Enable stronger crash diagnostics for test_runner" OFF)

find_program(GCOVR_EXECUTABLE gcovr REQUIRED)

enable_testing()
add_test(NAME ${PROJECT_NAME} COMMAND $<TARGET_FILE:${PROJECT_NAME}>)

if(TEST_CRASH_DIAGNOSTICS)
    message(STATUS "test_runner: crash diagnostics enabled")

    target_compile_options(${PROJECT_NAME}
        PRIVATE
            -O1
            -g3
            -fno-omit-frame-pointer
            -fno-optimize-sibling-calls
    )

    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${PROJECT_NAME}
            PRIVATE
                -fsanitize=address,undefined
        )
        target_link_options(${PROJECT_NAME}
            PRIVATE
                -fsanitize=address,undefined
        )
    endif()
endif()

set(COVERAGE_PATH ${CMAKE_CURRENT_BINARY_DIR}/coverage_report)
message(STATUS "test_runner: coverage report path: ${COVERAGE_PATH}")

add_custom_target(generate-coverage DEPENDS ${PROJECT_NAME}
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${COVERAGE_PATH}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${COVERAGE_PATH}"
    COMMAND find "${CMAKE_BINARY_DIR}" -name "*.gcda" -delete
    COMMAND $<TARGET_FILE:${PROJECT_NAME}>
    COMMAND ${GCOVR_EXECUTABLE}
        --config "${CMAKE_SOURCE_DIR}/.gcovr.cfg"
        --object-directory "${CMAKE_BINARY_DIR}"
        --html-nested "${COVERAGE_PATH}/index.html"
        --cobertura-pretty
        --cobertura "${COVERAGE_PATH}/coverage.xml"
        --txt "${COVERAGE_PATH}/summary.txt"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM
)

message("CMAKE_C_COMPILER " ${CMAKE_C_COMPILER})
message("CMAKE_CXX_COMPILER " ${CMAKE_CXX_COMPILER})
message("CMAKE_ASM_COMPILER " ${CMAKE_ASM_COMPILER})
