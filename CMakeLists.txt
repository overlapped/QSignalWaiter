cmake_minimum_required(VERSION 3.21)

project(QSignalWaiter VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Core)

option(BUILD_SHARED_LIBS "Build shared libraries" ON)
option(BUILD_TESTS "Build tests" OFF)
option(BUILD_EXAMPLES "Build examples" OFF)
option(ENABLE_CLANG_TIDY "Run clang-tidy during build" OFF)
option(QSIGNALWAITER_ENABLE_COROUTINES "Install C++20 coroutine adapter" ON)

if(ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXECUTABLE NAMES clang-tidy)

    if(CLANG_TIDY_EXECUTABLE)
        set(CMAKE_CXX_CLANG_TIDY "${CLANG_TIDY_EXECUTABLE}")
    else()
        message(WARNING "ENABLE_CLANG_TIDY requested, but clang-tidy was not found")
    endif()
endif()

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

# Корутинный слой: заголовочная INTERFACE-цель на C++20.
# Базовая библиотека остаётся на C++17, поэтому стандарт повышается только
# для потребителей, которые явно линкуются с QSignalWaiter::Coroutines.
if(QSIGNALWAITER_ENABLE_COROUTINES)
    if("cxx_std_20" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
        add_library(QSignalWaiterCoroutines INTERFACE)
        add_library(QSignalWaiter::Coroutines ALIAS QSignalWaiterCoroutines)

        # В установленном пакете цель должна называться QSignalWaiter::Coroutines,
        # как и её alias в дереве сборки.
        set_target_properties(QSignalWaiterCoroutines PROPERTIES EXPORT_NAME Coroutines)

        target_link_libraries(QSignalWaiterCoroutines
            INTERFACE
                QSignalWaiter
        )

        target_compile_features(QSignalWaiterCoroutines
            INTERFACE
                cxx_std_20
        )

        target_sources(QSignalWaiterCoroutines
            INTERFACE
                $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/qsignalcoroutine.h>
                $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/qsignalcoroutine.h>
        )

        install(TARGETS QSignalWaiterCoroutines
            EXPORT QSignalWaiterTargets
        )

        install(FILES
            include/qsignalcoroutine.h
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        )
    else()
        message(WARNING
            "QSIGNALWAITER_ENABLE_COROUTINES: компилятор не поддерживает C++20, "
            "цель QSignalWaiter::Coroutines не создана")
    endif()
endif()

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

# Вспомогательные цели для локальной разработки.
find_program(CLANG_FORMAT_EXECUTABLE NAMES clang-format)
if(CLANG_FORMAT_EXECUTABLE)
    file(GLOB_RECURSE QSIGNALWAITER_FORMAT_SOURCES
        CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/include/*.h
        ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/examples/*.cpp
    )

    add_custom_target(format
        COMMAND ${CLANG_FORMAT_EXECUTABLE} -i ${QSIGNALWAITER_FORMAT_SOURCES}
        COMMENT "Форматирование исходников clang-format"
        VERBATIM
    )
endif()

find_program(DOXYGEN_EXECUTABLE NAMES doxygen)
if(DOXYGEN_EXECUTABLE)
    add_custom_target(docs
        COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMMENT "Генерация документации Doxygen"
        VERBATIM
    )
endif()

if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
