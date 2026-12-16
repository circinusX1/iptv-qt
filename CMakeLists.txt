cmake_minimum_required(VERSION 3.16)
project(IPTVBrowser VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia MultimediaWidgets)

# Optional: Qt WebEngine for proper Chromecast support
find_package(Qt6 QUIET COMPONENTS WebEngineWidgets)
if(TARGET Qt6::WebEngineWidgets)
    message(STATUS "Qt WebEngine found — Chromecast support enabled")
    set(HAVE_WEBENGINE TRUE)
else()
    message(STATUS "Qt WebEngine NOT found — Chromecast will fall back to browser")
    set(HAVE_WEBENGINE FALSE)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

qt_add_executable(iptv-browser
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
)

target_link_libraries(iptv-browser PRIVATE
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::MultimediaWidgets
)

if(HAVE_WEBENGINE)
    target_link_libraries(iptv-browser PRIVATE Qt6::WebEngineWidgets)
    target_compile_definitions(iptv-browser PRIVATE HAVE_WEBENGINE)
endif()

# Create bin/ folder and copy the executable there after build
set(BIN_DIR "${CMAKE_SOURCE_DIR}/bin")
add_custom_command(TARGET iptv-browser POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${BIN_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:iptv-browser> "${BIN_DIR}/"
    COMMENT "Copying iptv-browser to ${BIN_DIR}"
    VERBATIM
)
