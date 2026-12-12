set(QSIGNALWAITER_EXAMPLES
    simple_example
    multi_example
    async_example
    benchmark
    test_scenario
)

foreach(example IN LISTS QSIGNALWAITER_EXAMPLES)
    add_executable(${example} ${example}.cpp)
    target_link_libraries(${example} PRIVATE QSignalWaiter)
    qsignalwaiter_enable_warnings(${example})
endforeach()

# Корутинный пример требует C++20, поэтому линкуется с отдельной целью.
if(TARGET QSignalWaiter::Coroutines)
    add_executable(coroutine_example coroutine_example.cpp)
    target_link_libraries(coroutine_example PRIVATE QSignalWaiter::Coroutines)
    qsignalwaiter_enable_warnings(coroutine_example)
endif()
