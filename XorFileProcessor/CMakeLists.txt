cmake_minimum_required(VERSION 3.16)
project(XorFileProcessor LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Core)

add_executable(XorFileProcessor
    main.cpp
    mainwindow.cpp
    mainwindow.h
    fileprocessor.cpp
    fileprocessor.h
)

target_link_libraries(XorFileProcessor PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Core
)

if(WIN32)
    set_target_properties(XorFileProcessor PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
