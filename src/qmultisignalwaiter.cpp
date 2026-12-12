#include <QCoreApplication>
#include <QTimerEvent>

#include "qmultisignalwaiter.h"

using QSignalWaiterPrivate::SignalHandler;

QMultiSignalWaiter::QMultiSignalWaiter(QObject *parent)
    : QObject(parent)
    , d_ptr(std::make_unique<Private>())
{
}

QMultiSignalWaiter::~QMultiSignalWaiter()
{
    clear();
}

int QMultiSignalWaiter::add(const QObject *sender, const char *signal, const QString &name)
{
    if (!sender || !signal) {
        qWarning() << "QMultiSignalWaiter: invalid sender or signal";
        return -1;
    }

    const QByteArray normalized = QMetaObject::normalizedSignature(signal);
    const int index = sender->metaObject()->indexOfSignal(normalized.constData());

    if (index < 0) {
        qWarning() << "QMultiSignalWaiter: signal not found:" << normalized;
        return -1;
    }

    return addMethod(sender, sender->metaObject()->method(index), name);
}

int QMultiSignalWaiter::addMethod(const QObject *sender, const QMetaMethod &signal,
                                  const QString &name)
{
    if (!sender || !signal.isValid()) {
        qWarning() << "QMultiSignalWaiter: invalid sender or signal" << name;
        return -1;
    }

    const int index = static_cast<int>(m_entries.size());
    auto handler = std::make_unique<SignalHandler>(index);

    const QMetaObject *handlerMeta = handler->metaObject();
    const QMetaMethod handlerSlot = handlerMeta->method(handlerMeta->indexOfSlot("onSignal()"));

    const auto connection = QObject::connect(sender, signal, handler.get(), handlerSlot);
    if (!connection) {
        qWarning() << "QMultiSignalWaiter: failed to connect to signal" << name;
        return -1;
    }

    QObject::connect(sender, &QObject::destroyed, handler.get(),
                     &SignalHandler::onSenderDestroyed);
    QObject::connect(handler.get(), &SignalHandler::triggered,
                     this, &QMultiSignalWaiter::onSignalReceived);
    QObject::connect(handler.get(), &SignalHandler::senderDestroyed,
                     this, &QMultiSignalWaiter::onSenderDestroyed);

    Entry entry;
    entry.handler = std::move(handler);
    entry.connection = connection;
    entry.name = name;
    entry.sender = sender;
    entry.triggered = false;

    m_entries.push_back(std::move(entry));
    return index;
}

void QMultiSignalWaiter::remove(int index)
{
    if (index < 0 || index >= static_cast<int>(m_entries.size())) {
        return;
    }

    QObject::disconnect(m_entries[index].connection);
    m_entries.erase(m_entries.begin() + index);

    // После удаления индексы оставшихся записей меняются — обновляем
    // обработчики, чтобы уведомления приходили с актуальной позицией.
    for (int i = 0; i < static_cast<int>(m_entries.size()); ++i) {
        if (m_entries[i].handler) {
            m_entries[i].handler->setIndex(i);
        }
    }
}

void QMultiSignalWaiter::clear()
{
    for (auto &entry : m_entries) {
        QObject::disconnect(entry.connection);
    }

    m_entries.clear();
    m_capturedIndex = -1;
    m_completed = false;
}

