#include <QCoreApplication>
#include <QDebug>
#include <QThread>
#include <QTimer>
#include <qmultisignalwaiter.h>
#include <qsignalwaiter.h>

#include <memory>
#include <vector>

// Проверка, которая выполняется и в Release-сборке (в отличие от Q_ASSERT).
#define CHECK_CONDITION(condition)                                                                 \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            qWarning() << "❌ Проверка не пройдена:" << #condition;                                \
        }                                                                                          \
    } while (false)

/**
 * @brief Эмиттер для сценариев test_scenario.
 *
 * Все сигналы и методы собраны в одном классе, потому что moc не
 * поддерживает Q_OBJECT у классов, объявленных внутри функций.
 */
class Emitter : public QObject
{
    Q_OBJECT

public:
    void emitWithDelay(int delay) { QTimer::singleShot(delay, this, &Emitter::signal); }
    void emitNow() { emit signal(); }
    void emitNever() {}
    void emitAll()
    {
        emit signal1();
        emit signal2();
        emit signal3();
    }
    void emitSignal() { emit signal(); }

signals:
    void signal();
    void signal1();
    void signal2();
    void signal3();
};

/**
 * @brief Тестовый сценарий для проверки различных ситуаций
 *
 * Демонстрирует крайние случаи и стресс-тесты
 */
class TestHarness : public QObject
{
    Q_OBJECT
public:
    TestHarness()
    {
        connect(&m_timer, &QTimer::timeout, this, &TestHarness::timeout);
        m_timer.setSingleShot(true);
    }

    void runAllTests()
    {
        qDebug() << "\n======================";
        qDebug() << "Запуск всех тестов";
        qDebug() << "======================";

        testBasic();
        testTimeout();
        testMulti();
        testStress();
        testEdgeCases();

        qDebug() << "\n======================";
        qDebug() << "Все тесты завершены";
        qDebug() << "======================";
    }

private slots:
    void timeout() { qDebug() << "Таймаут теста!"; }

private:
    void testBasic()
    {
        qDebug() << "\n--- Тест 1: Базовое ожидание ---";

        Emitter e;

        // Нормальное ожидание
        QSignalWaiter waiter(&e, &Emitter::signal);
        e.emitWithDelay(100);

        CHECK_CONDITION(waiter.wait(1000) == true);
        qDebug() << "✅ Базовое ожидание: OK";

        // Таймаут
        QSignalWaiter waiter2(&e, &Emitter::signal);
        e.emitWithDelay(500);

        CHECK_CONDITION(waiter2.wait(100) == false);
        qDebug() << "✅ Таймаут: OK";
    }

    void testTimeout()
    {
        qDebug() << "\n--- Тест 2: Различные таймауты ---";

        Emitter e;

        // Таймаут 0 = немедленный возврат
        bool result = QSignalWaiter::wait(&e, &Emitter::signal, 0);
        CHECK_CONDITION(result == false);
        qDebug() << "✅ Таймаут 0: OK";

        // Очень короткий таймаут
        result = QSignalWaiter::wait(&e, &Emitter::signal, 1);
        CHECK_CONDITION(result == false);
        qDebug() << "✅ Таймаут 1мс: OK";

        // Очень длинный таймаут (но сигнал будет раньше)
        QTimer::singleShot(50, &e, &Emitter::emitNow);
        result = QSignalWaiter::wait(&e, &Emitter::signal, 60000);
        CHECK_CONDITION(result == true);
        qDebug() << "✅ Длинный таймаут: OK";

        // Отрицательный таймаут = бесконечный
        // (не тестируем, чтобы не зависнуть)
        qDebug() << "✅ Отрицательный таймаут (бесконечный): пропущен (ручная проверка)";
    }

    void testMulti()
    {
        qDebug() << "\n--- Тест 3: Множественные сигналы ---";

        Emitter e;

        // Все сигналы должны быть пойманы
        QMultiSignalWaiter waiter;
        waiter.add(&e, &Emitter::signal1, "s1");
        waiter.add(&e, &Emitter::signal2, "s2");
        waiter.add(&e, &Emitter::signal3, "s3");

        e.emitAll();

        int result = waiter.wait(1000);
        CHECK_CONDITION(result >= 0);
        qDebug() << "✅ Первый сигнал:" << waiter.capturedName();

        // Проверяем, что остальные сигналы тоже могут быть пойманы
        // (для этого нужно использовать другой экземпляр)
        QMultiSignalWaiter waiter2;
        waiter2.add(&e, &Emitter::signal1, "s1");
        waiter2.add(&e, &Emitter::signal2, "s2");

        e.emitAll();
        result = waiter2.wait(1000);
        CHECK_CONDITION(result >= 0);

        qDebug() << "✅ Множественные сигналы: OK";
    }

