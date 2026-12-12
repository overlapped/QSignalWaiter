#include <QCoreApplication>
#include <QMetaMethod>
#include <QPointer>
#include <QThread>
#include <QTimerEvent>

#include "qsignalwaiter.h"

/// @cond INTERNAL
/**
 * @brief Внутреннее состояние QSignalWaiter (pimpl).
 */
struct QSignalWaiter::Private
{
    WaitStatus m_status = WaitStatus::NotStarted;
    bool m_ready = false;
    bool m_emitted = false;
    bool m_waiting = false;

    int m_timerId = 0;
    QByteArray m_signalSignature;
    QByteArray m_capturedSignal;

    QMetaObject::Connection m_destroyedConnection;
    QPointer<const QObject> m_sender;
    QEventLoop *m_loop = nullptr;

    std::chrono::steady_clock::time_point m_startTime;
    mutable std::chrono::milliseconds m_elapsed{0};

    void stopTimer(QObject *q)
    {
        if (m_timerId && q) {
            q->killTimer(m_timerId);
            m_timerId = 0;
        }

        m_waiting = false;
    }

    void updateElapsedTime() const
    {
        if (m_waiting) {
            m_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - m_startTime);
        }
    }
};
/// @endcond

QSignalWaiter::QSignalWaiter(const QObject *sender, const QMetaMethod &signal, InternalTag tag)
    : QObject(nullptr)
    , m_dPtr(std::make_unique<Private>())
{
    Q_UNUSED(tag)
    initFromSignal(sender, signal);
}

QSignalWaiter::QSignalWaiter(const QObject *sender, const char *signal)
    : QObject(nullptr)
    , m_dPtr(std::make_unique<Private>())
{
    if (!sender || !signal) {
        qWarning() << "QSignalWaiter: invalid sender or signal";
        m_dPtr->m_status = WaitStatus::Invalid;
        return;
    }

    const QMetaObject *mo = sender->metaObject();
    const QByteArray normalized = QMetaObject::normalizedSignature(signal);
    const int index = mo->indexOfSignal(normalized.constData());

    if (index < 0) {
        qWarning() << "QSignalWaiter: signal not found:" << normalized;
        m_dPtr->m_status = WaitStatus::Invalid;
        return;
    }

    initFromSignal(sender, mo->method(index));
}

QSignalWaiter::~QSignalWaiter()
{
    stopTimer();
    disconnect();
}

void QSignalWaiter::initFromSignal(const QObject *sender, const QMetaMethod &signal)
{
    if (!sender || !signal.isValid()) {
        qWarning() << "QSignalWaiter: invalid sender or signal";
        m_dPtr->m_status = WaitStatus::Invalid;
        return;
    }

    m_dPtr->m_sender = sender;
    m_dPtr->m_signalSignature = signal.methodSignature();

    // Используем staticMetaObject, чтобы не вызывать виртуальный metaObject()
    // из конструктора: до завершения инициализации объекта это небезопасно.
    const int slotIndex = staticMetaObject.indexOfSlot("signalCaught()");

    if (slotIndex < 0) {
        qWarning() << "QSignalWaiter: internal slot signalCaught() not found";
        m_dPtr->m_status = WaitStatus::Invalid;
        return;
    }

    // Соединение по QMetaMethod не требует хранения строковой сигнатуры,
    // поэтому висячих указателей на временные QByteArray не возникает.
    if (!QObject::connect(sender, signal, this, staticMetaObject.method(slotIndex))) {
        qWarning() << "QSignalWaiter: failed to connect to signal" << signal.methodSignature();
        m_dPtr->m_status = WaitStatus::Invalid;
        return;
    }

    m_dPtr->m_destroyedConnection =
        QObject::connect(sender, &QObject::destroyed, this, &QSignalWaiter::senderDestroyed);
}

