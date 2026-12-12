#include <QCoreApplication>
#include <QObject>
#include <QTimer>
#include <gtest/gtest.h>
#include <qmultisignalwaiter.h>

#include <chrono>

class TestMultiObject : public QObject
{
    Q_OBJECT
public:
    void emitSignal1() { emit signal1(); }
    void emitSignal2() { emit signal2(); }
    void emitSignal1WithDelay(int delayMs)
    {
        QTimer::singleShot(delayMs, this, &TestMultiObject::emitSignal1);
    }
    void emitSignal2WithDelay(int delayMs)
    {
        QTimer::singleShot(delayMs, this, &TestMultiObject::emitSignal2);
    }

signals:
    void signal1();
    void signal2();
};

class TestQMultiSignalWaiter : public ::testing::Test
{
protected:
    void SetUp() override
    {
        if (!QCoreApplication::instance()) {
            int argc = 0;
            char *argv[] = {nullptr};
            m_app = std::make_unique<QCoreApplication>(argc, argv);
        }
        obj1 = new TestMultiObject();
        obj2 = new TestMultiObject();
    }

    void TearDown() override
    {
        delete obj1;
        delete obj2;
        if (m_app) {
            m_app.reset();
        }
    }

    TestMultiObject *obj1 = nullptr;
    TestMultiObject *obj2 = nullptr;
    std::unique_ptr<QCoreApplication> m_app;
};

TEST_F(TestQMultiSignalWaiter, WaitForAnySignal)
{
    QMultiSignalWaiter waiter;
    int idx1 = waiter.add(obj1, &TestMultiObject::signal1, "signal1");
    waiter.add(obj2, &TestMultiObject::signal2, "signal2");

    QTimer::singleShot(100, obj1, &TestMultiObject::emitSignal1);

    int result = waiter.wait(1000);
    EXPECT_EQ(result, idx1);
    EXPECT_TRUE(waiter.hasCapturedSignal());
    EXPECT_EQ(waiter.capturedIndex(), idx1);
    EXPECT_EQ(waiter.capturedName(), "signal1");
    EXPECT_EQ(waiter.waitStatus(), QMultiSignalWaiter::WaitStatus::Signal);
}

TEST_F(TestQMultiSignalWaiter, MultipleSignals)
{
    QMultiSignalWaiter waiter;
    waiter.add(obj1, &TestMultiObject::signal1, "signal1");
    waiter.add(obj2, &TestMultiObject::signal2, "signal2");

    QTimer::singleShot(50, obj2, &TestMultiObject::emitSignal2);
    QTimer::singleShot(100, obj1, &TestMultiObject::emitSignal1);

    int result = waiter.wait(1000);
    // Должен поймать signal2 (он первый)
    EXPECT_EQ(result, 1);
    EXPECT_EQ(waiter.capturedName(), "signal2");
}

TEST_F(TestQMultiSignalWaiter, Timeout)
{
    QMultiSignalWaiter waiter;
    waiter.add(obj1, &TestMultiObject::signal1);
    waiter.add(obj2, &TestMultiObject::signal2);

    int result = waiter.wait(100);
    EXPECT_EQ(result, -1);
    EXPECT_FALSE(waiter.hasCapturedSignal());
    EXPECT_EQ(waiter.waitStatus(), QMultiSignalWaiter::WaitStatus::Timeout);
}

TEST_F(TestQMultiSignalWaiter, Clear)
{
    QMultiSignalWaiter waiter;
    waiter.add(obj1, &TestMultiObject::signal1);
    waiter.add(obj2, &TestMultiObject::signal2);

    EXPECT_EQ(waiter.count(), 2);
    waiter.clear();
    EXPECT_EQ(waiter.count(), 0);
}

TEST_F(TestQMultiSignalWaiter, Remove)
{
    QMultiSignalWaiter waiter;
    int idx1 = waiter.add(obj1, &TestMultiObject::signal1, "signal1");
    waiter.add(obj2, &TestMultiObject::signal2, "signal2");

    EXPECT_EQ(waiter.count(), 2);

    // Удаляем первый сигнал
    waiter.remove(idx1);
    EXPECT_EQ(waiter.count(), 1);

    // Проверяем, что оставшийся сигнал работает
    // Используем новый waiter для чистоты
    QMultiSignalWaiter waiter2;
    waiter2.add(obj2, &TestMultiObject::signal2, "signal2");

    QTimer::singleShot(50, obj2, &TestMultiObject::emitSignal2);
    int result = waiter2.wait(500);

    EXPECT_EQ(result, 0);
    EXPECT_TRUE(waiter2.hasCapturedSignal());
    EXPECT_EQ(waiter2.capturedName(), "signal2");
}

TEST_F(TestQMultiSignalWaiter, RemoveAll)
{
    QMultiSignalWaiter waiter;
    waiter.add(obj1, &TestMultiObject::signal1, "signal1");
    waiter.add(obj2, &TestMultiObject::signal2, "signal2");
    waiter.add(obj1, &TestMultiObject::signal1, "signal1_again");

    EXPECT_EQ(waiter.count(), 3);

    // Удаляем все сигналы
    waiter.remove(0);
    waiter.remove(0);
    waiter.remove(0);

    EXPECT_EQ(waiter.count(), 0);

    // После удаления всех, wait должен вернуть -1
    int result = waiter.wait(100);
    EXPECT_EQ(result, -1);
    EXPECT_EQ(waiter.waitStatus(), QMultiSignalWaiter::WaitStatus::NoSignals);
}

