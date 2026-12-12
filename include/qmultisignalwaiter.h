#ifndef QMULTISIGNALWAITER_H
#define QMULTISIGNALWAITER_H

#include "qsignalwaiter.h"

#include <QDebug>
#include <QEventLoop>
#include <QMetaMethod>
#include <QObject>
#include <QPointer>

#include <chrono>
#include <memory>
#include <type_traits>
#include <vector>

namespace QSignalWaiterPrivate {

/**
 * @brief Внутренний обработчик одного подключенного сигнала.
 *
 * Хранит текущий индекс записи и пересылает уведомления в QMultiSignalWaiter.
 * Индекс обновляется при удалении записей, поэтому обработчик всегда
 * сообщает актуальную позицию.
 */
class QSIGNALWAITER_EXPORT SignalHandler : public QObject
{
    Q_OBJECT

public:
    /**
     * @param index Начальный индекс записи в QMultiSignalWaiter.
     * @param parent Родительский объект (обычно не используется).
     */
    explicit SignalHandler(int index, QObject *parent = nullptr)
        : QObject(parent)
        , m_index(index)
    {
    }

    void setIndex(int index) { m_index = index; }
    int index() const noexcept { return m_index; }

signals:
    void triggered(int index);
    void senderDestroyed(int index);

public Q_SLOTS:
    void onSignal() { emit triggered(m_index); }
    void onSenderDestroyed() { emit senderDestroyed(m_index); }

private:
    int m_index = -1;
};

} // namespace QSignalWaiterPrivate

/**
 * @brief Синхронно ожидает первый из группы сигналов или таймаут.
 *
 * Ожидание реализовано через QEventLoop::exec(), поэтому объект должен
 * использоваться в потоке, в котором работает цикл обработки событий.
 *
 * @note Объект нельзя уничтожать, пока выполняется wait().
 */
class QSIGNALWAITER_EXPORT QMultiSignalWaiter : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(QMultiSignalWaiter)

public:
    explicit QMultiSignalWaiter(QObject *parent = nullptr);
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

    bool hasCapturedSignal() const noexcept;
    int capturedIndex() const noexcept;
    QString capturedName() const noexcept;
    int count() const noexcept;
    bool isWaiting() const noexcept;

public Q_SLOTS:
    void cancelWait();
    void onSignalReceived(int index);
    void onSenderDestroyed(int index);

protected:
    void timerEvent(QTimerEvent *event) override;

private:
    struct Entry
    {
        std::unique_ptr<QSignalWaiterPrivate::SignalHandler> handler;
        QMetaObject::Connection connection;
        QString name;
        QPointer<const QObject> sender;
        bool triggered = false;
    };

    struct Private
    {
        int timerId = 0;
        QEventLoop *loop = nullptr;

        std::chrono::steady_clock::time_point startTime;
        mutable std::chrono::milliseconds elapsed{0};

        void stopTimer(QObject *q) {
            if (timerId && q) {
                q->killTimer(timerId);
                timerId = 0;
            }
        }

        void updateElapsedTime() const {
            elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - startTime);
        }
    };

    std::unique_ptr<Private> d_ptr;
    std::vector<Entry> m_entries;
    int m_capturedIndex = -1;
    bool m_waiting = false;
    bool m_completed = false;

    int addMethod(const QObject *sender, const QMetaMethod &signal, const QString &name);
    bool captureTriggered();
    void clearTriggered();
};

#endif // QMULTISIGNALWAITER_H
