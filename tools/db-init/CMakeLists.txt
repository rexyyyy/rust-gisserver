cmake_minimum_required(VERSION 3.16)

project(rgs-db-init LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC OFF)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Sql)

add_executable(rgs-db-init WIN32
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
    src/sqlrunner.cpp
    src/sqlrunner.h
)

target_link_libraries(rgs-db-init PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Sql
)
