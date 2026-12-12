#ifndef QMULTISIGNALWAITER_H
#define QMULTISIGNALWAITER_H

#include "qsignalwaiter.h"

#include <QDebug>
#include <QEventLoop>
#include <QMetaMethod>
#include <QObject>

#include <memory>
#include <type_traits>

/**
 * @brief Синхронно ожидает первый из группы сигналов или таймаут.
 *
 * Ожидание реализовано через QEventLoop::exec(), поэтому объект должен
 * использоваться в потоке, в котором работает цикл обработки событий.
 * wait() обязан вызываться из потока, которому принадлежит объект.
 *
 * @note Объект нельзя уничтожать, пока выполняется wait().
 */
class QSIGNALWAITER_EXPORT QMultiSignalWaiter // NOLINT(cppcoreguidelines-special-member-functions)
    : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(QMultiSignalWaiter)

public:
    /**
     * @brief Причина завершения wait().
     */
    enum class WaitStatus
    {
        NotStarted,      ///< wait() ещё не вызывался.
        Waiting,         ///< Ожидание выполняется.
        Signal,          ///< Получен один из сигналов.
        Timeout,         ///< Истёк таймаут или проверка wait(0) не дала результата.
        Canceled,        ///< Ожидание отменено через cancelWait().
        SenderDestroyed, ///< Один из отправителей уничтожен.
        NoSignals,       ///< Не зарегистрировано ни одного сигнала.
        Invalid          ///< Некорректные параметры или окружение.
    };
    Q_ENUM(WaitStatus)

    /**
     * @brief Создает waiter.
     * @param parent Родительский QObject.
     */
    explicit QMultiSignalWaiter(QObject *parent = nullptr);

    /// @brief Уничтожает waiter и отключает все сигналы.
    ~QMultiSignalWaiter() override;

    /**
     * @brief Добавляет сигнал в группу ожидания.
     * @tparam Sender Класс-отправитель, наследник QObject.
     * @tparam Signal Тип указателя на функцию-член (сигнал).
     * @param sender Отправитель сигнала; должен быть жив на момент вызова.
     * @param signal Указатель на сигнал, например &Worker::finished.
     * @param name Произвольное имя для идентификации сигнала.
     * @return Индекс записи или -1 при ошибке.
     */
    template<typename Sender, typename Signal,
             std::enable_if_t<std::is_member_function_pointer_v<Signal>, bool> = true>
    int add(Sender *sender, Signal signal, const QString &name = QString())
    {
        static_assert(std::is_member_function_pointer_v<Signal>,
                      "Signal must be a member function pointer");

        if (!sender) {
            qWarning() << "QMultiSignalWaiter: sender is null";
            return -1;
        }

        return addMethod(sender, QMetaMethod::fromSignal(signal), name);
    }

    /**
     * @brief Добавляет сигнал по строковой сигнатуре (SIGNAL-стиль).
     * @param sender Отправитель сигнала.
     * @param signal Сигнатура сигнала, например "finished()".
     * @param name Произвольное имя для идентификации сигнала.
     * @return Индекс записи или -1 при ошибке.
     */
    int add(const QObject *sender, const char *signal, const QString &name = QString());

    /**
     * @brief Удаляет запись по индексу; индексы оставшихся записей сдвигаются.
     * @param index Индекс удаляемой записи.
     */
    void remove(int index);

    /// @brief Удаляет все записи.
    void clear();

    /**
     * @brief Запускает цикл ожидания любого из сигналов.
     * @param msec Таймаут в миллисекундах: -1 — без таймаута, 0 — проверить без ожидания.
     * @param flags Флаги обработки событий.
     * @return Индекс сработавшей записи или -1 при таймауте/отмене/ошибке.
     */
    int wait(int msec = -1, QEventLoop::ProcessEventsFlags flags = QEventLoop::AllEvents);

    /// @return Причина завершения последнего wait().
    [[nodiscard]] WaitStatus waitStatus() const noexcept;

    /// @return true, если последний wait() завершился получением сигнала.
    [[nodiscard]] bool hasCapturedSignal() const noexcept;

    /// @return Индекс сработавшей записи или -1.
    [[nodiscard]] int capturedIndex() const noexcept;

    /// @return Имя сработавшей записи или пустую строку.
    [[nodiscard]] QString capturedName() const noexcept;

    /// @return Количество зарегистрированных сигналов.
    [[nodiscard]] int count() const noexcept;

    /// @return true, если выполняется wait().
    [[nodiscard]] bool isWaiting() const noexcept;

public Q_SLOTS: // NOLINT(readability-redundant-access-specifiers)
    /// @brief Отменяет текущее ожидание, если оно выполняется.
    void cancelWait();

    /**
     * @brief Внутренний слот: обрабатывает полученный сигнал.
     * @param index Индекс записи, которой принадлежит сигнал.
     */
    void onSignalReceived(int index);

    /**
     * @brief Внутренний слот: обрабатывает уничтожение отправителя.
     * @param index Индекс записи, которой принадлежит отправитель.
     */
    void onSenderDestroyed(int index);

protected:
    /// @brief Обрабатывает истечение таймера ожидания.
    /// @param event Событие таймера.
    void timerEvent(QTimerEvent *event) override;

private:
    struct Private;

    std::unique_ptr<Private> m_dPtr;

    int addMethod(const QObject *sender, const QMetaMethod &signal, const QString &name);
};

#endif // QMULTISIGNALWAITER_H
