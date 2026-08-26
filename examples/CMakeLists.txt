# Флаг для корутин (если поддерживается)
if(BUILD_COROUTINES)
    set(COROUTINE_FLAG)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        set(COROUTINE_FLAG "/await")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        set(COROUTINE_FLAG "-fcoroutines")
    endif()
endif()

# Пример 1: Простой QSignalWaiter
add_executable(simple_example simple_example.cpp)
target_link_libraries(simple_example PRIVATE QSignalWaiter Qt6::Core)
target_include_directories(simple_example PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)

# Пример 2: QMultiSignalWaiter
add_executable(multi_example multi_example.cpp)
target_link_libraries(multi_example PRIVATE QSignalWaiter Qt6::Core)
target_include_directories(multi_example PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)

# Пример 3: Корутины (если поддерживаются)
if(BUILD_COROUTINES)
    add_executable(coroutine_example coroutine_example.cpp)
    target_link_libraries(coroutine_example PRIVATE SignalWaiter Qt6::Core)
    target_include_directories(coroutine_example PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)
    target_compile_options(coroutine_example PRIVATE ${COROUTINE_FLAG})
    
    # Включаем MOC для Q_OBJECT
    qt6_wrap_cpp(coroutine_example_MOC coroutine_example.cpp)
    target_sources(coroutine_example PRIVATE ${coroutine_example_MOC})
endif()

# Пример 4: Асинхронный с QTimer
add_executable(async_example async_example.cpp)
target_link_libraries(async_example PRIVATE QSignalWaiter Qt6::Core)
target_include_directories(async_example PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)

# Пример 5: Тестовый сценарий
# add_executable(test_scenario test_scenario.cpp)
# target_link_libraries(test_scenario PRIVATE QSignalWaiter Qt6::Core)
# target_include_directories(test_scenario PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)

# Пример 6: Бенчмарк
# add_executable(benchmark benchmark.cpp)
# target_link_libraries(benchmark PRIVATE QSignalWaiter Qt6::Core)
# target_include_directories(benchmark PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)