int QMultiSignalWaiter::wait(int msec, QEventLoop::ProcessEventsFlags flags)
{
    if (m_waiting) {
        qWarning() << "QMultiSignalWaiter::wait() called reentrantly";
        return -1;
    }

    if (m_entries.empty()) {
        qWarning() << "QMultiSignalWaiter: no signals registered";
        return -1;
    }

    m_capturedIndex = -1;
    m_completed = false;
    d_ptr->startTime = std::chrono::steady_clock::now();
    d_ptr->elapsed = std::chrono::milliseconds{0};

    // Некоторые отправители могли быть уничтожены до начала ожидания.
    for (const auto &entry : m_entries) {
        if (entry.sender.isNull()) {
            qWarning() << "QMultiSignalWaiter: sender already destroyed";
            return -1;
        }
    }

    // Сигнал мог прийти до вызова wait() — забираем его без блокировки.
    if (captureTriggered()) {
        d_ptr->updateElapsedTime();
        clearTriggered();
        return m_capturedIndex;
    }

    if (msec == 0) {
        // Проверка без ожидания: обрабатываем уже накопившиеся события.
        QCoreApplication::processEvents(flags);
        captureTriggered();
        d_ptr->updateElapsedTime();
        clearTriggered();
        return m_capturedIndex;
    }

    if (msec > 0) {
        d_ptr->timerId = startTimer(msec);

        if (!d_ptr->timerId) {
            qWarning() << "QMultiSignalWaiter: failed to start timer";
            return -1;
        }
    }

    QEventLoop loop;
    d_ptr->loop = &loop;
    m_waiting = true;

    loop.exec(flags);

    d_ptr->updateElapsedTime();
    d_ptr->stopTimer(this);
    d_ptr->loop = nullptr;
    m_waiting = false;
    clearTriggered();

    return m_capturedIndex;
}

bool QMultiSignalWaiter::hasCapturedSignal() const noexcept
{
    return m_capturedIndex >= 0;
}

int QMultiSignalWaiter::capturedIndex() const noexcept
{
    return m_capturedIndex;
}

QString QMultiSignalWaiter::capturedName() const noexcept
{
    if (m_capturedIndex >= 0 && m_capturedIndex < static_cast<int>(m_entries.size())) {
        return m_entries[m_capturedIndex].name;
    }

    return QString();
}

int QMultiSignalWaiter::count() const noexcept
{
    return static_cast<int>(m_entries.size());
}

bool QMultiSignalWaiter::isWaiting() const noexcept
{
    return m_waiting;
}

void QMultiSignalWaiter::cancelWait()
{
    if (!m_waiting) {
        return;
    }

    m_completed = true;
    d_ptr->stopTimer(this);

    if (d_ptr->loop) {
        d_ptr->loop->quit();
    }
}

void QMultiSignalWaiter::onSignalReceived(int index)
{
    if (index < 0 || index >= static_cast<int>(m_entries.size())) {
        // Индекс невалидный - возможно, обработчик от удаленного сигнала
        qWarning() << "QMultiSignalWaiter: invalid signal index" << index;
        return;
    }

    m_entries[index].triggered = true;

    if (m_waiting && !m_completed) {
        m_capturedIndex = index;
        m_completed = true;
        d_ptr->stopTimer(this);

        if (d_ptr->loop) {
            d_ptr->loop->quit();
        }
    }
}

void QMultiSignalWaiter::onSenderDestroyed(int index)
{
    if (index < 0 || index >= static_cast<int>(m_entries.size())) {
        qWarning() << "QMultiSignalWaiter: invalid signal index" << index;
        return;
    }

    m_entries[index].sender.clear();

    if (m_waiting && !m_completed) {
        m_completed = true;
        d_ptr->stopTimer(this);

        if (d_ptr->loop) {
            d_ptr->loop->quit();
        }
    }
}

bool QMultiSignalWaiter::captureTriggered()
{
    for (int i = 0; i < static_cast<int>(m_entries.size()); ++i) {
        if (m_entries[i].triggered) {
            m_capturedIndex = i;
            m_completed = true;
            return true;
        }
    }

    return false;
}

void QMultiSignalWaiter::clearTriggered()
{
    for (auto &entry : m_entries) {
        entry.triggered = false;
    }
}

void QMultiSignalWaiter::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == d_ptr->timerId) {
        m_completed = true;
        d_ptr->stopTimer(this);

        if (d_ptr->loop) {
            d_ptr->loop->quit();
        }
    }
}
