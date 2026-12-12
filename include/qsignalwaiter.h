#ifndef QSIGNALWAITER_H
#define QSIGNALWAITER_H

#include "qsignalwaiter_global.h"

#include <QByteArray>
#include <QDebug>
#include <QEventLoop>
#include <QMetaMethod>
#include <QObject>
#include <QPointer>

#include <chrono>
#include <memory>
#include <type_traits>

QT_BEGIN_NAMESPACE
class QTimerEvent;
QT_END_NAMESPACE

/**
 * @brief Синхронно ожидает выброс сигнала или истечение таймаута.
 *
 * Ожидание реализовано через QEventLoop::exec(), поэтому объект должен
 * использоваться в потоке, в котором работает цикл обработки событий
 * (обычно главный поток QCoreApplication).
 *
 * @note Объект нельзя уничтожать, пока выполняется wait().
 */
class QSIGNALWAITER_EXPORT QSignalWaiter : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(QSignalWaiter)

public:
    /**
     * @brief Подключается к сигналу по указателю на член-функцию.
     * @tparam Sender Класс-отправитель, наследник QObject.
     * @tparam Signal Тип указателя на функцию-член (сигнал).
     * @param sender Отправитель сигнала; должен быть жив на момент вызова.
     * @param signal Указатель на сигнал, например &Worker::finished.
     */
    template<typename Sender, typename Signal,
             std::enable_if_t<std::is_member_function_pointer_v<Signal>, bool> = true>
    QSignalWaiter(Sender *sender, Signal signal)
        : QObject(nullptr)
        , d_ptr(std::make_unique<Private>())
    {
        static_assert(std::is_member_function_pointer_v<Signal>,
                      "Signal must be a member function pointer");

        if (!sender) {
            qWarning() << "QSignalWaiter: sender is null";
            return;
        }

        d_ptr->sender = sender;
        d_ptr->signalSignature = QMetaMethod::fromSignal(signal).methodSignature();

        const auto connection = QObject::connect(sender, signal, this, &QSignalWaiter::signalCaught);
        if (!connection) {
            qWarning() << "QSignalWaiter: failed to connect to signal" << d_ptr->signalSignature;
            return;
        }

        // Следим за разрушением отправителя
        d_ptr->destroyedConnection = QObject::connect(sender, &QObject::destroyed,
                                                     this, &QSignalWaiter::senderDestroyed);
        if (!d_ptr->destroyedConnection) {
            qWarning() << "QSignalWaiter: failed to connect destroyed() signal";
        }
    }

    /**
     * @brief Подключается к сигналу по строковой сигнатуре (SIGNAL-стиль).
     * @param sender Отправитель сигнала.
     * @param signal Сигнатура сигнала, например "finished()".
     */
    QSignalWaiter(const QObject *sender, const char *signal);

    ~QSignalWaiter() override;

    /**
     * @brief Создает временный waiter и ждет сигнал.
     * @param sender Отправитель сигнала.
     * @param signal Указатель на сигнал.
     * @param msec Таймаут в миллисекундах: -1 — без таймаута, 0 — не ждать.
     * @param flags Флаги обработки событий.
     * @return true, если сигнал получен до таймаута.
     */
    template<typename Sender, typename Signal>
    static bool wait(Sender *sender, Signal signal,
                     int msec = -1,
                     QEventLoop::ProcessEventsFlags flags = QEventLoop::AllEvents)
    {
        QSignalWaiter waiter(sender, signal);
        return waiter.wait(msec, flags);
    }

    /**
     * @brief Запускает цикл ожидания сигнала.
     * @param msec Таймаут в миллисекундах: -1 — без таймаута, 0 — не ждать.
     * @param flags Флаги обработки событий.
     * @return true, если сигнал получен до таймаута.
     */
    bool wait(int msec = -1, QEventLoop::ProcessEventsFlags flags = QEventLoop::AllEvents);

    /// @return true, если последний wait() завершился получением сигнала.
    bool hasCapturedSignal() const noexcept;

    /// @return Сигнатура сигнала, полученного в последнем wait().
    QByteArray capturedSignalSignature() const noexcept;

    /// @return Время ожидания, прошедшее с начала последнего wait().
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
        QByteArray signalSignature;
        QByteArray capturedSignal;

        QMetaObject::Connection destroyedConnection;
        QPointer<const QObject> sender;
        QEventLoop *loop = nullptr;

        std::chrono::steady_clock::time_point startTime;
        mutable std::chrono::milliseconds elapsed{0};

        void stopTimer(QObject *q) {
            if (timerId && q) {
                q->killTimer(timerId);
                timerId = 0;
            }

            waiting = false;
        }

        void updateElapsedTime() const {
            if (waiting) {
                elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - startTime);
            }
        }
    };

    std::unique_ptr<Private> d_ptr;

    void init(const QObject *sender, const QMetaMethod &signal);
    void stopTimer();
};

#endif // QSIGNALWAITER_H
