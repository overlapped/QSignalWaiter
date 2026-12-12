#include <QCoreApplication>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <gtest/gtest.h>
#include <qsignalwaiter.h>

// Тестовый класс для эмиссии сигналов
class TestObject : public QObject
{
    Q_OBJECT
public:
    void emitSignal() { emit testSignal(); }
    void emitSignalInt(int value) { emit testSignalInt(value); }
    void emitSignalWithDelay(int delayMs)
    {
        QTimer::singleShot(delayMs, this, &TestObject::emitSignal);
    }

signals:
    void testSignal();
    void testSignalInt(int);
};

// Фикстура для тестов
class TestQSignalWaiter : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // Создаем приложение для обработки событий, если его нет
        if (!QCoreApplication::instance()) {
            int argc = 0;
            char *argv[] = {nullptr};
            m_app = std::make_unique<QCoreApplication>(argc, argv);
        }
        obj = new TestObject();
    }

    void TearDown() override
    {
        delete obj;
        if (m_app) {
            m_app.reset();
        }
    }

    TestObject *obj = nullptr;
    std::unique_ptr<QCoreApplication> m_app;
};

TEST_F(TestQSignalWaiter, WaitForSignal)
{
    QSignalWaiter waiter(obj, &TestObject::testSignal);
    QTimer::singleShot(100, obj, &TestObject::emitSignal);

    bool result = waiter.wait(1000);
    EXPECT_TRUE(result);
    EXPECT_TRUE(waiter.hasCapturedSignal());
    EXPECT_EQ(waiter.waitStatus(), QSignalWaiter::WaitStatus::Signal);
}

TEST_F(TestQSignalWaiter, WaitTimeout)
{
    QSignalWaiter waiter(obj, &TestObject::testSignal);

    bool result = waiter.wait(100);
    EXPECT_FALSE(result);
    EXPECT_FALSE(waiter.hasCapturedSignal());
    EXPECT_EQ(waiter.waitStatus(), QSignalWaiter::WaitStatus::Timeout);
}

TEST_F(TestQSignalWaiter, StaticMethod)
{
    QTimer::singleShot(100, obj, &TestObject::emitSignal);

    bool result = QSignalWaiter::wait(obj, &TestObject::testSignal, 1000);
    EXPECT_TRUE(result);
}

TEST_F(TestQSignalWaiter, ElapsedTime)
{
    QSignalWaiter waiter(obj, &TestObject::testSignal);
    QTimer::singleShot(200, obj, &TestObject::emitSignal);

    waiter.wait(1000);
    auto elapsed = waiter.elapsedTime();
    EXPECT_GE(elapsed.count(), 200);
    EXPECT_LE(elapsed.count(), 300);
}

TEST_F(TestQSignalWaiter, SenderDestroyed)
{
    auto *tempObj = new TestObject();
    QSignalWaiter waiter(tempObj, &TestObject::testSignal);

    delete tempObj;

    bool result = waiter.wait(100);
    EXPECT_FALSE(result);
    EXPECT_EQ(waiter.waitStatus(), QSignalWaiter::WaitStatus::SenderDestroyed);
}

TEST_F(TestQSignalWaiter, SenderDestroyedWhileWaiting)
{
    auto *tempObj = new TestObject();
    QSignalWaiter waiter(tempObj, &TestObject::testSignal);

    // Уничтожаем отправителя, пока wait() выполняется.
    QTimer::singleShot(50, [tempObj]() { delete tempObj; });

    EXPECT_FALSE(waiter.wait(1000));
    EXPECT_EQ(waiter.waitStatus(), QSignalWaiter::WaitStatus::SenderDestroyed);
}

TEST_F(TestQSignalWaiter, MultipleSignals)
{
    // Проверяем, что можно использовать один waiter несколько раз
    QSignalWaiter waiter(obj, &TestObject::testSignal);

    // Первый раз
    QTimer::singleShot(50, obj, &TestObject::emitSignal);
    bool result1 = waiter.wait(500);
    EXPECT_TRUE(result1);

    // Второй раз
    QTimer::singleShot(50, obj, &TestObject::emitSignal);
    bool result2 = waiter.wait(500);
    EXPECT_TRUE(result2);
}

TEST_F(TestQSignalWaiter, SignalWithParameters)
{
    // Проверяем, что сигналы с параметрами работают
    QSignalWaiter waiter(obj, &TestObject::testSignalInt);

    QTimer::singleShot(100, obj, [this]() { obj->emitSignalInt(42); });

    bool result = waiter.wait(1000);
    EXPECT_TRUE(result);
}

TEST_F(TestQSignalWaiter, ZeroTimeout)
{
    // Таймаут 0 должен сразу вернуть false
    QSignalWaiter waiter(obj, &TestObject::testSignal);

    bool result = waiter.wait(0);
    EXPECT_FALSE(result);
    EXPECT_EQ(waiter.waitStatus(), QSignalWaiter::WaitStatus::Timeout);
}

TEST_F(TestQSignalWaiter, CancelWait)
{
    QSignalWaiter waiter(obj, &TestObject::testSignal);

    // Отменяем через таймер
    QTimer::singleShot(50, &waiter, &QSignalWaiter::cancelWait);

    bool result = waiter.wait(1000);
    EXPECT_FALSE(result);
    EXPECT_EQ(waiter.waitStatus(), QSignalWaiter::WaitStatus::Canceled);
}

TEST_F(TestQSignalWaiter, StringConstructor)
{
    // Строковый конструктор не должен выбираться шаблоном
    QSignalWaiter waiter(obj, "testSignal()");

    QTimer::singleShot(50, obj, &TestObject::emitSignal);

    EXPECT_TRUE(waiter.wait(500));
    EXPECT_EQ(waiter.capturedSignalSignature(), QByteArray("testSignal()"));
}

#include "test_qsignalwaiter.moc"
