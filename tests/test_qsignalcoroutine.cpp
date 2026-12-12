#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QEventLoop>
#include <QObject>
#include <QThread>
#include <QTimer>

#include <qsignalcoroutine.h>

#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>

using namespace QSignalWaiterCoro;

/// @brief Отправитель сигналов для корутинных тестов.
class TestCoroutineObject : public QObject
{
    Q_OBJECT

public:
    /// @brief Испускает сигнал без параметров.
    void emitSignal() { emit testSignal(); }

    /// @brief Испускает сигнал с параметром.
    /// @param value Передаваемое значение.
    void emitSignalWithValue(const QString &value) { emit testSignalWithValue(value); }

    /// @brief Испускает сигнал с параметром через delayMs миллисекунд.
    void emitSignalWithDelay(int delayMs)
    {
        QTimer::singleShot(delayMs, this, &TestCoroutineObject::emitSignal);
    }

    /// @brief Испускает сигнал с параметром через delayMs миллисекунд.
    /// @param delayMs Задержка в миллисекундах.
    /// @param value Передаваемое значение.
    void emitSignalWithDelay(int delayMs, const QString &value)
    {
        QTimer::singleShot(delayMs, this, [this, value] { emit testSignalWithValue(value); });
    }

signals:
    /// @brief Сигнал без параметров.
    void testSignal();

    /// @brief Сигнал с параметром.
    /// @param value Передаваемое значение.
    void testSignalWithValue(const QString &value);
};

namespace
{

/// @brief Задержка на msec миллисекунд через сигнал QTimer::timeout.
Task<void> delay(int msec)
{
    QTimer timer;
    timer.setSingleShot(true);
    timer.start(msec);

    co_await waitSignal(&timer, &QTimer::timeout);
}

/// @brief Задача, ожидающая сигнал без таймаута (для проверки времени жизни кадра).
Task<void> waitForever(TestCoroutineObject *object)
{
    co_await waitSignal(object, &TestCoroutineObject::testSignal);
}

/// @brief Вложенная задача, ожидающая сигнал без таймаута.
Task<void> waitForeverNested(TestCoroutineObject *object) { co_await waitForever(object); }

/// @brief Задача, возвращающая удвоенное значение после короткой задержки.
Task<int> valueTask(int value)
{
    co_await delay(1);
    co_return value * 2;
}

/// @brief Задача, завершающаяся исключением.
Task<int> throwingTask()
{
    co_await delay(1);
    throw std::runtime_error("boom");
}

/// @brief Задача, завершающаяся сразу, без co_await.
Task<void> immediateTask() { co_return; }

} // namespace

/**
 * @brief Фикстура корутинных тестов: создаёт QCoreApplication и гоняет задачи.
 */
class TestQSignalCoroutine : public ::testing::Test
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
    }

    void TearDown() override { m_app.reset(); }

    /**
     * @brief Выполняет задачу до завершения, прокручивая цикл событий.
     * @param task Задача, которая должна завершиться.
     *
     * Цикл закрывается колбэком завершения задачи, поэтому тест не зависит
     * от количества и длительности co_await внутри. Таймер-страховка не даёт
     * тесту зависнуть, если задача не завершится никогда.
     */
    static void runToCompletion(Task<void> task)
    {
        QEventLoop loop;
        bool finished = false;

        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, &loop, &QEventLoop::quit);
        guard.start(5000);

        start(std::move(task), [&loop, &finished] {
            finished = true;
            loop.quit();
        });

        // Задача могла завершиться синхронно: QEventLoop::exec() сбрасывает
        // флаг выхода, поэтому повторный exec() в этом случае не нужен.
        if (!finished) {
            loop.exec();
        }
    }

    TestCoroutineObject m_object;
    std::unique_ptr<QCoreApplication> m_app;
};

TEST_F(TestQSignalCoroutine, WaitForSignal)
{
    bool received = false;

    auto scenario = [&]() -> Task<void> {
        auto awaitable = waitSignal(&m_object, &TestCoroutineObject::testSignal, 1000);
        m_object.emitSignalWithDelay(20);

        const auto result = co_await awaitable;
        received = static_cast<bool>(result);

        EXPECT_EQ(result.status(), QSignalWaiter::WaitStatus::Signal);
        co_return;
    };

    runToCompletion(scenario());
    EXPECT_TRUE(received);
}

TEST_F(TestQSignalCoroutine, WaitForSignalWithValue)
{
    QString value;
    std::chrono::milliseconds elapsed{0};

    auto scenario = [&]() -> Task<void> {
        auto awaitable = waitSignal(&m_object, &TestCoroutineObject::testSignalWithValue, 2000);
        m_object.emitSignalWithDelay(50, QStringLiteral("payload"));

        const auto result = co_await awaitable;
        EXPECT_TRUE(result);
        EXPECT_TRUE(result.hasArguments());

        if (result.hasArguments()) {
            value = std::get<0>(result.arguments());
        }

        elapsed = result.elapsed();
        co_return;
    };

    runToCompletion(scenario());
    EXPECT_EQ(value, QStringLiteral("payload"));
    EXPECT_GE(elapsed.count(), 40);
}

TEST_F(TestQSignalCoroutine, SignalEmittedBeforeAwait)
{
    auto scenario = [&]() -> Task<void> {
        auto awaitable = waitSignal(&m_object, &TestCoroutineObject::testSignalWithValue, 2000);
        m_object.emitSignalWithValue(QStringLiteral("early"));

        // Подписка создана в конструкторе, поэтому сигнал не потерян.
        EXPECT_TRUE(awaitable.await_ready());

        const auto result = co_await awaitable;
        EXPECT_TRUE(result);

        if (result.hasArguments()) {
            EXPECT_EQ(std::get<0>(result.arguments()), QStringLiteral("early"));
        }

        co_return;
    };

    runToCompletion(scenario());
}

