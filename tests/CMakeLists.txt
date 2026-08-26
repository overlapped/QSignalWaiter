# Находим Google Test
find_package(GTest REQUIRED)

# Создаем список тестовых файлов
set(TEST_SOURCES
    test_qsignalwaiter.cpp
    test_qmultisignalwaiter.cpp
)

# Добавляем тесты для корутин если поддерживаются
if(BUILD_COROUTINES)
    list(APPEND TEST_SOURCES test_qcoroutinesignalwaiter.cpp)
endif()

# Создаем исполняемый файл тестов
add_executable(QSignalWaiterTests ${TEST_SOURCES})

# Подключаем библиотеки
target_link_libraries(QSignalWaiterTests
    PRIVATE
        QSignalWaiter
        GTest::gtest
        GTest::gtest_main
        Qt6::Core
)

# Добавляем пути для include
target_include_directories(QSignalWaiterTests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../include
        ${CMAKE_CURRENT_BINARY_DIR}
)

# Добавляем флаги корутин для тестов если поддерживаются
if(BUILD_COROUTINES)
    target_compile_options(QSignalWaiterTests PRIVATE ${COROUTINE_FLAG})
endif()

# Включаем AUTOMOC для автоматической генерации MOC файлов
set_target_properties(QSignalWaiterTests PROPERTIES
    AUTOMOC ON
    AUTOUIC OFF
    AUTORCC OFF
    AUTOMOC_MOC_OPTIONS "--no-notes"
)

# Включаем тесты
include(GoogleTest)
gtest_discover_tests(QSignalWaiterTests)
