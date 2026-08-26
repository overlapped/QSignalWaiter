#ifndef QMULTISIGNALWAITER_H
#define QMULTISIGNALWAITER_H

#include "qsignalwaiter.h"
#include <vector>
#include <memory>
#include <QPointer>
#include <QAtomicInt>

// Вспомогательный класс для обработки сигналов
class SignalHandler : public QObject
{
    Q_OBJECT
public: SignalHandler(QObject *parent, int idx) : QObject(parent), m_index(idx) {}

    void setParentWaiter(QObject *waiter) { m_waiter = waiter; }
    void setIndex(int idx) {
        m_index = idx;
    }
    int index() const { return m_index; }

public Q_SLOTS:
    void onSignal() {
        if (m_waiter) {
            QMetaObject::invokeMethod(m_waiter, "onSignalReceived", Qt::QueuedConnection, Q_ARG(int, m_index));
        }
    }

private:
    int m_index;
    QPointer<QObject> m_waiter;
};

class QSIGNALWAITER_EXPORT QMultiSignalWaiter : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(QMultiSignalWaiter)

public:
    QMultiSignalWaiter(QObject *parent = nullptr);
    ~QMultiSignalWaiter() override;

    template<typename Sender, typename Signal>
    int add(Sender *sender, Signal signal, const QString &name = QString()) {
        static_assert(std::is_member_function_pointer_v<Signal>, "Signal must be a member function pointer");

        int index = static_cast<int>(m_entries.size());

        auto handler = std::make_shared<SignalHandler>(this, index);
        handler->setParentWaiter(this);

        auto conn = QObject::connect(sender, signal, handler.get(), &SignalHandler::onSignal);

        Entry entry;
        entry.handler = handler;
        entry.connection = conn;
        entry.name = name;
        entry.index = index;
        entry.sender = sender;
        entry.triggered.storeRelaxed(0);

        m_entries.push_back(std::move(entry));
        return index;
    }

    int add(const QObject *sender, const char *signal, const QString &name = QString());
    void remove(int index);
    void clear();

    int wait(int msec = -1, QEventLoop::ProcessEventsFlags flags = QEventLoop::AllEvents);

    bool hasCapturedSignal() const noexcept;
    int capturedIndex() const noexcept;
    QString capturedName() const noexcept;
    int count() const noexcept;
    bool isWaiting() const noexcept;

public Q_SLOTS:
    void cancelWait();
    void onSignalReceived(int index);

protected:
    void timerEvent(QTimerEvent *event) override;

private:
    struct Entry
    {
        std::shared_ptr<SignalHandler> handler;
        QMetaObject::Connection connection;
        QString name;
        int index = -1;
        QPointer<const QObject> sender;
        QAtomicInt triggered{0};
    };

    struct Private
    {
        int timerId = 0;
        std::chrono::steady_clock::time_point startTime;
        std::chrono::milliseconds elapsed{0};
        int timeoutMs = -1;

        void stopTimer(QObject *q) {
            if (timerId && q) {
                q->killTimer(timerId);
                timerId = 0;
            }
        }

        void updateElapsedTime() {
            elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime);
        }
    };

    std::unique_ptr<Private> d_ptr;
    std::vector<Entry> m_entries;
    int m_capturedIndex = -1;
    bool m_waiting = false;
    bool m_completed = false;
    QEventLoop::ProcessEventsFlags m_flags = QEventLoop::AllEvents;

    void resetState();
    bool isCompleted() const noexcept;
    void processEvents(QEventLoop::ProcessEventsFlags flags);
};

#endif // QMULTISIGNALWAITER_H
