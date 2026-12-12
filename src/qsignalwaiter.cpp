#include <QMetaMethod>
#include <QTimerEvent>

#include "qsignalwaiter.h"

QSignalWaiter::QSignalWaiter(const QObject *sender, const char *signal)
    : QObject(nullptr)
    , d_ptr(std::make_unique<Private>())
{
    if (!sender || !signal) {
        qWarning() << "QSignalWaiter: invalid sender or signal";
        return;
    }

    const QMetaObject *mo = sender->metaObject();
    const QByteArray normalized = QMetaObject::normalizedSignature(signal);
    const int index = mo->indexOfSignal(normalized.constData());

    if (index < 0) {
        qWarning() << "QSignalWaiter: signal not found:" << normalized;
        return;
    }

    init(sender, mo->method(index));
}

QSignalWaiter::~QSignalWaiter()
{
    stopTimer();
    disconnect();
}

void QSignalWaiter::init(const QObject *sender, const QMetaMethod &signal)
{
    d_ptr->sender = sender;
    d_ptr->signalSignature = signal.methodSignature();

    const int slotIndex = metaObject()->indexOfSlot("signalCaught()");

    if (slotIndex < 0) {
        qWarning() << "QSignalWaiter: internal slot signalCaught() not found";
        return;
    }

    // Соединение по QMetaMethod не требует хранения строковой сигнатуры,
    // поэтому висячих указателей на временные QByteArray не возникает.
    if (!QObject::connect(sender, signal, this, metaObject()->method(slotIndex))) {
        qWarning() << "QSignalWaiter: failed to connect to signal" << signal.methodSignature();
        return;
    }

    d_ptr->destroyedConnection = QObject::connect(sender, &QObject::destroyed,
                                                 this, &QSignalWaiter::senderDestroyed);
}

bool QSignalWaiter::wait(int msec, QEventLoop::ProcessEventsFlags flags)
{
    if (d_ptr->waiting) {
        qWarning() << "QSignalWaiter::wait() called reentrantly";
        return false;
    }

    if (d_ptr->sender.isNull()) {
        qWarning() << "QSignalWaiter: sender already destroyed";
        return false;
    }

    // Сбрасываем состояние
    d_ptr->ready = false;
    d_ptr->emitted = false;
    d_ptr->timeout = false;
    d_ptr->destroyed = false;
    d_ptr->capturedSignal.clear();
    d_ptr->startTime = std::chrono::steady_clock::now();
    d_ptr->elapsed = std::chrono::milliseconds{0};

    if (msec == 0) {
        // Проверка без ожидания: сигнал не мог быть пойман вне wait().
        return false;
    }

    if (msec > 0) {
        d_ptr->timerId = startTimer(msec);

        if (!d_ptr->timerId) {
            qWarning() << "QSignalWaiter: failed to start timer";
            return false;
        }
    }

    QEventLoop loop;
    d_ptr->loop = &loop;
    d_ptr->waiting = true;

    loop.exec(flags);

    d_ptr->updateElapsedTime();
    stopTimer();
    d_ptr->loop = nullptr;
    d_ptr->emitted = d_ptr->ready;

    return d_ptr->ready;
}

bool QSignalWaiter::hasCapturedSignal() const noexcept
{
    return d_ptr->emitted;
}

QByteArray QSignalWaiter::capturedSignalSignature() const noexcept
{
    return d_ptr->capturedSignal;
}

std::chrono::milliseconds QSignalWaiter::elapsedTime() const noexcept
{
    d_ptr->updateElapsedTime();
    return d_ptr->elapsed;
}

void QSignalWaiter::signalCaught()
{
    if (!d_ptr->waiting) {
        return;
    }

    d_ptr->capturedSignal = d_ptr->signalSignature;
    d_ptr->ready = true;
    d_ptr->updateElapsedTime();
    stopTimer();

    if (d_ptr->loop) {
        d_ptr->loop->quit();
    }
}

void QSignalWaiter::cancelWait()
{
    if (!d_ptr->waiting) {
        return;
    }

    d_ptr->timeout = true;
    d_ptr->updateElapsedTime();
    stopTimer();

    if (d_ptr->loop) {
        d_ptr->loop->quit();
    }
}

void QSignalWaiter::senderDestroyed()
{
    if (!d_ptr->waiting) {
        return;
    }

    d_ptr->destroyed = true;
    d_ptr->updateElapsedTime();
    stopTimer();

    if (d_ptr->loop) {
        d_ptr->loop->quit();
    }

    qWarning() << "QSignalWaiter: sender destroyed while waiting";
}

void QSignalWaiter::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == d_ptr->timerId) {
        cancelWait();
    }
}

void QSignalWaiter::stopTimer()
{
    d_ptr->stopTimer(this);
}
