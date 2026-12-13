cmake_minimum_required(VERSION 3.16)
project(PiDroid VERSION 3.0.3)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Optimised by default. -O2 only: asserts stay active, as in the tested
# builds. Debug builds: ./build.sh Debug
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

# Qt5 comes from the system install: /usr/lib/<multiarch>/cmake (aarch64 on the
# Pi, x86_64 on the laptop). An explicit -DCMAKE_PREFIX_PATH (build.sh sets one
# when PIDROID_QT_PREFIX is given) takes precedence.
if(NOT CMAKE_PREFIX_PATH AND CMAKE_LIBRARY_ARCHITECTURE
   AND EXISTS "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/cmake/Qt5")
    set(CMAKE_PREFIX_PATH "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/cmake")
endif()

find_package(Qt5 REQUIRED COMPONENTS Core Widgets Network Multimedia)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/gui)

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include/core
    ${CMAKE_CURRENT_SOURCE_DIR}/include/gui
    ${CMAKE_CURRENT_SOURCE_DIR}/include/utils
    ${CMAKE_CURRENT_SOURCE_DIR}/include/ysf
    ${CMAKE_CURRENT_SOURCE_DIR}/include/vocoder
    ${CMAKE_CURRENT_SOURCE_DIR}/include/app
)

# Only headers that contain Q_OBJECT need to be listed here (AUTOMOC must
# see them). Plain headers are found through include_directories.
set(HEADERS
    include/gui/MainWindow.h
    include/gui/ScreenFit.h
    include/gui/QsoLogDialog.h
    include/gui/SettingsDialog.h
    include/gui/LogoBadge.h
    include/gui/StatusLight.h
    include/gui/DashboardTheme.h
    include/gui/DialMeter.h
    include/gui/LastHeardWidget.h
    include/app/AppConfig.h
    include/core/PipelineController.h
    include/core/TxSession.h
    include/core/TxLeveler.h
    include/core/RxSession.h
    include/core/DoHResolver.h
    include/core/DmrDirectory.h
    include/core/QsoLogStore.h
    include/core/DmrTalkgroups.h
    include/core/ModeNetwork.h
    include/dmr/DmrNetwork.h
    include/dmr/LoginRetryPolicy.h
    include/dmr/DmrModeFramer.h
    include/ysf/YSFNetwork.h
    include/ysf/YsfModeNetwork.h
    include/ysf/YsfReflectorList.h
    include/vocoder/AMBEHardwareModule.h
    include/vocoder/AMBEVocoder.h
)

set(SOURCES
    src/main.cpp
    src/app/AppConfig.cpp
    src/gui/MainWindow.cpp
    src/gui/QsoLogDialog.cpp
    src/gui/SettingsDialog.cpp
    src/gui/LogoBadge.cpp
    src/gui/StatusLight.cpp
    src/gui/DialMeter.cpp
    src/gui/LastHeardWidget.cpp
    gui/MainWindow.ui
    gui/talkgroups.qrc
    gui/SettingsDialog.ui
    src/core/PipelineController.cpp
    src/core/TxSession.cpp
    src/core/RxSession.cpp
    src/core/DoHResolver.cpp
    src/core/DmrDirectory.cpp
    src/core/QsoLogStore.cpp
    src/core/DmrTalkgroups.cpp
    src/dmr/DmrNetwork.cpp
    src/utils/Logger.cpp
    src/ysf/YSFNetwork.cpp
    src/ysf/YsfModeNetwork.cpp
    src/ysf/YsfModeFramer.cpp
    src/ysf/YsfReflectorList.cpp
    src/ysf/YSFUtils.cpp
    src/ysf/YSFFrameBuilder.cpp
    src/ysf/YSFFICH.cpp
    src/ysf/YSFConvolution.cpp
    src/ysf/Golay24128.cpp
    src/ysf/CRCenc.cpp
    src/vocoder/AMBEFramer.cpp
    src/vocoder/AMBEHardwareModule.cpp
    src/vocoder/AMBEEngine.cpp
    src/vocoder/AMBEVocoder.cpp
    src/vocoder/DVStick30Enumerator.cpp
)

set_source_files_properties(src/vocoder/AMBEHardwareModule.cpp PROPERTIES SKIP_AUTOMOC ON)

add_executable(pidroid ${SOURCES} ${HEADERS})

target_link_libraries(pidroid
    Qt5::Core
    Qt5::Widgets
    Qt5::Network
    Qt5::Multimedia
)
