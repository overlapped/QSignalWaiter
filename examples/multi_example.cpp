#include <QCoreApplication>
#include <QTimer>
#include <QThread>
#include <QDebug>
#include <qmultisignalwaiter.h>

class Service : public QObject {
    Q_OBJECT
public:
    Service(const QString& name) : m_name(name) {}
    
    void start(int delay = 100) {
        qDebug() << m_name << ": Запуск...";
        QTimer::singleShot(delay, this, &Service::ready);
    }
    
    void startWithProgress(int steps = 5) {
        qDebug() << m_name << ": Запуск с прогрессом...";
        m_steps = steps;
        m_current = 0;
        m_timer.start(50, this);
    }
    
    void emitError(const QString& msg) {
        qDebug() << m_name << ": Эмитируем ошибку:" << msg;
        emit error(msg);
    }
    
signals:
    void ready();
    void progress(int current, int total);
    void error(const QString& message);
    
protected:
    void timerEvent(QTimerEvent* event) override {
        if (event->timerId() == m_timer.timerId()) {
            m_current++;
            qDebug() << m_name << ": Прогресс" << m_current << "/" << m_steps;
            emit progress(m_current, m_steps);
            if (m_current >= m_steps) {
                m_timer.stop();
                qDebug() << m_name << ": Завершено!";
                emit ready();
            }
        }
    }
    
private:
    QString m_name;
    QBasicTimer m_timer;
    int m_steps = 0;
    int m_current = 0;
};

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    
    qDebug() << "=== Пример 1: Ожидание первого сигнала ===";
    
    Service service1("Сервис-1");
    Service service2("Сервис-2");
    
    QMultiSignalWaiter waiter;
    waiter.add(&service1, &Service::ready, "service1_ready");
    waiter.add(&service2, &Service::ready, "service2_ready");
    
    // Запускаем сервисы с разными задержками
    service1.start(200);  // Быстрый
    service2.start(500);  // Медленный
    
    qDebug() << "Ожидаем первый сервис, который будет готов...";
    
    int result = waiter.wait(2000);
    
    if (result >= 0) {
        qDebug() << "✅ Получен сигнал:" << waiter.capturedName();
    } else {
        qDebug() << "❌ Таймаут! Ни один сервис не готов";
    }
    
    qDebug() << "\n=== Пример 2: Ожидание с прогрессом ===";
    
    Service service3("Сервис-3");
    Service service4("Сервис-4");
    
    // Запускаем сервисы до создания waiter
    service3.startWithProgress(3);
    service4.startWithProgress(5);
    
    // Создаем waiter ПОСЛЕ запуска
    QMultiSignalWaiter waiter2;
    waiter2.add(&service3, &Service::progress, "service3_progress");
    waiter2.add(&service4, &Service::progress, "service4_progress");
    
    qDebug() << "Ожидаем первый сигнал прогресса...";
    
    result = waiter2.wait(2000);
    
    if (result >= 0) {
        qDebug() << "✅ Получен сигнал прогресса от" << waiter2.capturedName();
    } else {
        qDebug() << "❌ Таймаут! Сигналов прогресса нет";
    }
    
    qDebug() << "\n=== Пример 3: Комбинированные сигналы ===";
    
    Service service5("Сервис-5");
    Service service6("Сервис-6");
    
    QMultiSignalWaiter waiter3;
    waiter3.add(&service5, &Service::ready, "ready");
    waiter3.add(&service6, &Service::error, "error");
    waiter3.add(&service5, &Service::progress, "progress");
    
    // Запускаем сервис-5 с прогрессом
    service5.startWithProgress(3);
    
    // Симулируем ошибку в сервисе-6 через 200мс
    QTimer::singleShot(200, &service6, [&service6]() {
        service6.emitError("Connection failed");
    });
    
    qDebug() << "Ожидаем любой сигнал (ready, error, progress)...";
    
    result = waiter3.wait(3000);
    
    if (result >= 0) {
        qDebug() << "✅ Получен сигнал:" << waiter3.capturedName();
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 4: Таймаут ===";
    
    QMultiSignalWaiter waiter4;
    waiter4.add(&service1, &Service::ready, "service1");
    waiter4.add(&service2, &Service::ready, "service2");
    
    // Ничего не запускаем - будет таймаут
    qDebug() << "Ожидаем с таймаутом 500мс (ничего не запускаем)...";
    
    result = waiter4.wait(500);
    
    if (result >= 0) {
        qDebug() << "✅ Получен сигнал (не должно быть!)";
    } else {
        qDebug() << "❌ Таймаут! (ожидаемо)";
    }
    
    qDebug() << "\n=== Пример 5: Динамическое управление ===";
    
    QMultiSignalWaiter waiter5;
    int idx3 = waiter5.add(&service3, &Service::ready, "service3");
    waiter5.add(&service4, &Service::ready, "service4");
    
    qDebug() << "Всего сигналов:" << waiter5.count();
    
    waiter5.remove(idx3);
    qDebug() << "После удаления сигнала 3 осталось:" << waiter5.count();
    
    waiter5.add(&service5, &Service::ready, "service5");
    qDebug() << "После добавления сигнала 5:" << waiter5.count();
    
    // Запускаем все
    service3.start(300);
    service4.start(100);
    service5.start(200);
    
    qDebug() << "Ожидаем первый сигнал...";
    result = waiter5.wait(2000);
    
    if (result >= 0) {
        qDebug() << "✅ Получен сигнал от" << waiter5.capturedName();
    } else {
        qDebug() << "❌ Таймаут!";
    }
    
    qDebug() << "\n=== Пример 6: Очистка ===";
    
    QMultiSignalWaiter waiter6;
    waiter6.add(&service1, &Service::ready, "ready1");
    waiter6.add(&service2, &Service::ready, "ready2");
    waiter6.add(&service3, &Service::ready, "ready3");
    
    qDebug() << "До очистки:" << waiter6.count();
    waiter6.clear();
    qDebug() << "После очистки:" << waiter6.count();
    
    result = waiter6.wait(100);
    qDebug() << "Ожидание после очистки вернуло:" << result << "(ожидаемо -1)";
    
    qDebug() << "\n=== Пример 7: Ожидание сигнала после эмиссии ===";
    
    Service service7("Сервис-7");
    
    // Эмитим сигнал ДО создания waiter
    qDebug() << "Эмитируем сигнал ДО создания waiter...";
    service7.start(50);
    
    // Ждем немного, чтобы сигнал точно был эмитирован
    QThread::msleep(100);
    
    // Создаем waiter ПОСЛЕ эмиссии
    QMultiSignalWaiter waiter7;
    waiter7.add(&service7, &Service::ready, "service7_ready");
    
    qDebug() << "Ожидаем сигнал, который уже был эмитирован...";
    result = waiter7.wait(1000);
    
    if (result >= 0) {
        qDebug() << "✅ Сигнал получен (хотя был эмитирован до wait)";
    } else {
        qDebug() << "❌ Таймаут! (сигнал был эмитирован до создания waiter)";
        qDebug() << "   Это ожидаемо - QSignalWaiter не сохраняет историю сигналов";
    }
    
    qDebug() << "\nГотово!";
    
    QTimer::singleShot(100, &app, &QCoreApplication::quit);
    return app.exec();
}

#include "multi_example.moc"
