#ifndef QSIGNALWAITER_H
#define QSIGNALWAITER_H

#include "qsignalwaiter_global.h"
#include <QObject>
#include <QEventLoop>
#include <QMetaMethod>
#include <QPointer>
#include <memory>
#include <chrono>

QT_BEGIN_NAMESPACE
class QTimerEvent;
QT_END_NAMESPACE

/**
 * @brief Блокирует выполнение до выброса сигнала или таймаута
 */
class QSIGNALWAITER_EXPORT QSignalWaiter : public QObject
{
    Q_OBJECT Q_DISABLE_COPY(QSignalWaiter)

public:
    template<typename Sender, typename Signal>
    QSignalWaiter(Sender *sender, Signal signal) : QObject(nullptr), d_ptr(std::make_unique<Private>()) {
        static_assert(std::is_member_function_pointer_v<Signal>, "Signal must be a member function pointer");

        d_ptr->sender = sender;

        QObject::connect(sender, signal, this, &QSignalWaiter::signalCaught);

        // Следим за разрушением отправителя
        d_ptr->destroyedConnection = QObject::connect(sender, &QObject::destroyed, this, &QSignalWaiter::senderDestroyed);

        if (!d_ptr->destroyedConnection) {
            qWarning() << "QSignalWaiter: failed to connect destroyed() signal";
        }
    }

    QSignalWaiter(const QObject *sender, const char *signal);

    ~QSignalWaiter() override;

    /**
     * @brief Статический удобный метод
     */
    template<typename Sender, typename Signal>
    static bool wait(Sender *sender, Signal signal,
                     int msec = -1,
                     QEventLoop::ProcessEventsFlags flags = QEventLoop::AllEvents) {
        QSignalWaiter waiter(sender, signal);
        return waiter.wait(msec, flags);
    }

    bool wait(int msec = -1, QEventLoop::ProcessEventsFlags flags = QEventLoop::AllEvents);

    bool hasCapturedSignal() const noexcept;
    QByteArray capturedSignalSignature() const noexcept;
    std::chrono::milliseconds elapsedTime() const noexcept;

public Q_SLOTS:
    void signalCaught();
    void cancelWait();
    void senderDestroyed();

protected:
    void timerEvent(QTimerEvent *event) override;

private:
    struct Private
    {
        bool ready = false;
        bool emitted = false;
        bool timeout = false;
        bool waiting = false;
        bool destroyed = false;

        int timerId = 0;
        QByteArray capturedSignal;
        QEventLoop::ProcessEventsFlags flags = QEventLoop::AllEvents;

        QMetaObject::Connection destroyedConnection;
        QPointer<const QObject> sender;

        std::chrono::steady_clock::time_point startTime;
        std::chrono::milliseconds elapsed{0};

        void stopTimer(QObject *q) {
            if (timerId && q) {
                q->killTimer(timerId);
                timerId = 0;
            }

            waiting = false;
        }

        bool isCompleted() const noexcept {
            return ready || timeout || destroyed;
        }

        void updateElapsedTime() {
            if (waiting) {
                elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime);
            }
        }
    };

    std::unique_ptr<Private> d_ptr;

    void init(const QObject *sender, const QMetaMethod &signal);
    void stopTimer();
    bool canProcessEvents() const noexcept;
};

#endif // QSIGNALWAITER_H
