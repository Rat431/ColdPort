# Copyright (c) 2026 Rat431 development
# MIT License
# SPDX-License-Identifier: MIT
# See LICENSE for the full license text.
cmake_minimum_required(VERSION 3.21)
project(ColdPort VERSION 1.7.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/forms")
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Network)
qt_add_executable(ColdPort WIN32
    src/main.cpp src/mainwindow.cpp src/mainwindow.h
    src/ruledialog.cpp src/ruledialog.h src/ruleconfig.cpp src/ruleconfig.h
    src/forwarder.cpp src/forwarder.h src/ruleworker.cpp src/ruleworker.h forms/mainwindow.ui forms/ruledialog.ui
    src/internetdialog.cpp src/internetdialog.h forms/internetdialog.ui
    src/piamonitor.cpp src/piamonitor.h src/vpnadapter.cpp src/vpnadapter.h)
target_link_libraries(ColdPort PRIVATE Qt6::Widgets Qt6::Network)
if(MSVC)
    target_compile_options(ColdPort PRIVATE /W4 /utf-8)
else()
    target_compile_options(ColdPort PRIVATE -Wall -Wextra -Wpedantic)
endif()
install(TARGETS ColdPort RUNTIME DESTINATION bin)
install(FILES LICENSE DESTINATION share/ColdPort)
include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.2 QUIET COMPONENTS Test)
    if(TARGET Qt6::Test)
        qt_add_executable(forwarder_tests tests/forwarder_tests.cpp src/forwarder.cpp src/forwarder.h src/ruleconfig.cpp src/ruleconfig.h src/ruleworker.cpp src/ruleworker.h)
        target_include_directories(forwarder_tests PRIVATE src)
        target_link_libraries(forwarder_tests PRIVATE Qt6::Network Qt6::Test)
        add_test(NAME forwarder_tests COMMAND forwarder_tests)
        qt_add_executable(piamonitor_tests tests/piamonitor_tests.cpp
            src/piamonitor.cpp src/piamonitor.h src/vpnadapter.cpp src/vpnadapter.h src/ruleconfig.cpp src/ruleconfig.h src/forwarder.cpp src/forwarder.h)
        target_include_directories(piamonitor_tests PRIVATE src)
        target_link_libraries(piamonitor_tests PRIVATE Qt6::Network Qt6::Test)
        add_test(NAME piamonitor_tests COMMAND piamonitor_tests)
        qt_add_executable(ruledialog_tests tests/ruledialog_tests.cpp
            src/ruledialog.cpp src/ruledialog.h src/ruleconfig.cpp src/ruleconfig.h src/vpnadapter.cpp src/vpnadapter.h forms/ruledialog.ui)
        target_include_directories(ruledialog_tests PRIVATE src)
        target_link_libraries(ruledialog_tests PRIVATE Qt6::Widgets Qt6::Network Qt6::Test)
        add_test(NAME ruledialog_tests COMMAND ruledialog_tests)
        set_tests_properties(ruledialog_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        qt_add_executable(internetdialog_tests tests/internetdialog_tests.cpp
            src/internetdialog.cpp src/internetdialog.h src/ruleconfig.cpp src/ruleconfig.h forms/internetdialog.ui)
        target_include_directories(internetdialog_tests PRIVATE src)
        target_link_libraries(internetdialog_tests PRIVATE Qt6::Widgets Qt6::Network Qt6::Test)
        add_test(NAME internetdialog_tests COMMAND internetdialog_tests)
        set_tests_properties(internetdialog_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        qt_add_executable(mainwindow_tests tests/mainwindow_tests.cpp
            src/mainwindow.cpp src/mainwindow.h forms/mainwindow.ui
            src/ruledialog.cpp src/ruledialog.h forms/ruledialog.ui
            src/ruleconfig.cpp src/ruleconfig.h src/vpnadapter.cpp src/vpnadapter.h
            src/piamonitor.cpp src/piamonitor.h src/forwarder.cpp src/forwarder.h
            src/ruleworker.cpp src/ruleworker.h src/internetdialog.cpp src/internetdialog.h forms/internetdialog.ui)
        target_include_directories(mainwindow_tests PRIVATE src)
        target_link_libraries(mainwindow_tests PRIVATE Qt6::Widgets Qt6::Network Qt6::Test)
        if(MSVC)
            target_compile_options(mainwindow_tests PRIVATE /utf-8)
        endif()
        add_test(NAME mainwindow_tests COMMAND mainwindow_tests)
        set_tests_properties(mainwindow_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
    endif()
endif()