bool QSignalWaiter::wait(int msec, QEventLoop::ProcessEventsFlags flags)
{
    if (m_dPtr->m_waiting) {
        qWarning() << "QSignalWaiter::wait() called reentrantly";
        return false;
    }

    if (!QCoreApplication::instance()) {
        qWarning() << "QSignalWaiter::wait(): QCoreApplication is required";
        m_dPtr->m_status = WaitStatus::Invalid;
        return false;
    }

    if (QThread::currentThread() != thread()) {
        qWarning() << "QSignalWaiter::wait() must be called from the object's thread";
        m_dPtr->m_status = WaitStatus::Invalid;
        return false;
    }

    if (m_dPtr->m_sender.isNull()) {
        qWarning() << "QSignalWaiter: sender already destroyed";
        m_dPtr->m_status = WaitStatus::SenderDestroyed;
        return false;
    }

    // Сбрасываем состояние
    m_dPtr->m_ready = false;
    m_dPtr->m_emitted = false;
    m_dPtr->m_capturedSignal.clear();
    m_dPtr->m_startTime = std::chrono::steady_clock::now();
    m_dPtr->m_elapsed = std::chrono::milliseconds{0};
    m_dPtr->m_status = WaitStatus::Waiting;

    if (msec == 0) {
        // Проверка без ожидания: сигнал не мог быть пойман вне wait().
        m_dPtr->m_status = WaitStatus::Timeout;
        return false;
    }

    if (msec > 0) {
        m_dPtr->m_timerId = startTimer(msec);

        if (!m_dPtr->m_timerId) {
            qWarning() << "QSignalWaiter: failed to start timer";
            m_dPtr->m_status = WaitStatus::Invalid;
            return false;
        }
    }

    QEventLoop loop;
    m_dPtr->m_loop = &loop;
    m_dPtr->m_waiting = true;

    loop.exec(flags);

    if (m_dPtr->m_status == WaitStatus::Waiting) {
        m_dPtr->m_status = WaitStatus::Invalid;
    }

    m_dPtr->updateElapsedTime();
    stopTimer();
    m_dPtr->m_loop = nullptr;
    m_dPtr->m_emitted = m_dPtr->m_ready;

    return m_dPtr->m_ready;
}

QSignalWaiter::WaitStatus QSignalWaiter::waitStatus() const noexcept { return m_dPtr->m_status; }

bool QSignalWaiter::hasCapturedSignal() const noexcept { return m_dPtr->m_emitted; }

QByteArray QSignalWaiter::capturedSignalSignature() const noexcept
{
    return m_dPtr->m_capturedSignal;
}

std::chrono::milliseconds QSignalWaiter::elapsedTime() const noexcept
{
    m_dPtr->updateElapsedTime();
    return m_dPtr->m_elapsed;
}

void QSignalWaiter::signalCaught()
{
    if (!m_dPtr->m_waiting) {
        return;
    }

    m_dPtr->m_capturedSignal = m_dPtr->m_signalSignature;
    m_dPtr->m_ready = true;
    finishWait(WaitStatus::Signal);
}

void QSignalWaiter::cancelWait()
{
    if (!m_dPtr->m_waiting) {
        return;
    }

    finishWait(WaitStatus::Canceled);
}

void QSignalWaiter::senderDestroyed()
{
    if (!m_dPtr->m_waiting) {
        return;
    }

    finishWait(WaitStatus::SenderDestroyed);
    qWarning() << "QSignalWaiter: sender destroyed while waiting";
}

void QSignalWaiter::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_dPtr->m_timerId || !m_dPtr->m_waiting) {
        return;
    }

    finishWait(WaitStatus::Timeout);
}

void QSignalWaiter::finishWait(WaitStatus status)
{
    m_dPtr->m_status = status;
    m_dPtr->updateElapsedTime();
    stopTimer();

    if (m_dPtr->m_loop) {
        m_dPtr->m_loop->quit();
    }
}

void QSignalWaiter::stopTimer() { m_dPtr->stopTimer(this); }
