#include <gtest/gtest.h>
#include <QSignalWaiter>
#include <QTimer>
#include <QCoreApplication>

class TestCoroutineObject : public QObject {
    Q_OBJECT
public:
    void emitSignal() { emit testSignal(); }
    void emitSignalWithData(int value) { emit testSignalWithData(value); }
    
signals:
    void testSignal();
    void testSignalWithData(int);
};

TEST(TestCoroutineSignalWaiter, SimpleWait) {
    QCoreApplication app;
    TestCoroutineObject obj;
    
    auto task = []() -> SignalWaiter::Task<bool> {
        TestCoroutineObject obj;
        QTimer::singleShot(100, &obj, &TestCoroutineObject::emitSignal);
        
        bool result = co_await SignalWaiter::asyncWait(&obj, &TestCoroutineObject::testSignal, 1000);
        co_return result;
    }();
    
    bool result = task.get();
    EXPECT_TRUE(result);
}

TEST(TestCoroutineSignalWaiter, Timeout) {
    auto task = []() -> SignalWaiter::Task<bool> {
        TestCoroutineObject obj;
        
        bool result = co_await SignalWaiter::asyncWait(&obj, &TestCoroutineObject::testSignal, 100);
        co_return result;
    }();
    
    bool result = task.get();
    EXPECT_FALSE(result);
}

TEST(TestCoroutineSignalWaiter, MultiSignal) {
    auto task = []() -> SignalWaiter::Task<int> {
        TestCoroutineObject obj1, obj2;
        
        QTimer::singleShot(100, &obj1, &TestCoroutineObject::emitSignal);
        QTimer::singleShot(200, &obj2, &TestCoroutineObject::emitSignal);
        
        auto result = co_await SignalWaiter::asyncWaitAny(
            1000,
            &obj1, &TestCoroutineObject::testSignal, "signal1",
            &obj2, &TestCoroutineObject::testSignal, "signal2"
        );
        
        co_return result.index;
    }();
    
    int index = task.get();
    EXPECT_GE(index, 0);
}

TEST(TestCoroutineSignalWaiter, Pipeline) {
    auto pipelineTask = []() -> SignalWaiter::Task<int> {
        TestCoroutineObject obj1, obj2;
        QTimer::singleShot(100, &obj1, &TestCoroutineObject::emitSignal);
        
        bool result1 = co_await SignalWaiter::asyncWait(&obj1, &TestCoroutineObject::testSignal);
        EXPECT_TRUE(result1);
        
        QTimer::singleShot(100, &obj2, &TestCoroutineObject::emitSignal);
        bool result2 = co_await SignalWaiter::asyncWait(&obj2, &TestCoroutineObject::testSignal);
        EXPECT_TRUE(result2);
        
        co_return 42;
    }();
    
    int result = pipelineTask.get();
    EXPECT_EQ(result, 42);
}

TEST(TestCoroutineSignalWaiter, Cancellation) {
    auto task = []() -> SignalWaiter::Task<bool> {
        TestCoroutineObject obj;
        
        auto awaiter = SignalWaiter::asyncWait(&obj, &TestCoroutineObject::testSignal, 5000);
        awaiter.cancel();
        
        bool result = co_await awaiter;
        co_return result;
    }();
    
    bool result = task.get();
    EXPECT_FALSE(result);
}

#include "test_qcoroutinesignalwaiter.moc"