cmake_minimum_required(VERSION 3.16)
project(QSignalWaiter VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core)
set(CMAKE_PREFIX_PATH ${Qt6_DIR})

option(BUILD_SHARED_LIBS "Build shared libraries" ON)
option(BUILD_TESTS "Build tests" OFF)
option(BUILD_EXAMPLES "Build examples" OFF)

add_library(QSignalWaiter)

target_sources(QSignalWaiter
    PRIVATE
        src/qsignalwaiter.cpp
        src/qmultisignalwaiter.cpp
        include/qsignalwaiter.h
        include/qmultisignalwaiter.h
        include/qsignalwaiter_global.h
)

target_include_directories(QSignalWaiter
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(QSignalWaiter
    PUBLIC
        Qt6::Core
)

set_target_properties(QSignalWaiter PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
)

include(GenerateExportHeader)
generate_export_header(QSignalWaiter
    BASE_NAME QSIGNALWAITER
    EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/qsignalwaiter_export.h
)

include(GNUInstallDirs)
install(TARGETS QSignalWaiter
    EXPORT QSignalWaiterTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(FILES
    include/qsignalwaiter.h
    include/qmultisignalwaiter.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/qsignalwaiter
)

include(CMakePackageConfigHelpers)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/QSignalWaiterConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY AnyNewerVersion
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/QSignalWaiterConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/QSignalWaiterConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QSignalWaiter
    PATH_VARS
        CMAKE_INSTALL_INCLUDEDIR
        CMAKE_INSTALL_LIBDIR
)

install(
    FILES
        ${CMAKE_CURRENT_BINARY_DIR}/QSignalWaiterConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/QSignalWaiterConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QSignalWaiter
)

install(EXPORT QSignalWaiterTargets
    NAMESPACE QSignalWaiter::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QSignalWaiter
)

if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