TEST_F(TestQSignalCoroutine, WaitTimeout)
{
    auto scenario = [&]() -> Task<void> {
        const auto result = co_await waitSignal(&m_object, &TestCoroutineObject::testSignal, 30);

        EXPECT_FALSE(result);
        EXPECT_EQ(result.status(), QSignalWaiter::WaitStatus::Timeout);
        EXPECT_FALSE(result.hasArguments());
        EXPECT_GE(result.elapsed().count(), 25);

        co_return;
    };

    runToCompletion(scenario());
}

TEST_F(TestQSignalCoroutine, ZeroTimeoutDoesNotWait)
{
    auto scenario = [&]() -> Task<void> {
        const auto result = co_await waitSignal(&m_object, &TestCoroutineObject::testSignal, 0);

        EXPECT_FALSE(result);
        EXPECT_EQ(result.status(), QSignalWaiter::WaitStatus::Timeout);

        co_return;
    };

    runToCompletion(scenario());
}

TEST_F(TestQSignalCoroutine, SenderDestroyedWhileWaiting)
{
    auto *object = new TestCoroutineObject;

    auto scenario = [&]() -> Task<void> {
        auto awaitable = waitSignal(object, &TestCoroutineObject::testSignal, 2000);
        QTimer::singleShot(20, object, [object] { delete object; });

        const auto result = co_await awaitable;
        EXPECT_EQ(result.status(), QSignalWaiter::WaitStatus::SenderDestroyed);
        co_return;
    };

    runToCompletion(scenario());
}

TEST_F(TestQSignalCoroutine, TaskChainWithValue)
{
    int first = 0;
    int second = 0;

    auto scenario = [&]() -> Task<void> {
        first = co_await valueTask(10);
        second = co_await valueTask(first);
        co_return;
    };

    runToCompletion(scenario());

    EXPECT_EQ(first, 20);
    EXPECT_EQ(second, 40);
}

TEST_F(TestQSignalCoroutine, ExceptionPropagatesToParent)
{
    bool caught = false;

    auto scenario = [&]() -> Task<void> {
        try {
            co_await throwingTask();
        } catch (const std::runtime_error &error) {
            caught = std::string(error.what()) == "boom";
        }

        co_return;
    };

    runToCompletion(scenario());
    EXPECT_TRUE(caught);
}

TEST_F(TestQSignalCoroutine, FrameDestroyedWhileWaiting)
{
    auto scenario = [&]() -> Task<void> {
        auto task = waitForever(&m_object);
        auto handle = task.release();
        handle.resume();

        EXPECT_FALSE(handle.done());
        handle.destroy();

        // Подписка снята вместе с авайтером: испускание не должно ничего ломать.
        m_object.emitSignal();

        co_return;
    };

    runToCompletion(scenario());
}

TEST_F(TestQSignalCoroutine, NestedFrameDestroyedWhileWaiting)
{
    auto scenario = [&]() -> Task<void> {
        auto task = waitForeverNested(&m_object);
        auto handle = task.release();
        handle.resume();

        EXPECT_FALSE(handle.done());
        handle.destroy();

        m_object.emitSignal();

        co_return;
    };

    runToCompletion(scenario());
}

TEST_F(TestQSignalCoroutine, SignalFromOtherThread)
{
    auto object = std::make_unique<TestCoroutineObject>();
    auto thread = std::make_unique<QThread>();

    object->moveToThread(thread.get());
    QObject::connect(thread.get(), &QThread::started, object.get(), [pointer = object.get()] {
        QTimer::singleShot(20, pointer, [pointer] {
            emit pointer->testSignalWithValue(QStringLiteral("thread"));
        });
    });
    thread->start();

    QString value;

    auto scenario = [&]() -> Task<void> {
        const auto result =
            co_await waitSignal(object.get(), &TestCoroutineObject::testSignalWithValue, 3000);

        EXPECT_TRUE(result);

        if (result.hasArguments()) {
            value = std::get<0>(result.arguments());
        }

        co_return;
    };

    runToCompletion(scenario());

    thread->quit();
    thread->wait();

    object.reset();
    thread.reset();

    EXPECT_EQ(value, QStringLiteral("thread"));
}

TEST_F(TestQSignalCoroutine, ManySequentialWaits)
{
    bool completed = false;

    auto scenario = [&]() -> Task<void> {
        for (int i = 0; i < 100; ++i) {
            auto awaitable = waitSignal(&m_object, &TestCoroutineObject::testSignal, 2000);
            QTimer::singleShot(1, &m_object, [this] { m_object.emitSignal(); });

            if (!(co_await awaitable)) {
                co_return;
            }
        }

        completed = true;
        co_return;
    };

    runToCompletion(scenario());
    EXPECT_TRUE(completed);
}

TEST_F(TestQSignalCoroutine, CompletionCallback)
{
    bool syncCallback = false;
    start(immediateTask(), [&syncCallback] { syncCallback = true; });
    EXPECT_TRUE(syncCallback);

    bool asyncCallback = false;
    QEventLoop loop;
    start(delay(10), [&asyncCallback, &loop] {
        asyncCallback = true;
        loop.quit();
    });
    loop.exec();

    EXPECT_TRUE(asyncCallback);
}

#include "test_qsignalcoroutine.moc"
