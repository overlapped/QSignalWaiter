cmake_minimum_required(VERSION 3.21)

project(QSignalWaiter VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Core)

option(BUILD_SHARED_LIBS "Build shared libraries" ON)
option(BUILD_TESTS "Build tests" OFF)
option(BUILD_EXAMPLES "Build examples" OFF)

include(GNUInstallDirs)

# Включает предупреждения для указанной цели.
# Используется для библиотеки, тестов и примеров.
function(qsignalwaiter_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(QSignalWaiter)
add_library(QSignalWaiter::QSignalWaiter ALIAS QSignalWaiter)

target_sources(QSignalWaiter
    PRIVATE
        src/qsignalwaiter.cpp
        src/qmultisignalwaiter.cpp
        include/qsignalwaiter.h
        include/qmultisignalwaiter.h
        include/qsignalwaiter_global.h
)

target_compile_features(QSignalWaiter PUBLIC cxx_std_17)

# QSIGNALWAITER_LIBRARY включает экспорт символов при сборке библиотеки
# (см. include/qsignalwaiter_global.h).
target_compile_definitions(QSignalWaiter PRIVATE QSIGNALWAITER_LIBRARY)

target_include_directories(QSignalWaiter
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(QSignalWaiter
    PUBLIC
        Qt6::Core
)

qsignalwaiter_enable_warnings(QSignalWaiter)

set_target_properties(QSignalWaiter PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
)

install(TARGETS QSignalWaiter
    EXPORT QSignalWaiterTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES
    include/qsignalwaiter.h
    include/qmultisignalwaiter.h
    include/qsignalwaiter_global.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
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
