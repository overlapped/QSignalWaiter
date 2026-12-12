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
