find_package(GTest REQUIRED)

add_executable(QSignalWaiterTests
    test_qsignalwaiter.cpp
    test_qmultisignalwaiter.cpp
)

target_link_libraries(QSignalWaiterTests
    PRIVATE
        QSignalWaiter
        GTest::gtest
        GTest::gtest_main
)

qsignalwaiter_enable_warnings(QSignalWaiterTests)

include(GoogleTest)
gtest_discover_tests(QSignalWaiterTests)

# Корутинные тесты собираются с C++20 и не влияют на проверку C++17-совместимости
# основного API.
if(TARGET QSignalWaiter::Coroutines)
    add_executable(QSignalWaiterCoroutineTests
        test_qsignalcoroutine.cpp
    )

    target_link_libraries(QSignalWaiterCoroutineTests
        PRIVATE
            QSignalWaiter::Coroutines
            GTest::gtest
            GTest::gtest_main
    )

    qsignalwaiter_enable_warnings(QSignalWaiterCoroutineTests)
    gtest_discover_tests(QSignalWaiterCoroutineTests)
endif()
