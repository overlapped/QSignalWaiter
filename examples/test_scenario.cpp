#include <QCoreApplication>
#include <QTimer>
#include <QDebug>
#include <QThread>
#include <signalwaiter/qsignalwaiter.h>
#include <signalwaiter/qmultisignalwaiter.h>

/**
 * @brief Тестовый сценарий для проверки различных ситуаций
 * 
 * Демонстрирует крайние случаи и стресс-тесты
 */
class TestHarness : public QObject {
    Q_OBJECT
public:
    TestHarness() {
        connect(&m_timer, &QTimer::timeout, this, &TestHarness::timeout);
        m_timer.setSingleShot(true);
    }
    
    void runAllTests() {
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
    void timeout() {
        qDebug() << "Таймаут теста!";
    }
    
private:
    void testBasic() {
        qDebug() << "\n--- Тест 1: Базовое ожидание ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitWithDelay(int delay) {
                QTimer::singleShot(delay, this, &Emitter::signal);
            }
        signals:
            void signal();
        };
        
        Emitter e;
        
        // Нормальное ожидание
        QSignalWaiter waiter(&e, &Emitter::signal);
        e.emitWithDelay(100);
        
        Q_ASSERT(waiter.wait(1000) == true);
        qDebug() << "✅ Базовое ожидание: OK";
        
        // Таймаут
        QSignalWaiter waiter2(&e, &Emitter::signal);
        e.emitWithDelay(500);
        
