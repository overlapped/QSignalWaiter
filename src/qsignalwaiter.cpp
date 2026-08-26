#include <QCoreApplication>
#include <QTimerEvent>
#include <QMetaMethod>
#include <QThread>
#include <chrono>

#include "qsignalwaiter.h"

QSignalWaiter::QSignalWaiter(const QObject *sender, const char *signal)
    : QObject(nullptr)
    , d_ptr(std::make_unique<Private>())
{
    if (!sender || !signal)
    {
        qWarning() << "QSignalWaiter: invalid sender or signal";
        return;
    }

    const QMetaObject *mo = sender->metaObject();
    QByteArray normalized = QMetaObject::normalizedSignature(signal);
    int idx = mo->indexOfSignal(normalized.constData());

    if (idx == -1)
    {
        qWarning() << "QSignalWaiter: signal not found:" << normalized;
        return;
    }

    init(sender, mo->method(idx));
}

QSignalWaiter::~QSignalWaiter()
{
    stopTimer();
    disconnect();
}

void QSignalWaiter::init(const QObject *sender, const QMetaMethod &signal)
{
    d_ptr->sender = sender;

    QByteArray signalSignature = signal.methodSignature();

    QString signalStr = QString::fromUtf8(signalSignature);

    if (!signalStr.startsWith("2"))
    {
        signalStr.prepend("2"); // Код для сигнала в Qt
    }

    bool connected = false;

    const char *signalPtr = signalStr.toUtf8().constData();

    if (!QObject::connect(sender, signalPtr, this, SLOT(signalCaught())))
    {
        qWarning() << "QSignalWaiter: failed to connect to signal" << signalSignature;
        return;
    }

    d_ptr->destroyedConnection = QObject::connect(sender, &QObject::destroyed, this, &QSignalWaiter::senderDestroyed);
}

bool QSignalWaiter::wait(int msec, QEventLoop::ProcessEventsFlags flags)
{
    if (d_ptr->waiting)
    {
        qWarning() << "QSignalWaiter::wait() called reentrantly";
        return false;
    }

    if (d_ptr->sender.isNull())
    {
        qWarning() << "QSignalWaiter: sender already destroyed";
        return false;
    }

    // Сбрасываем состояние
    d_ptr->ready = false;
    d_ptr->emitted = false;
    d_ptr->timeout = false;
    d_ptr->destroyed = false;
    d_ptr->capturedSignal.clear();
    d_ptr->flags = flags;
    d_ptr->startTime = std::chrono::steady_clock::now();
    d_ptr->elapsed = std::chrono::milliseconds{0};

    if (msec == 0)
    {
        return false;
    }

    if (msec > 0)
    {
        d_ptr->timerId = startTimer(msec);

        if (!d_ptr->timerId)
        {
            qWarning() << "QSignalWaiter: failed to start timer";
            return false;
        }
    }

    flags |= QEventLoop::WaitForMoreEvents;

    d_ptr->waiting = true;

    while (!d_ptr->isCompleted())
    {
        QCoreApplication::processEvents(flags);

        if (!d_ptr->isCompleted())
        {
            QThread::msleep(1);
        }
    }

    d_ptr->updateElapsedTime();
    stopTimer();
    d_ptr->waiting = false;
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
    if (d_ptr->waiting)
    {
        const_cast<QSignalWaiter *>(this)->d_ptr->updateElapsedTime();
    }

    return d_ptr->elapsed;
}

void QSignalWaiter::signalCaught()
{
    if (!d_ptr->waiting)
    {
        return;
    }

    if (sender())
    {
        const QMetaObject *mo = sender()->metaObject();

        for (int i = 0; i < mo->methodCount(); ++i)
        {
            QMetaMethod method = mo->method(i);

            if (method.methodType() == QMetaMethod::Signal && method.isValid())
            {
                if (method.methodSignature().contains("()"))
                {
                    d_ptr->capturedSignal = method.methodSignature();
                    break;
                }
            }
        }
    }

    d_ptr->ready = true;
    d_ptr->updateElapsedTime();
    stopTimer();
}

void QSignalWaiter::cancelWait()
{
    if (!d_ptr->waiting)
    {
        return;
    }

    d_ptr->timeout = true;
    d_ptr->updateElapsedTime();
    stopTimer();
}

void QSignalWaiter::senderDestroyed()
{
    d_ptr->destroyed = true;
    d_ptr->updateElapsedTime();
    stopTimer();
    qWarning() << "QSignalWaiter: sender destroyed while waiting";
}

void QSignalWaiter::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == d_ptr->timerId)
    {
        cancelWait();
    }
}

void QSignalWaiter::stopTimer()
{
    d_ptr->stopTimer(this);
}

bool QSignalWaiter::canProcessEvents() const noexcept
{
    return !d_ptr->isCompleted();
}
