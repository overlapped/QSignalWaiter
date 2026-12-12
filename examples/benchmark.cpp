#include <QCoreApplication>
#include <QTimer>
#include <QDebug>
#include <QElapsedTimer>
#include <signalwaiter/qsignalwaiter.h>
#include <signalwaiter/qmultisignalwaiter.h>

/**
 * @brief Бенчмарк для сравнения производительности
 * 
 * Сравнивает различные способы ожидания сигналов
 */
class Benchmark : public QObject {
    Q_OBJECT
public:
    void runAll() {
        qDebug() << "\n========================================";
        qDebug() << "Запуск бенчмарка";
        qDebug() << "========================================\n";
        
        benchmarkBasic();
        benchmarkMulti();
        benchmarkStress();
        benchmarkOverhead();
    }
    
private:
    void benchmarkBasic() {
        qDebug() << "--- Бенчмарк 1: Базовое ожидание ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitSignal() { emit signal(); }
        signals:
            void signal();
        };
        
        Emitter e;
        QElapsedTimer timer;
        const int ITERATIONS = 100;
        
        timer.start();
        
        for (int i = 0; i < ITERATIONS; ++i) {
            QSignalWaiter waiter(&e, &Emitter::signal);
            QTimer::singleShot(1, &e, &Emitter::emitSignal);
            bool result = waiter.wait(1000);
            
            if (!result) {
                qWarning() << "Ошибка в итерации" << i;
            }
        }
        
        qint64 elapsed = timer.elapsed();
        double avg = static_cast<double>(elapsed) / ITERATIONS;
        
        qDebug() << "  Итераций:" << ITERATIONS;
        qDebug() << "  Всего:" << elapsed << "мс";
        qDebug() << "  Среднее:" << avg << "мс/итерация";
        qDebug() << "  ✔ Готово\n";
    }
    
    void benchmarkMulti() {
        qDebug() << "--- Бенчмарк 2: Множественные сигналы ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitSignal(int idx) {
                switch(idx) {
                    case 0: emit signal1(); break;
                    case 1: emit signal2(); break;
                    case 2: emit signal3(); break;
                }
            }
        signals:
            void signal1();
            void signal2();
            void signal3();
        };
        
        Emitter e;
        QElapsedTimer timer;
        const int ITERATIONS = 100;
        
        timer.start();
        
        for (int i = 0; i < ITERATIONS; ++i) {
            QMultiSignalWaiter waiter;
            waiter.add(&e, &Emitter::signal1, "s1");
            waiter.add(&e, &Emitter::signal2, "s2");
            waiter.add(&e, &Emitter::signal3, "s3");
            
            // Случайный сигнал
            int idx = rand() % 3;
            QTimer::singleShot(1, &e, [&e, idx]() {
                e.emitSignal(idx);
            });
            
            int result = waiter.wait(1000);
            
            if (result < 0) {
                qWarning() << "Ошибка в итерации" << i;
            }
        }
        
        qint64 elapsed = timer.elapsed();
        double avg = static_cast<double>(elapsed) / ITERATIONS;
        
        qDebug() << "  Итераций:" << ITERATIONS;
        qDebug() << "  Всего:" << elapsed << "мс";
        qDebug() << "  Среднее:" << avg << "мс/итерация";
        qDebug() << "  ✔ Готово\n";
    }
    
    void benchmarkStress() {
        qDebug() << "--- Бенчмарк 3: Стресс-тест (много сигналов) ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitSignal() { emit signal(); }
        signals:
            void signal();
        };
        
        const int OBJECTS = 50;
        const int ITERATIONS = 10;
        
        QVector<Emitter*> emitters;
        for (int i = 0; i < OBJECTS; ++i) {
            emitters.append(new Emitter());
        }
        
        QElapsedTimer timer;
        timer.start();
        
        for (int iter = 0; iter < ITERATIONS; ++iter) {
            QMultiSignalWaiter waiter;
            
            for (int i = 0; i < OBJECTS; ++i) {
                waiter.add(emitters[i], &Emitter::signal,
                          QString("e%1").arg(i));
            }
            
            // Запускаем все сигналы с задержкой
            for (int i = 0; i < OBJECTS; ++i) {
                QTimer::singleShot(i * 2, emitters[i], &Emitter::emitSignal);
            }
            
            int result = waiter.wait(1000);
            
            if (result < 0) {
                qWarning() << "Ошибка в итерации" << iter;
            }
        }
        
        qint64 elapsed = timer.elapsed();
        double avg = static_cast<double>(elapsed) / ITERATIONS;
        
        qDebug() << "  Объектов:" << OBJECTS;
        qDebug() << "  Итераций:" << ITERATIONS;
        qDebug() << "  Всего:" << elapsed << "мс";
        qDebug() << "  Среднее:" << avg << "мс/итерация";
        qDebug() << "  ✔ Готово\n";
        
        qDeleteAll(emitters);
    }
    
    void benchmarkOverhead() {
        qDebug() << "--- Бенчмарк 4: Overhead создания waiter ---";
        
        class Emitter : public QObject {
            Q_OBJECT
        public:
            void emitSignal() { emit signal(); }
        signals:
            void signal();
        };
        
        Emitter e;
        QElapsedTimer timer;
        const int ITERATIONS = 10000;
        
        // Создаем и уничтожаем waiter без ожидания
        timer.start();
        
        for (int i = 0; i < ITERATIONS; ++i) {
            QSignalWaiter waiter(&e, &Emitter::signal);
            // Не вызываем wait, просто создаем
        }
        
        qint64 elapsed = timer.elapsed();
        double avg = static_cast<double>(elapsed) / ITERATIONS;
        
        qDebug() << "  Итераций:" << ITERATIONS;
        qDebug() << "  Всего:" << elapsed << "мс";
        qDebug() << "  Среднее:" << avg << "мкс/итерация";
        qDebug() << "  ✔ Готово\n";
        
        // Сравнение с ожиданием
        qDebug() << "--- Бенчмарк 5: Overhead с ожиданием ---";
        
        timer.start();
        
        for (int i = 0; i < ITERATIONS / 10; ++i) { // Меньше итераций
            QSignalWaiter waiter(&e, &Emitter::signal);
            QTimer::singleShot(1, &e, &Emitter::emitSignal);
            waiter.wait(1000);
        }
        
        elapsed = timer.elapsed();
        avg = static_cast<double>(elapsed) / (ITERATIONS / 10);
        
        qDebug() << "  Итераций:" << ITERATIONS / 10;
        qDebug() << "  Всего:" << elapsed << "мс";
        qDebug() << "  Среднее:" << avg << "мс/итерация";
        qDebug() << "  ✔ Готово\n";
    }
};

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    
    srand(time(nullptr));
    
    Benchmark benchmark;
    
    QTimer::singleShot(0, &benchmark, &Benchmark::runAll);
    QTimer::singleShot(10000, &app, &QCoreApplication::quit);
    
    return app.exec();
}

#include "benchmark.moc"