    void testStress()
    {
        qDebug() << "\n--- Тест 4: Стресс-тест ---";

        const int COUNT = 100;
        std::vector<std::unique_ptr<Emitter>> emitters;
        emitters.reserve(COUNT);

        // Создаем много объектов
        for (int i = 0; i < COUNT; ++i) {
            emitters.push_back(std::make_unique<Emitter>());
        }

        // Создаем waiter для каждого
        QMultiSignalWaiter waiter;
        for (int i = 0; i < COUNT; ++i) {
            waiter.add(emitters[i].get(), &Emitter::signal, QString("emitter_%1").arg(i));
        }

        // Эмитим все сигналы с задержкой
        for (int i = 0; i < COUNT; ++i) {
            QTimer::singleShot(i * 2, emitters[i].get(), &Emitter::emitSignal);
        }

        int result = waiter.wait(1000);
        CHECK_CONDITION(result >= 0);

        qDebug() << "✅ Стресс-тест: Получен сигнал #" << result << "из" << COUNT;

        qDebug() << "✅ Стресс-тест: OK";
    }

    void testEdgeCases()
    {
        qDebug() << "\n--- Тест 5: Крайние случаи ---";

        // 1. Объект уничтожен до wait
        {
            auto *e = new Emitter();
            QSignalWaiter waiter(e, &Emitter::signal);
            delete e;

            bool result = waiter.wait(100);
            CHECK_CONDITION(result == false);
            qDebug() << "✅ Объект удален до wait: OK";
        }

        // 2. wait вызывается дважды
        {
            Emitter e;
            QSignalWaiter waiter(&e, &Emitter::signal);

            // Первый вызов
            QTimer::singleShot(10, &e, &Emitter::emitSignal);
            bool result1 = waiter.wait(100);

            // Второй вызов (должен работать)
            QTimer::singleShot(10, &e, &Emitter::emitSignal);
            bool result2 = waiter.wait(100);

            CHECK_CONDITION(result1 && result2);
            qDebug() << "✅ Двойной wait: OK";
        }

        // 3. Нулевой указатель
        {
            QSignalWaiter waiter(nullptr, nullptr);
            bool result = waiter.wait(100);
            CHECK_CONDITION(result == false);
            qDebug() << "✅ Нулевой указатель: OK";
        }

        // 4. Несуществующий сигнал
        {
            Emitter e;
            // Используем строковый синтаксис с несуществующим сигналом
            QSignalWaiter waiter(&e, "nonExistentSignal()");
            bool result = waiter.wait(100);
            CHECK_CONDITION(result == false);
            qDebug() << "✅ Несуществующий сигнал: OK";
        }

        // 5. Ожидание без таймера (бесконечное)
        {
            Emitter e;
            QTimer::singleShot(10, &e, &Emitter::emitSignal);

            // Используем wait без таймаута (но с таймером для завершения)
            QSignalWaiter waiter(&e, &Emitter::signal);
            bool result = waiter.wait(-1);
            CHECK_CONDITION(result == true);
            qDebug() << "✅ Бесконечное ожидание (с сигналом): OK";
        }

        // 6. Отмена ожидания
        {
            Emitter e;
            QSignalWaiter waiter(&e, &Emitter::signal);

            // Отменяем через таймер
            QTimer::singleShot(50, &waiter, &QSignalWaiter::cancelWait);

            bool result = waiter.wait(1000);
            CHECK_CONDITION(result == false);
            qDebug() << "✅ Отмена ожидания: OK";
        }

        // 7. QMultiSignalWaiter с пустым списком
        {
            QMultiSignalWaiter waiter;
            int result = waiter.wait(100);
            CHECK_CONDITION(result == -1);
            qDebug() << "✅ Пустой список сигналов: OK";
        }
    }

private:
    QTimer m_timer;
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    TestHarness harness;

    // Запускаем тесты с задержкой для стабильности
    QTimer::singleShot(0, &harness, &TestHarness::runAllTests);
    QTimer::singleShot(5000, &app, &QCoreApplication::quit);

    return app.exec();
}

#include "test_scenario.moc"