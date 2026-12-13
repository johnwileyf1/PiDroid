# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 John Wiley (K5GDE)
#
# Standalone test project. Deliberately separate from the main build so that
# build.sh and the shipped program are untouched. Run with tests/run_tests.sh.
#
# PIDROID_ROOT selects which source tree the tests are built against. It
# defaults to the tree this tests/ folder lives in. To test another tree:
#   cmake <this dir> -DPIDROID_ROOT=/path/to/other/tree
cmake_minimum_required(VERSION 3.16)
project(PiDroidTests CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2")   # asserts stay active, as in the main build

set(PIDROID_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." CACHE PATH "PiDroid source tree under test")

# Same Qt5 lookup as the main build (system install, per-architecture).
if(NOT CMAKE_PREFIX_PATH AND CMAKE_LIBRARY_ARCHITECTURE
   AND EXISTS "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/cmake/Qt5")
    set(CMAKE_PREFIX_PATH "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/cmake")
endif()
find_package(Qt5 REQUIRED COMPONENTS Core Network)

enable_testing()

set(PIDROID_INCLUDES
    ${PIDROID_ROOT}/include
    ${PIDROID_ROOT}/include/ysf
    ${PIDROID_ROOT}/include/utils
)

# --- Sources shared by several tests, compiled once -------------------------
add_library(pidroid_logger STATIC ${PIDROID_ROOT}/src/utils/Logger.cpp)
target_include_directories(pidroid_logger PUBLIC ${PIDROID_INCLUDES})
target_link_libraries(pidroid_logger PUBLIC Qt5::Core)

add_library(pidroid_ysf_core STATIC
    ${PIDROID_ROOT}/src/ysf/YSFUtils.cpp
    ${PIDROID_ROOT}/src/ysf/YSFFICH.cpp
    ${PIDROID_ROOT}/src/ysf/YSFConvolution.cpp
    ${PIDROID_ROOT}/src/ysf/Golay24128.cpp
    ${PIDROID_ROOT}/src/ysf/CRCenc.cpp
)
target_include_directories(pidroid_ysf_core PUBLIC ${PIDROID_INCLUDES})
target_link_libraries(pidroid_ysf_core PUBLIC pidroid_logger)

# --- Golay and CRC primitives ------------------------------------------------
add_executable(test_golay_crc
    test_golay_crc.cpp
    ${PIDROID_ROOT}/src/ysf/Golay24128.cpp
    ${PIDROID_ROOT}/src/ysf/CRCenc.cpp
)
target_include_directories(test_golay_crc PRIVATE ${PIDROID_INCLUDES})
add_test(NAME golay_crc COMMAND test_golay_crc)

# --- YSF transmit path: golden vectors ---------------------------------------
add_executable(test_ysf_tx_golden
    test_ysf_tx_golden.cpp
    ${PIDROID_ROOT}/src/ysf/YsfModeFramer.cpp
    ${PIDROID_ROOT}/src/ysf/YSFFrameBuilder.cpp
)
target_link_libraries(test_ysf_tx_golden PRIVATE pidroid_ysf_core)
add_test(NAME ysf_tx_golden
         COMMAND test_ysf_tx_golden --compare
                 ${CMAKE_CURRENT_SOURCE_DIR}/golden/ysf_tx_golden.bin)

# --- Vocoder profile: pinned YSF bytes (header-only, no Qt needed) -----------
add_executable(test_vocoder_profile test_vocoder_profile.cpp)
target_include_directories(test_vocoder_profile PRIVATE ${PIDROID_INCLUDES})
add_test(NAME vocoder_profile COMMAND test_vocoder_profile)

# --- YSF receive path: golden frames replayed through a fake reflector --------
# Needs Qt Network (localhost UDP) and moc for the two Q_OBJECT classes, so the
# headers are listed as sources and AUTOMOC is switched on for this target.
add_executable(test_ysf_rx_replay
    test_ysf_rx_replay.cpp
    ${PIDROID_ROOT}/src/ysf/YsfModeNetwork.cpp
    ${PIDROID_ROOT}/src/ysf/YSFNetwork.cpp
    ${PIDROID_ROOT}/include/core/ModeNetwork.h
    ${PIDROID_ROOT}/include/ysf/YSFNetwork.h
    ${PIDROID_ROOT}/include/ysf/YsfModeNetwork.h
)
set_target_properties(test_ysf_rx_replay PROPERTIES AUTOMOC ON)
target_link_libraries(test_ysf_rx_replay PRIVATE pidroid_ysf_core Qt5::Network)
add_test(NAME ysf_rx_replay
         COMMAND test_ysf_rx_replay
                 ${CMAKE_CURRENT_SOURCE_DIR}/golden/ysf_tx_golden.bin)

# --- Rewind packet layout (DMR terminal protocol) ----------------------------
add_executable(test_rewind_packet test_rewind_packet.cpp)
target_include_directories(test_rewind_packet PRIVATE ${PIDROID_INCLUDES})
add_test(NAME rewind_packet COMMAND test_rewind_packet)

# --- Rewind login/keepalive state machine (DMR terminal protocol) ------------
add_executable(test_rewind_session test_rewind_session.cpp)
target_include_directories(test_rewind_session PRIVATE ${PIDROID_INCLUDES})
add_test(NAME rewind_session COMMAND test_rewind_session)

# --- DmrNetwork against a fake BrandMeister terminal server (localhost) ------
add_executable(test_dmr_network
    test_dmr_network.cpp
    ${PIDROID_ROOT}/src/dmr/DmrNetwork.cpp
    ${PIDROID_ROOT}/include/core/ModeNetwork.h
    ${PIDROID_ROOT}/include/dmr/DmrNetwork.h
)
set_target_properties(test_dmr_network PROPERTIES AUTOMOC ON)
target_include_directories(test_dmr_network PRIVATE ${PIDROID_INCLUDES})
target_link_libraries(test_dmr_network PRIVATE pidroid_logger Qt5::Network)
add_test(NAME dmr_network COMMAND test_dmr_network)

# --- DMR transmit framing (no Qt): header, voice, terminator, link control ---
add_executable(test_dmr_tx test_dmr_tx.cpp)
target_include_directories(test_dmr_tx PRIVATE ${PIDROID_INCLUDES})
add_test(NAME dmr_tx COMMAND test_dmr_tx)

# --- AMBE-3000 reply framer (no Qt): reply lengths, DMR 9-byte encode reply -
add_executable(test_ambe_framer
    test_ambe_framer.cpp
    ${PIDROID_ROOT}/src/vocoder/AMBEFramer.cpp
)
target_include_directories(test_ambe_framer PRIVATE ${PIDROID_INCLUDES})
add_test(NAME ambe_framer COMMAND test_ambe_framer)

# --- BrandMeister talkgroup list: parsing, cache, download guard, snapshot ---
add_executable(test_dmr_talkgroups
    test_dmr_talkgroups.cpp
    ${PIDROID_ROOT}/src/core/DmrTalkgroups.cpp
    ${PIDROID_ROOT}/include/core/DmrTalkgroups.h
)
set_target_properties(test_dmr_talkgroups PROPERTIES AUTOMOC ON)
target_include_directories(test_dmr_talkgroups PRIVATE ${PIDROID_INCLUDES})
target_compile_definitions(test_dmr_talkgroups PRIVATE
    TG_SNAPSHOT="${PIDROID_ROOT}/gui/bm_talkgroups.json")
target_link_libraries(test_dmr_talkgroups PRIVATE pidroid_logger Qt5::Network)
add_test(NAME dmr_talkgroups COMMAND test_dmr_talkgroups)

# --- DMR receive decoder: replay of golden files built from real captures ----
add_executable(test_dmr_rx_decoder test_dmr_rx_decoder.cpp)
target_include_directories(test_dmr_rx_decoder PRIVATE ${PIDROID_INCLUDES})
add_test(NAME dmr_rx_decoder
         COMMAND test_dmr_rx_decoder
                 ${CMAKE_CURRENT_SOURCE_DIR}/golden/dmr_rx_golden_1.bin
                 ${CMAKE_CURRENT_SOURCE_DIR}/golden/dmr_rx_golden_2.bin)

# DmrNetwork receive scenario: tell the network test where the golden files are.
set_tests_properties(dmr_network PROPERTIES ENVIRONMENT
    "DMR_GOLDEN_1=${CMAKE_CURRENT_SOURCE_DIR}/golden/dmr_rx_golden_1.bin;DMR_GOLDEN_2=${CMAKE_CURRENT_SOURCE_DIR}/golden/dmr_rx_golden_2.bin")

# --- AppConfig mode and DMR settings (temp folders, never the real settings) -
add_executable(test_app_config
    test_app_config.cpp
    ${PIDROID_ROOT}/src/app/AppConfig.cpp
    ${PIDROID_ROOT}/include/app/AppConfig.h
)
target_include_directories(test_app_config PRIVATE ${PIDROID_INCLUDES})
target_link_libraries(test_app_config PRIVATE pidroid_logger)
add_test(NAME app_config_home   COMMAND test_app_config home)
add_test(NAME app_config_nohome COMMAND test_app_config nohome)

# --- QSO log store: ADIF reading, damage and repair, edit, clear, prompt ----
add_executable(test_qso_log_store
    test_qso_log_store.cpp
    ${PIDROID_ROOT}/src/core/QsoLogStore.cpp
    ${PIDROID_ROOT}/include/core/QsoLogStore.h
)
target_include_directories(test_qso_log_store PRIVATE ${PIDROID_INCLUDES})
target_link_libraries(test_qso_log_store PRIVATE Qt5::Core)
add_test(NAME qso_log_store COMMAND test_qso_log_store)

# --- Software receive gain (Qt-free) -----------------------------------------
add_executable(test_pcm_gain test_pcm_gain.cpp)
target_include_directories(test_pcm_gain PRIVATE ${PIDROID_INCLUDES})
add_test(NAME pcm_gain COMMAND test_pcm_gain)

# --- DMR and YSF playback cushion sizes (Qt-free) ----------------------------
add_executable(test_playback_buffer test_playback_buffer.cpp)
target_include_directories(test_playback_buffer PRIVATE ${PIDROID_INCLUDES})
add_test(NAME playback_buffer COMMAND test_playback_buffer)

# --- Receive leveler and gap edges (header-only, no Qt needed) ---------------
add_executable(test_rx_leveler test_rx_leveler.cpp)
target_include_directories(test_rx_leveler PRIVATE ${PIDROID_INCLUDES})
add_test(NAME rx_leveler COMMAND test_rx_leveler)

# --- Pitch concealer for lost packets (header-only, no Qt needed) ------------
add_executable(test_pitch_concealer test_pitch_concealer.cpp)
target_include_directories(test_pitch_concealer PRIVATE ${PIDROID_INCLUDES})
add_test(NAME pitch_concealer COMMAND test_pitch_concealer)

# --- Order of chip replies and fills in the decode thread (header-only) ------
add_executable(test_rx_tick_plan test_rx_tick_plan.cpp)
target_include_directories(test_rx_tick_plan PRIVATE ${PIDROID_INCLUDES})
add_test(NAME rx_tick_plan COMMAND test_rx_tick_plan)

# --- Capture files for record and replay (header-only, no Qt needed) ---------
add_executable(test_rewind_capture test_rewind_capture.cpp)
target_include_directories(test_rewind_capture PRIVATE ${PIDROID_INCLUDES})
add_test(NAME rewind_capture COMMAND test_rewind_capture)

# --- Receive recorder: WAV files and marks (header-only, no Qt needed) -------
add_executable(test_rx_recorder test_rx_recorder.cpp)
target_include_directories(test_rx_recorder PRIVATE ${PIDROID_INCLUDES})
add_test(NAME rx_recorder COMMAND test_rx_recorder)

# --- Transmit chain: level, limiter ceiling, high-pass (header only) ---------
add_executable(test_tx_leveler test_tx_leveler.cpp)
target_include_directories(test_tx_leveler PRIVATE ${PIDROID_INCLUDES})
add_test(NAME tx_leveler COMMAND test_tx_leveler)

# --- DMR login retry rule (header only) --------------------------------------
add_executable(test_login_retry test_login_retry.cpp)
target_include_directories(test_login_retry PRIVATE ${PIDROID_INCLUDES})
add_test(NAME login_retry COMMAND test_login_retry)