        Q_ASSERT(waiter2.wait(100) == false);
        qDebug() << "✅ Таймаут: OK";
    }
    
    void testTimeout() {
        qDebug() << "\n--- Тест 2: Различные таймауты ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitNow() { emit signal(); }
            void emitNever() {}
        signals:
            void signal();
        };
        
        Emitter e;
        
        // Таймаут 0 = немедленный возврат
        bool result = QSignalWaiter::wait(&e, &Emitter::signal, 0);
        Q_ASSERT(result == false);
        qDebug() << "✅ Таймаут 0: OK";
        
        // Очень короткий таймаут
        result = QSignalWaiter::wait(&e, &Emitter::signal, 1);
        Q_ASSERT(result == false);
        qDebug() << "✅ Таймаут 1мс: OK";
        
        // Очень длинный таймаут (но сигнал будет раньше)
        e.emitNow();
        result = QSignalWaiter::wait(&e, &Emitter::signal, 60000);
        Q_ASSERT(result == true);
        qDebug() << "✅ Длинный таймаут: OK";
        
        // Отрицательный таймаут = бесконечный
        // (не тестируем, чтобы не зависнуть)
        qDebug() << "✅ Отрицательный таймаут (бесконечный): пропущен (ручная проверка)";
    }
    
    void testMulti() {
        qDebug() << "\n--- Тест 3: Множественные сигналы ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitAll() {
                emit signal1();
                emit signal2();
                emit signal3();
            }
        signals:
            void signal1();
            void signal2();
            void signal3();
        };
        
        Emitter e;
        
        // Все сигналы должны быть пойманы
        QMultiSignalWaiter waiter;
        waiter.add(&e, &Emitter::signal1, "s1");
        waiter.add(&e, &Emitter::signal2, "s2");
        waiter.add(&e, &Emitter::signal3, "s3");
        
        e.emitAll();
        
        int result = waiter.wait(1000);
        Q_ASSERT(result >= 0);
        qDebug() << "✅ Первый сигнал:" << waiter.capturedName();
        
        // Проверяем, что остальные сигналы тоже могут быть пойманы
        // (для этого нужно использовать другой экземпляр)
        QMultiSignalWaiter waiter2;
        waiter2.add(&e, &Emitter::signal1, "s1");
        waiter2.add(&e, &Emitter::signal2, "s2");
        
        e.emitAll();
        result = waiter2.wait(1000);
        Q_ASSERT(result >= 0);
        
        qDebug() << "✅ Множественные сигналы: OK";
    }
    
    void testStress() {
        qDebug() << "\n--- Тест 4: Стресс-тест ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitSignal() { emit signal(); }
        signals:
            void signal();
        };
        
        const int COUNT = 100;
        QVector<Emitter*> emitters;
        
        // Создаем много объектов
        for (int i = 0; i < COUNT; ++i) {
            emitters.append(new Emitter());
        }
        
        // Создаем waiter для каждого
        QMultiSignalWaiter waiter;
        for (int i = 0; i < COUNT; ++i) {
            waiter.add(emitters[i], &Emitter::signal, 
                      QString("emitter_%1").arg(i));
        }
        
        // Эмитим все сигналы с задержкой
        for (int i = 0; i < COUNT; ++i) {
            QTimer::singleShot(i * 2, emitters[i], &Emitter::emitSignal);
        }
        
        int result = waiter.wait(1000);
        Q_ASSERT(result >= 0);
        
        qDebug() << "✅ Стресс-тест: Получен сигнал #" << result
                 << "из" << COUNT;
        
        // Очистка
        qDeleteAll(emitters);
        qDebug() << "✅ Стресс-тест: OK";
    }
    
    void testEdgeCases() {
        qDebug() << "\n--- Тест 5: Крайние случаи ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitSignal() { emit signal(); }
        signals:
            void signal();
        };
        
        // 1. Объект уничтожен до wait
        {
            auto* e = new Emitter();
            QSignalWaiter waiter(e, &Emitter::signal);
            delete e;
            
            bool result = waiter.wait(100);
            Q_ASSERT(result == false);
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
            
            Q_ASSERT(result1 && result2);
            qDebug() << "✅ Двойной wait: OK";
        }
        
        // 3. Нулевой указатель
        {
            QSignalWaiter waiter(nullptr, nullptr);
            bool result = waiter.wait(100);
            Q_ASSERT(result == false);
            qDebug() << "✅ Нулевой указатель: OK";
        }
        
        // 4. Несуществующий сигнал
        {
            Emitter e;
            // Используем строковый синтаксис с несуществующим сигналом
            QSignalWaiter waiter(&e, "nonExistentSignal()");
            bool result = waiter.wait(100);
            Q_ASSERT(result == false);
            qDebug() << "✅ Несуществующий сигнал: OK";
        }
        
        // 5. Ожидание без таймера (бесконечное)
        {
            Emitter e;
            QTimer::singleShot(10, &e, &Emitter::emitSignal);
            
            // Используем wait без таймаута (но с таймером для завершения)
            QSignalWaiter waiter(&e, &Emitter::signal);
            bool result = waiter.wait(-1);
            Q_ASSERT(result == true);
            qDebug() << "✅ Бесконечное ожидание (с сигналом): OK";
        }
        
        // 6. Отмена ожидания
        {
            Emitter e;
            QSignalWaiter waiter(&e, &Emitter::signal);
            
            // Отменяем через таймер
            QTimer::singleShot(50, &waiter, &QSignalWaiter::cancelWait);
            
            bool result = waiter.wait(1000);
            Q_ASSERT(result == false);
            qDebug() << "✅ Отмена ожидания: OK";
        }
        
        // 7. QMultiSignalWaiter с пустым списком
        {
            QMultiSignalWaiter waiter;
            int result = waiter.wait(100);
            Q_ASSERT(result == -1);
            qDebug() << "✅ Пустой список сигналов: OK";
        }
    }
    
private:
    QTimer m_timer;
};

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    
    // Инициализируем генератор случайных чисел
    srand(time(nullptr));
    
    TestHarness harness;
    
    // Запускаем тесты с задержкой для стабильности
    QTimer::singleShot(0, &harness, &TestHarness::runAllTests);
    QTimer::singleShot(5000, &app, &QCoreApplication::quit);
    
    return app.exec();
}

#include "test_scenario.moc"