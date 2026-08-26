#include <QCoreApplication>
#include <QTimerEvent>
#include <QThread>

#include "qmultisignalwaiter.h"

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
    int index = static_cast<int>(m_entries.size());

    auto handler = std::make_shared<SignalHandler>(this, index);
    handler->setParentWaiter(this);

    auto conn = QObject::connect(sender, signal, handler.get(), SLOT(onSignal()));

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

void QMultiSignalWaiter::remove(int index)
{
    if (index < 0 || index >= static_cast<int>(m_entries.size()))
    {
        return;
    }

    QObject::disconnect(m_entries[index].connection);

    m_entries.erase(m_entries.begin() + index);

    // Пересоздаем обработчики для всех оставшихся записей
    // Это необходимо, так как индексы изменились
    for (int i = 0; i < static_cast<int>(m_entries.size()); ++i)
    {
        auto &entry = m_entries[i];

        // Создаем новый обработчик с правильным индексом
        auto newHandler = std::make_shared<SignalHandler>(this, i);
        newHandler->setParentWaiter(this);

        // Переподключаем сигнал
        // Нам нужно переподключить, так как старый handler имеет неправильный индекс
        // Для этого используем сохраненный sender и имя сигнала

        // К сожалению, мы не сохранили сигнатуру для строкового синтаксиса
        // Поэтому просто обновляем индекс в существующем handler через setIndex
        // и переподключаем сигнал с новым handler'ом

        // Более простой подход: обновляем индекс в существующем handler
        if (entry.handler)
        {
            entry.handler->setIndex(i);
        }

        // Обновляем индекс в структуре
        entry.index = i;
    }
}

void QMultiSignalWaiter::clear()
{
    for (auto &entry : m_entries)
    {
        QObject::disconnect(entry.connection);
    }

    m_entries.clear();
    m_capturedIndex = -1;
    resetState();
}

int QMultiSignalWaiter::wait(int msec, QEventLoop::ProcessEventsFlags flags)
{
    if (m_waiting)
    {
        qWarning() << "QMultiSignalWaiter::wait() called reentrantly";
        return -1;
    }

    if (m_entries.empty())
    {
        qWarning() << "QMultiSignalWaiter: no signals registered";
        return -1;
    }

    resetState();
    m_capturedIndex = -1;
    m_flags = flags;
    d_ptr->timeoutMs = msec;
    d_ptr->startTime = std::chrono::steady_clock::now();
    d_ptr->elapsed = std::chrono::milliseconds{0};

    // Проверяем, не были ли уже получены сигналы
    for (int i = 0; i < static_cast<int>(m_entries.size()); ++i)
    {
        if (m_entries[i].triggered.loadRelaxed() != 0)
        {
            m_capturedIndex = i;
            m_completed = true;
            return i;
        }
    }

    if (msec > 0)
    {
        d_ptr->timerId = startTimer(msec);

        if (!d_ptr->timerId)
        {
            qWarning() << "QMultiSignalWaiter: failed to start timer";
            return -1;
        }
    }

    flags |= QEventLoop::WaitForMoreEvents;

    m_waiting = true;

    while (!isCompleted())
    {
        processEvents(flags);
    }

    d_ptr->updateElapsedTime();
    d_ptr->stopTimer(this);
    m_waiting = false;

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
    if (m_capturedIndex >= 0 && m_capturedIndex < static_cast<int>(m_entries.size()))
    {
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
    if (!m_waiting)
    {
        return;
    }

    m_completed = true;
    d_ptr->stopTimer(this);
}

void QMultiSignalWaiter::onSignalReceived(int index)
{
    // Проверяем, что индекс валидный
    if (index >= 0 && index < static_cast<int>(m_entries.size()))
    {
        // Устанавливаем флаг
        m_entries[index].triggered.storeRelaxed(1);

        // Если мы ждем, завершаем ожидание
        if (m_waiting && !m_completed)
        {
            m_capturedIndex = index;
            m_completed = true;
            d_ptr->stopTimer(this);
        }
    }
    else
    {
        // Индекс невалидный - возможно, обработчик от удаленного сигнала
        qWarning() << "QMultiSignalWaiter: invalid signal index" << index;
    }
}

void QMultiSignalWaiter::resetState()
{
    m_completed = false;
    m_capturedIndex = -1;
}

bool QMultiSignalWaiter::isCompleted() const noexcept
{
    return m_completed;
}

void QMultiSignalWaiter::processEvents(QEventLoop::ProcessEventsFlags flags)
{
    QCoreApplication::processEvents(flags);

    // Проверяем, не сработал ли какой-то сигнал
    for (int i = 0; i < static_cast<int>(m_entries.size()); ++i)
    {
        if (m_entries[i].triggered.loadRelaxed() != 0)
        {
            m_capturedIndex = i;
            m_completed = true;
            d_ptr->stopTimer(this);
            break;
        }

        if (m_entries[i].sender.isNull())
        {
            m_completed = true;
            break;
        }
    }

    if (!isCompleted())
    {
        QThread::msleep(1);
    }
}

void QMultiSignalWaiter::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == d_ptr->timerId)
    {
        m_completed = true;
        d_ptr->stopTimer(this);
    }
}
