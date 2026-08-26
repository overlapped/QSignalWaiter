#include <QCoreApplication>
#include <QTimer>
#include <QDebug>
#include <signalwaiter/qcoroutinesignalwaiter.h>

using namespace SignalWaiter;

// ============== Тестовые объекты ==============

class Worker : public QObject {
    Q_OBJECT
public:
    void startWork(int delay = 100) {
        qDebug() << "Worker: starting work...";
        QTimer::singleShot(delay, this, &Worker::finished);
    }
    
    void startProgress(int steps = 5) {
        qDebug() << "Worker: starting progress...";
        m_steps = steps;
        m_currentStep = 0;
        m_timer.setInterval(100);
        connect(&m_timer, &QTimer::timeout, this, &Worker::emitProgress);
        m_timer.start();
    }
    
signals:
    void finished();
    void progress(int step, int total);
    void error(const QString& message);
    
private:
    void emitProgress() {
        m_currentStep++;
        emit progress(m_currentStep, m_steps);
        if (m_currentStep >= m_steps) {
            m_timer.stop();
            emit finished();
        }
    }
    
private:
    QTimer m_timer;
    int m_steps = 0;
    int m_currentStep = 0;
};

// ============== Пример 1: Ожидание одного сигнала ==============

Task<QString> simpleExample() {
    Worker worker;
    
    qDebug() << "Начинаем ожидание сигнала...";
    
    // Асинхронно ожидаем сигнал
    bool result = co_await asyncWait(&worker, &Worker::finished, 5000);
    
    if (result) {
        co_return "Успешно! Сигнал получен";
    } else {
        co_return "Таймаут! Сигнал не получен";
    }
}

// ============== Пример 2: Ожидание с обработкой ошибок ==============

Task<void> errorHandlingExample() {
    Worker worker;
    
    try {
        qDebug() << "Ожидаем сигнал с обработкой ошибок...";
        
        // Используем co_await в блоке try-catch
        bool result = co_await asyncWait(&worker, &Worker::finished, 2000);
        
        if (result) {
            qDebug() << "Сигнал получен!";
        } else {
            qDebug() << "Таймаут!";
        }
    } catch (const std::exception& e) {
        qDebug() << "Исключение:" << e.what();
    }
    
    co_return;
}

// ============== Пример 3: Множественные сигналы ==============

Task<void> multiSignalExample() {
    Worker worker1, worker2;
    
    qDebug() << "Ожидаем первый из двух сигналов...";
    
    // Ожидаем любой из сигналов
    auto result = co_await asyncWaitAny(
        5000,
        &worker1, &Worker::finished, "worker1_finished",
        &worker2, &Worker::finished, "worker2_finished"
    );
    
    if (result) {
        qDebug() << "Получен сигнал:" << result.name 
                 << "от" << result.sender;
        qDebug() << "Индекс:" << result.index;
    } else {
        qDebug() << "Таймаут! Ни один сигнал не получен";
    }
    
    co_return;
}

// ============== Пример 4: Цепочка корутин ==============

Task<int> step1() {
    Worker worker;
    qDebug() << "Шаг 1: начинаем...";
    worker.startWork(100);
    
    bool result = co_await asyncWait(&worker, &Worker::finished);
    qDebug() << "Шаг 1: завершен";
    co_return 10;
}

Task<int> step2(int input) {
    Worker worker;
    qDebug() << "Шаг 2: начинаем с входным параметром" << input;
    worker.startWork(100);
    
    bool result = co_await asyncWait(&worker, &Worker::finished);
    qDebug() << "Шаг 2: завершен";
    co_return input * 2;
}

Task<int> pipeline() {
    qDebug() << "=== Запуск конвейера корутин ===";
    
    int result1 = co_await step1();
    int result2 = co_await step2(result1);
    
    qDebug() << "=== Конвейер завершен, результат:" << result2;
    co_return result2;
}

// ============== Пример 5: Ожидание с условием ==============

Task<bool> waitForCondition() {
    Worker worker;
    worker.startProgress(10);
    
    qDebug() << "Ожидаем достижения прогресса 50%...";
    
    // Используем ручное ожидание с проверкой условия
    int lastProgress = 0;
    bool conditionMet = false;
    
    while (!conditionMet) {
        // Ожидаем следующий сигнал прогресса
        bool result = co_await asyncWait(&worker, &Worker::progress, 1000);
        
        if (!result) {
            qDebug() << "Таймаут!";
            co_return false;
        }
        
        // Проверяем условие (в реальности нужно сохранять параметры сигнала)
        // Здесь упрощенная версия
        if (lastProgress >= 5) {
            conditionMet = true;
        }
        lastProgress++;
    }
    
    qDebug() << "Условие выполнено!";
    co_return true;
}

// ============== Пример 6: Таймаут с корутинами ==============

Task<bool> timeoutExample() {
    Worker worker;
    
    qDebug() << "Запускаем работу с таймаутом 500мс...";
    
    // Создаем ожидание с таймаутом
    auto awaiter = asyncWaitWithTimeout(&worker, &Worker::finished, 
                                        std::chrono::milliseconds(500));
    
    // Запускаем работу с задержкой 1000мс (больше таймаута)
    worker.startWork(1000);
    
    bool result = co_await awaiter;
    
    if (result) {
        qDebug() << "Работа завершена вовремя!";
    } else {
        qDebug() << "Таймаут! Работа не завершена за 500мс";
    }
    
    co_return result;
}

// ============== Пример 7: Ожидание с лямбдой ==============

Task<void> lambdaExample() {
    qDebug() << "Создаем сигнал через лямбду...";
    
    // Создаем объект с сигналом
    class SignalEmitter : public QObject {
        Q_OBJECT
    public:
        void emitSignal() { emit customSignal(42, "Hello"); }
    signals:
        void customSignal(int value, const QString& text);
    };
    
    SignalEmitter emitter;
    QTimer::singleShot(100, &emitter, &SignalEmitter::emitSignal);
    
    // Ожидаем сигнал с параметрами (пока просто ждем)
    bool result = co_await asyncWait(&emitter, &SignalEmitter::customSignal, 1000);
    
    if (result) {
        qDebug() << "Сигнал получен!";
    }
    
    co_return;
}

// ============== Основная функция ==============

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    
    qDebug() << "=== Примеры использования корутин с сигналами Qt ===\n";
    
    // Запускаем примеры по очереди
    auto runExample = [](auto&& task, const QString& name) {
        qDebug() << "\n---" << name << "---";
        auto result = task.get();
        if constexpr (!std::is_same_v<decltype(result), void>) {
            qDebug() << "Результат:" << result;
        }
    };
    
    runExample(simpleExample(), "Простой пример");
    runExample(errorHandlingExample(), "Обработка ошибок");
    runExample(multiSignalExample(), "Множественные сигналы");
    runExample(pipeline(), "Цепочка корутин");
    runExample(waitForCondition(), "Ожидание условия");
    runExample(timeoutExample(), "Таймаут");
    runExample(lambdaExample(), "Лямбда сигнал");
    
    qDebug() << "\n=== Все примеры завершены ===";
    
    return 0;
}

// Необходимо для Q_OBJECT
#include "coroutine_example.moc"