TEST_F(TestQMultiSignalWaiter, RemoveAndAdd)
{
    QMultiSignalWaiter waiter;
    int idx1 = waiter.add(obj1, &TestMultiObject::signal1, "signal1");
    waiter.add(obj2, &TestMultiObject::signal2, "signal2");

    EXPECT_EQ(waiter.count(), 2);

    // Удаляем первый сигнал
    waiter.remove(idx1);
    EXPECT_EQ(waiter.count(), 1);

    // Добавляем новый сигнал
    int idx3 = waiter.add(obj1, &TestMultiObject::signal1, "signal1_new");
    EXPECT_EQ(idx3, 1);
    EXPECT_EQ(waiter.count(), 2);

    // Проверяем, что добавленный сигнал работает
    QTimer::singleShot(50, obj1, &TestMultiObject::emitSignal1);
    int result = waiter.wait(500);

    // Новый сигнал должен быть последним (индекс 1)
    EXPECT_EQ(result, 1);
    EXPECT_EQ(waiter.capturedName(), "signal1_new");
}

TEST_F(TestQMultiSignalWaiter, SignalBeforeWait)
{
    // Сигнал эмитится ДО вызова wait
    QMultiSignalWaiter waiter;
    waiter.add(obj1, &TestMultiObject::signal1, "signal1");
    waiter.add(obj2, &TestMultiObject::signal2, "signal2");

    obj1->emitSignal1();

    // Ждем немного для обработки событий
    QCoreApplication::processEvents();

    int result = waiter.wait(500);
    EXPECT_EQ(result, 0);
    EXPECT_EQ(waiter.capturedName(), "signal1");
}

TEST_F(TestQMultiSignalWaiter, CancelWait)
{
    QMultiSignalWaiter waiter;
    waiter.add(obj1, &TestMultiObject::signal1);
    waiter.add(obj2, &TestMultiObject::signal2);

    QTimer::singleShot(50, &waiter, &QMultiSignalWaiter::cancelWait);

    int result = waiter.wait(1000);
    EXPECT_EQ(result, -1);
    EXPECT_EQ(waiter.waitStatus(), QMultiSignalWaiter::WaitStatus::Canceled);
}

TEST_F(TestQMultiSignalWaiter, ReuseWaiter)
{
    // Повторный wait() не должен возвращать результат предыдущего ожидания
    QMultiSignalWaiter waiter;
    const int idx1 = waiter.add(obj1, &TestMultiObject::signal1, "signal1");
    const int idx2 = waiter.add(obj2, &TestMultiObject::signal2, "signal2");

    QTimer::singleShot(50, obj1, &TestMultiObject::emitSignal1);
    EXPECT_EQ(waiter.wait(500), idx1);

    QTimer::singleShot(50, obj2, &TestMultiObject::emitSignal2);
    EXPECT_EQ(waiter.wait(500), idx2);
}

TEST_F(TestQMultiSignalWaiter, ZeroTimeoutIsNonBlocking)
{
    QMultiSignalWaiter waiter;
    waiter.add(obj1, &TestMultiObject::signal1, "signal1");

    const auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(waiter.wait(0), -1);

    const auto elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_LT(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count(), 500);
    EXPECT_EQ(waiter.waitStatus(), QMultiSignalWaiter::WaitStatus::Timeout);
}

TEST_F(TestQMultiSignalWaiter, SenderDestroyed)
{
    auto *tempObj = new TestMultiObject();
    QMultiSignalWaiter waiter;
    waiter.add(tempObj, &TestMultiObject::signal1, "signal1");

    delete tempObj;

    EXPECT_EQ(waiter.wait(100), -1);
    EXPECT_EQ(waiter.waitStatus(), QMultiSignalWaiter::WaitStatus::SenderDestroyed);
}

TEST_F(TestQMultiSignalWaiter, SenderDestroyedWhileWaiting)
{
    auto *tempObj = new TestMultiObject();
    QMultiSignalWaiter waiter;
    waiter.add(tempObj, &TestMultiObject::signal1, "signal1");

    // Уничтожаем отправителя, пока wait() выполняется.
    QTimer::singleShot(50, [tempObj]() { delete tempObj; });

    EXPECT_EQ(waiter.wait(1000), -1);
    EXPECT_EQ(waiter.waitStatus(), QMultiSignalWaiter::WaitStatus::SenderDestroyed);
}

TEST_F(TestQMultiSignalWaiter, StringAdd)
{
    QMultiSignalWaiter waiter;
    EXPECT_EQ(waiter.add(obj1, "signal1()", "signal1"), 0);

    QTimer::singleShot(50, obj1, &TestMultiObject::emitSignal1);
    EXPECT_EQ(waiter.wait(500), 0);
}

#include "test_qmultisignalwaiter.moc"
