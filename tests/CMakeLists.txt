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
