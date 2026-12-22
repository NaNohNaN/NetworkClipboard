cmake_minimum_required(VERSION 3.16)
project(NetworkClipboard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
find_package(OpenSSL REQUIRED)

qt_add_executable(NetworkClipboard MANUAL_FINALIZATION
    src/main.cpp
    src/ui/MainWindow.cpp
    src/ui/SettingsDialog.cpp
    src/ui/ActionsDialog.cpp
    src/ui/WarningLayout.cpp
    src/clipboard/ClipboardMonitor.cpp
    src/net/PeerRelay.cpp
    src/net/PacketCipher.cpp
    src/net/LanRoute.cpp
    src/settings/Settings.cpp
    src/settings/SecretStore.cpp
    src/resources.qrc
)

target_include_directories(NetworkClipboard PRIVATE src)
target_link_libraries(NetworkClipboard PRIVATE Qt6::Widgets Qt6::Network OpenSSL::Crypto)

if(WIN32)
    set(ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/src/icon.ico")
    string(REPLACE "\\" "/" ICON_PATH "${ICON_PATH}")
    configure_file(src/app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)
    target_sources(NetworkClipboard PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
    target_link_libraries(NetworkClipboard PRIVATE crypt32 iphlpapi ws2_32)
elseif(APPLE)
    target_link_libraries(NetworkClipboard PRIVATE "-framework Security" "-framework CoreFoundation")
endif()

if(MINGW)
    target_link_options(NetworkClipboard PRIVATE -static)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        set_target_properties(NetworkClipboard PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
    target_link_libraries(NetworkClipboard PRIVATE PkgConfig::LIBSECRET)
    target_link_options(NetworkClipboard PRIVATE -static-libgcc -static-libstdc++)
endif()

qt_finalize_target(NetworkClipboard)
