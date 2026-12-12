#ifndef QSIGNALWAITER_H
#define QSIGNALWAITER_H

#include "qsignalwaiter_global.h"

#include <QByteArray>
#include <QDebug>
#include <QEventLoop>
#include <QMetaMethod>
#include <QObject>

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
 * (обычно главный поток QCoreApplication). wait() обязан вызываться из
 * потока, которому принадлежит объект.
 *
 * @note Объект нельзя уничтожать, пока выполняется wait().
 */
class QSIGNALWAITER_EXPORT QSignalWaiter // NOLINT(cppcoreguidelines-special-member-functions)
    : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(QSignalWaiter)

public:
    /**
     * @brief Причина завершения wait().
     */
    enum class WaitStatus
    {
        NotStarted,      ///< wait() ещё не вызывался.
        Waiting,         ///< Ожидание выполняется.
        Signal,          ///< Сигнал получен.
        Timeout,         ///< Истёк таймаут.
        Canceled,        ///< Ожидание отменено через cancelWait().
        SenderDestroyed, ///< Отправитель уничтожен.
        Invalid          ///< Некорректные параметры или окружение.
    };
    Q_ENUM(WaitStatus)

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
        : QSignalWaiter(sender, QMetaMethod::fromSignal(signal), InternalTag{})
    {
        static_assert(std::is_member_function_pointer_v<Signal>,
                      "Signal must be a member function pointer");
    }

    /**
     * @brief Подключается к сигналу по строковой сигнатуре (SIGNAL-стиль).
     * @param sender Отправитель сигнала.
     * @param signal Сигнатура сигнала, например "finished()".
     */
    QSignalWaiter(const QObject *sender, const char *signal);

    /// @brief Уничтожает waiter и отключает все соединения.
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
    static bool wait(Sender *sender, Signal signal, int msec = -1,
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

    /// @return Причина завершения последнего wait().
    [[nodiscard]] WaitStatus waitStatus() const noexcept;

    /// @return true, если последний wait() завершился получением сигнала.
    [[nodiscard]] bool hasCapturedSignal() const noexcept;

    /// @return Сигнатура сигнала, полученного в последнем wait().
    [[nodiscard]] QByteArray capturedSignalSignature() const noexcept;

    /// @return Время ожидания, прошедшее с начала последнего wait().
    [[nodiscard]] std::chrono::milliseconds elapsedTime() const noexcept;

public Q_SLOTS: // NOLINT(readability-redundant-access-specifiers)
    /// @brief Внутренний слот: фиксирует получение сигнала.
    void signalCaught();

    /// @brief Отменяет текущее ожидание, если оно выполняется.
    void cancelWait();

    /// @brief Внутренний слот: обрабатывает уничтожение отправителя.
    void senderDestroyed();

protected:
    /// @brief Обрабатывает истечение таймера ожидания.
    /// @param event Событие таймера.
    void timerEvent(QTimerEvent *event) override;

private:
    struct Private;
    struct InternalTag
    {
    };

    QSignalWaiter(const QObject *sender, const QMetaMethod &signal, InternalTag tag);

    std::unique_ptr<Private> m_dPtr;

    void initFromSignal(const QObject *sender, const QMetaMethod &signal);
    void finishWait(WaitStatus status);
    void stopTimer();
};

#endif // QSIGNALWAITER_H
