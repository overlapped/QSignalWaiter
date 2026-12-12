#include <QCoreApplication>
#include <QTimer>
#include <QDebug>
#include <QThread>
#include <qsignalwaiter.h>
#include <qmultisignalwaiter.h>

class AsyncProcessor : public QObject {
    Q_OBJECT
public:
    AsyncProcessor(QObject* parent = nullptr) : QObject(parent) {}
    
    void processAsync(const QString& data) {
        qDebug() << "AsyncProcessor: Начинаем обработку:" << data;
        m_data = data;
        
        QTimer::singleShot(100 + rand() % 400, this, [this]() {
            m_result = m_data.toUpper();
            qDebug() << "AsyncProcessor: Завершена обработка:" << m_result;
            emit processingFinished(m_result);
        });
    }
    
    void processWithProgress(const QString& data, int steps = 5) {
        qDebug() << "AsyncProcessor: Прогресс обработки:" << data;
        m_data = data;
        m_steps = steps;
        m_current = 0;
        
        m_timer.start(100, this);
    }
    
signals:
    void processingFinished(const QString& result);
    void progressUpdated(int current, int total);
    void errorOccurred(const QString& error);
    
protected:
    void timerEvent(QTimerEvent* event) override {
        if (event->timerId() == m_timer.timerId()) {
            m_current++;
            qDebug() << "AsyncProcessor: Прогресс" << m_current << "/" << m_steps;
            emit progressUpdated(m_current, m_steps);
            
            if (m_current >= m_steps) {
                m_timer.stop();
                qDebug() << "AsyncProcessor: Обработка завершена!";
                emit processingFinished(m_data + "_processed");
            }
        }
    }
    
private:
    QString m_data;
    QString m_result;
    QBasicTimer m_timer;
    int m_steps = 0;
    int m_current = 0;
};

class ErrorProneProcessor : public AsyncProcessor {
    Q_OBJECT
public:
    void processWithError(bool fail = true) {
        if (fail) {
            qDebug() << "ErrorProneProcessor: Эмитируем ошибку...";
            QTimer::singleShot(100, this, [this]() {
                emit errorOccurred("Critical error in processing!");
            });
        } else {
            AsyncProcessor::processAsync("safe_data");
        }
    }
};

class Workflow : public QObject {
    Q_OBJECT
public:
    void runWorkflow() {
        qDebug() << "Запуск цепочки операций...";
        m_currentStep = 0;
        runNextStep();
    }
    
signals:
    void stepCompleted(int step);
    void workflowDone();
    
private:
    void runNextStep() {
        m_currentStep++;
        qDebug() << "Шаг" << m_currentStep << "из 3";
        
        QTimer::singleShot(100, this, [this]() {
            qDebug() << "Выполнен шаг" << m_currentStep;
            emit stepCompleted(m_currentStep);
            
            if (m_currentStep < 3) {
                runNextStep();
            } else {
                qDebug() << "Цепочка завершена!";
                emit workflowDone();
            }
        });
    }
    
    int m_currentStep = 0;
};

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    
    qDebug() << "=== Пример 1: Асинхронная обработка ===";
    
    AsyncProcessor processor;
    QString inputData = "hello world";
    
    processor.processAsync(inputData);
    
    if (QSignalWaiter::wait(&processor, &AsyncProcessor::processingFinished, 1000)) {
        qDebug() << "✅ Результат обработан!";
    } else {
        qDebug() << "❌ Таймаут обработки!";
    }
    
    qDebug() << "\n=== Пример 2: Прогресс обработки ===";
    
    AsyncProcessor processor2;
    QMultiSignalWaiter waiter;
    waiter.add(&processor2, &AsyncProcessor::progressUpdated, "progress");
    waiter.add(&processor2, &AsyncProcessor::processingFinished, "finished");
    
    processor2.processWithProgress("async_data", 3);
    
    qDebug() << "Ожидаем первый сигнал (progress или finished)...";
    
    int result = waiter.wait(2000);
    
    if (result >= 0) {
        QString signalName = waiter.capturedName();
        qDebug() << "✅ Получен сигнал:" << signalName;
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 3: Несколько асинхронных операций ===";
    
    AsyncProcessor p1, p2;
    QMultiSignalWaiter waiter2;
    waiter2.add(&p1, &AsyncProcessor::processingFinished, "p1_finished");
    waiter2.add(&p2, &AsyncProcessor::processingFinished, "p2_finished");
    
    p1.processAsync("first");
    p2.processAsync("second");
    
    qDebug() << "Ожидаем завершения любой из операций...";
    
    result = waiter2.wait(2000);
    
    if (result >= 0) {
        qDebug() << "✅ Завершена операция:" << waiter2.capturedName();
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 4: Обработка ошибок ===";
    
    ErrorProneProcessor epp;
    QMultiSignalWaiter waiter3;
    waiter3.add(&epp, &AsyncProcessor::processingFinished, "success");
    waiter3.add(&epp, &AsyncProcessor::errorOccurred, "error");
    
    epp.processWithError(true);
    
    qDebug() << "Ожидаем успех или ошибку...";
    
    result = waiter3.wait(2000);
    
    if (result >= 0) {
        qDebug() << "✅ Получен сигнал:" << waiter3.capturedName();
        if (waiter3.capturedName() == "error") {
            qDebug() << "Ошибка обработана!";
        }
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 5: Цепочка асинхронных операций ===";
    
    Workflow workflow;
    QMultiSignalWaiter waiter4;
    waiter4.add(&workflow, &Workflow::stepCompleted, "step");
    waiter4.add(&workflow, &Workflow::workflowDone, "done");
    
    workflow.runWorkflow();
    
    qDebug() << "Ожидаем любой шаг цепочки...";
    
    result = waiter4.wait(3000);
    
    if (result >= 0) {
        qDebug() << "✅ Цепочка прогрессирует:" << waiter4.capturedName();
        
        // Ждем завершения
        if (QSignalWaiter::wait(&workflow, &Workflow::workflowDone, 2000)) {
            qDebug() << "✅ Цепочка завершена!";
        } else {
            qDebug() << "❌ Таймаут завершения цепочки!";
        }
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 6: Ожидание сигнала после эмиссии ===";
    
    AsyncProcessor processor3;
    
    // Эмитим сигнал ДО создания waiter
    qDebug() << "Эмитируем сигнал ДО создания waiter...";
    processor3.processAsync("test");
    
    // Ждем немного, чтобы сигнал точно был эмитирован
    QThread::msleep(200);
    
    // Создаем waiter ПОСЛЕ эмиссии
    QSignalWaiter waiter5(&processor3, &AsyncProcessor::processingFinished);
    
    qDebug() << "Ожидаем сигнал, который уже был эмитирован...";
    bool success = waiter5.wait(1000);
    
    if (success) {
        qDebug() << "✅ Сигнал получен (хотя был эмитирован до wait)";
    } else {
        qDebug() << "❌ Таймаут! (сигнал был эмитирован до создания waiter)";
        qDebug() << "   Это ожидаемо - QSignalWaiter не сохраняет историю сигналов";
    }
    
    qDebug() << "\nГотово!";
    
    QTimer::singleShot(100, &app, &QCoreApplication::quit);
    return app.exec();
}

#include "async_example.moc"
