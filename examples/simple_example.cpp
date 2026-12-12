#include <QCoreApplication>
#include <QTimer>
#include <QDebug>
#include <qsignalwaiter.h>

class Worker : public QObject {
    Q_OBJECT
public:
    void doWork(int delay = 100) {
        qDebug() << "Worker: Начинаем работу...";
        QTimer::singleShot(delay, this, &Worker::workFinished);
    }
    
signals:
    void workFinished();
    void progress(int percent);
    void error(const QString& message);
};

class ParamWorker : public QObject {
    Q_OBJECT
public:
    void emitProgress(int value) { 
        qDebug() << "Эмитируем progress с значением:" << value;
        emit progress(value); 
    }
signals:
    void progress(int percent);
};

class LambdaWorker : public QObject {
    Q_OBJECT
public:
    void emitSignal() { 
        qDebug() << "Эмитируем сигнал из LambdaWorker";
        emit customSignal(42, "Hello from LambdaWorker!"); 
    }
signals:
    void customSignal(int value, const QString& text);
};

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    
    qDebug() << "=== Пример 1: Базовое ожидание сигнала ===";
    
    Worker worker;
    
    // Вариант 1: Создаем объект waiter
    QSignalWaiter waiter(&worker, &Worker::workFinished);
    worker.doWork(200);
    
    qDebug() << "Ожидаем сигнал workFinished (таймаут 1 секунда)...";
    
    if (waiter.wait(1000)) {
        qDebug() << "✅ Успех! Сигнал workFinished получен";
        qDebug() << "Время ожидания:" << waiter.elapsedTime().count() << "мс";
    } else {
        qDebug() << "❌ Таймаут! Сигнал не получен";
    }
    
    qDebug() << "\n=== Пример 2: Статический метод ===";
    
    worker.doWork(100);
    
    if (QSignalWaiter::wait(&worker, &Worker::workFinished, 500)) {
        qDebug() << "✅ Успех! Статический метод сработал";
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 3: Обработка таймаута ===";
    
    worker.doWork(1000);
    
    if (QSignalWaiter::wait(&worker, &Worker::workFinished, 200)) {
        qDebug() << "✅ Сигнал получен (неожиданно!)";
    } else {
        qDebug() << "❌ Таймаут! Работа не завершена за 200мс (ожидаемо)";
    }
    
    qDebug() << "\n=== Пример 4: Обработка destroyed() ===";
    
    auto* tempWorker = new Worker();
    QSignalWaiter waiter2(tempWorker, &Worker::workFinished);
    
    delete tempWorker;
    
    qDebug() << "Объект удален, ожидаем сигнал...";
    
    if (waiter2.wait(1000)) {
        qDebug() << "✅ Сигнал получен (не должно быть!)";
    } else {
        qDebug() << "❌ Ожидаемо - объект удален, сигнал не получен";
    }
    
    qDebug() << "\n=== Пример 5: Ожидание с параметрами ===";
    
    ParamWorker pw;
    
    qDebug() << "Ожидаем сигнал progress с параметрами...";
    
    QTimer::singleShot(100, &pw, [&pw]() {
        pw.emitProgress(50);
    });
    
    if (QSignalWaiter::wait(&pw, &ParamWorker::progress, 1000)) {
        qDebug() << "✅ Сигнал progress получен!";
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 6: Ожидание с лямбдой ===";
    
    LambdaWorker lw;
    
    qDebug() << "Ожидаем сигнал customSignal с параметрами...";
    
    QTimer::singleShot(100, &lw, [&lw]() {
        lw.emitSignal();
    });
    
    if (QSignalWaiter::wait(&lw, &LambdaWorker::customSignal, 1000)) {
        qDebug() << "✅ Сигнал customSignal получен!";
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 7: Ожидание нескольких сигналов ===";
    
    // Ожидаем первый из двух сигналов
    Worker worker2;
    Worker worker3;
    
    QSignalWaiter waiter3(&worker2, &Worker::workFinished);
    
    // Запускаем оба с разной задержкой
    worker2.doWork(300);
    worker3.doWork(100);
    
    // Ждем первый сигнал
    if (waiter3.wait(1000)) {
        qDebug() << "✅ Первый сигнал получен!";
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\nГотово!";
    
    QTimer::singleShot(100, &app, &QCoreApplication::quit);
    return app.exec();
}

#include "simple_example.moc"
