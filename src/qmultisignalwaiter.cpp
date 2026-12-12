#include <QCoreApplication>
#include <QPointer>
#include <QThread>
#include <QTimerEvent>

#include "qmultisignalwaiter.h"

/// @cond INTERNAL
/**
 * @brief Внутренний обработчик одного подключенного сигнала.
 *
 * Хранит текущий индекс записи и пересылает уведомления в QMultiSignalWaiter.
 * Индекс обновляется при удалении записей, поэтому обработчик всегда
 * сообщает актуальную позицию.
 */
class MultiSignalHandler : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Создает обработчик для записи с указанным индексом.
     * @param index Индекс записи в QMultiSignalWaiter::Private::m_entries.
     */
    explicit MultiSignalHandler(int index)
        : QObject(nullptr)
        , m_index(index)
    {
    }

    /**
     * @brief Обновляет индекс записи после удаления предыдущих элементов.
     * @param index Новый индекс записи.
     */
    void setIndex(int index) { m_index = index; }

signals:
    /// @brief Испускается при получении подключенного сигнала.
    /// @param index Индекс сработавшей записи.
    void triggered(int index); // NOLINT(readability-inconsistent-declaration-parameter-name)

    /// @brief Испускается при уничтожении отправителя.
    /// @param index Индекс записи уничтоженного отправителя.
    void senderDestroyed(int index); // NOLINT(readability-inconsistent-declaration-parameter-name)

public Q_SLOTS:
    /// @brief Пересылает уведомление о полученном сигнале.
    void onSignal() { emit triggered(m_index); }

    /// @brief Пересылает уведомление об уничтожении отправителя.
    void onSenderDestroyed() { emit senderDestroyed(m_index); }

private:
    int m_index = -1;
};

/**
 * @brief Внутреннее состояние QMultiSignalWaiter (pimpl).
 */
struct QMultiSignalWaiter::Private
{
    /**
     * @brief Запись об одном подключенном сигнале.
     */
    struct Entry
    {
        std::unique_ptr<MultiSignalHandler> m_handler;
        QMetaObject::Connection m_connection;
        QString m_name;
        QPointer<const QObject> m_sender;
        bool m_triggered = false;
    };

    std::vector<Entry> m_entries;
    WaitStatus m_status = WaitStatus::NotStarted;
    int m_capturedIndex = -1;
    bool m_waiting = false;
    bool m_completed = false;

    int m_timerId = 0;
    QEventLoop *m_loop = nullptr;

    std::chrono::steady_clock::time_point m_startTime;
    mutable std::chrono::milliseconds m_elapsed{0};

    void stopTimer(QObject *q)
    {
        if (m_timerId && q) {
            q->killTimer(m_timerId);
            m_timerId = 0;
        }
    }

    void updateElapsedTime() const
    {
        m_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - m_startTime);
    }

    bool captureTriggered()
    {
        for (int i = 0; i < static_cast<int>(m_entries.size()); ++i) {
            if (m_entries[i].m_triggered) {
                m_capturedIndex = i;
                m_completed = true;
                return true;
            }
        }

        return false;
    }

    void clearTriggered()
    {
        for (auto &entry : m_entries) {
            entry.m_triggered = false;
        }
    }
};
/// @endcond

QMultiSignalWaiter::QMultiSignalWaiter(QObject *parent)
    : QObject(parent)
    , m_dPtr(std::make_unique<Private>())
{
}

QMultiSignalWaiter::~QMultiSignalWaiter() { clear(); }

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

    const int index = static_cast<int>(m_dPtr->m_entries.size());
    auto handler = std::make_unique<MultiSignalHandler>(index);

    const QMetaObject *handlerMeta = handler->metaObject();
    const QMetaMethod handlerSlot = handlerMeta->method(handlerMeta->indexOfSlot("onSignal()"));

    const auto connection = QObject::connect(sender, signal, handler.get(), handlerSlot);
    if (!connection) {
        qWarning() << "QMultiSignalWaiter: failed to connect to signal" << name;
        return -1;
    }

    QObject::connect(sender, &QObject::destroyed, handler.get(),
                     &MultiSignalHandler::onSenderDestroyed);
    QObject::connect(handler.get(), &MultiSignalHandler::triggered, this,
                     &QMultiSignalWaiter::onSignalReceived);
    QObject::connect(handler.get(), &MultiSignalHandler::senderDestroyed, this,
                     &QMultiSignalWaiter::onSenderDestroyed);

    Private::Entry entry;
    entry.m_handler = std::move(handler);
    entry.m_connection = connection;
    entry.m_name = name;
    entry.m_sender = sender;
    entry.m_triggered = false;

    m_dPtr->m_entries.push_back(std::move(entry));
    return index;
}

void QMultiSignalWaiter::remove(int index)
{
    if (index < 0 || index >= static_cast<int>(m_dPtr->m_entries.size())) {
        return;
    }

    QObject::disconnect(m_dPtr->m_entries[index].m_connection);
    m_dPtr->m_entries.erase(m_dPtr->m_entries.begin() + index);

    // После удаления индексы оставшихся записей меняются — обновляем
    // обработчики, чтобы уведомления приходили с актуальной позицией.
    for (int i = 0; i < static_cast<int>(m_dPtr->m_entries.size()); ++i) {
        if (m_dPtr->m_entries[i].m_handler) {
            m_dPtr->m_entries[i].m_handler->setIndex(i);
        }
    }
}

void QMultiSignalWaiter::clear()
{
    for (auto &entry : m_dPtr->m_entries) {
        QObject::disconnect(entry.m_connection);
    }

    m_dPtr->m_entries.clear();
    m_dPtr->m_capturedIndex = -1;
    m_dPtr->m_completed = false;
}

int QMultiSignalWaiter::wait(int msec, QEventLoop::ProcessEventsFlags flags)
{
    if (m_dPtr->m_waiting) {
        qWarning() << "QMultiSignalWaiter::wait() called reentrantly";
        return -1;
    }

    if (!QCoreApplication::instance()) {
        qWarning() << "QMultiSignalWaiter::wait(): QCoreApplication is required";
        m_dPtr->m_status = WaitStatus::Invalid;
        return -1;
    }

    if (QThread::currentThread() != thread()) {
        qWarning() << "QMultiSignalWaiter::wait() must be called from the object's thread";
        m_dPtr->m_status = WaitStatus::Invalid;
        return -1;
    }

    if (m_dPtr->m_entries.empty()) {
        qWarning() << "QMultiSignalWaiter: no signals registered";
        m_dPtr->m_status = WaitStatus::NoSignals;
        return -1;
    }

    m_dPtr->m_capturedIndex = -1;
    m_dPtr->m_completed = false;
    m_dPtr->m_startTime = std::chrono::steady_clock::now();
    m_dPtr->m_elapsed = std::chrono::milliseconds{0};

    // Некоторые отправители могли быть уничтожены до начала ожидания.
    for (const auto &entry : m_dPtr->m_entries) {
        if (entry.m_sender.isNull()) {
            qWarning() << "QMultiSignalWaiter: sender already destroyed";
            m_dPtr->m_status = WaitStatus::SenderDestroyed;
            return -1;
        }
    }

    m_dPtr->m_status = WaitStatus::Waiting;

    // Сигнал мог прийти до вызова wait() — забираем его без блокировки.
    if (m_dPtr->captureTriggered()) {
        m_dPtr->m_status = WaitStatus::Signal;
        m_dPtr->updateElapsedTime();
        m_dPtr->clearTriggered();
        return m_dPtr->m_capturedIndex;
    }

    if (msec == 0) {
        // Проверка без ожидания: обрабатываем уже накопившиеся события.
        QCoreApplication::processEvents(flags);
        m_dPtr->m_status = m_dPtr->captureTriggered() ? WaitStatus::Signal : WaitStatus::Timeout;
        m_dPtr->updateElapsedTime();
        m_dPtr->clearTriggered();
        return m_dPtr->m_capturedIndex;
    }

    if (msec > 0) {
        m_dPtr->m_timerId = startTimer(msec);

        if (!m_dPtr->m_timerId) {
            qWarning() << "QMultiSignalWaiter: failed to start timer";
            m_dPtr->m_status = WaitStatus::Invalid;
            return -1;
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
    m_dPtr->stopTimer(this);
    m_dPtr->m_loop = nullptr;
    m_dPtr->m_waiting = false;
    m_dPtr->clearTriggered();

    return m_dPtr->m_capturedIndex;
}

QMultiSignalWaiter::WaitStatus QMultiSignalWaiter::waitStatus() const noexcept
{
    return m_dPtr->m_status;
}

bool QMultiSignalWaiter::hasCapturedSignal() const noexcept { return m_dPtr->m_capturedIndex >= 0; }

int QMultiSignalWaiter::capturedIndex() const noexcept { return m_dPtr->m_capturedIndex; }

QString QMultiSignalWaiter::capturedName() const noexcept
{
    if (m_dPtr->m_capturedIndex >= 0 &&
        m_dPtr->m_capturedIndex < static_cast<int>(m_dPtr->m_entries.size())) {
        return m_dPtr->m_entries[m_dPtr->m_capturedIndex].m_name;
    }

    return {};
}

int QMultiSignalWaiter::count() const noexcept
{
    return static_cast<int>(m_dPtr->m_entries.size());
}

bool QMultiSignalWaiter::isWaiting() const noexcept { return m_dPtr->m_waiting; }

void QMultiSignalWaiter::cancelWait()
{
    if (!m_dPtr->m_waiting) {
        return;
    }

    m_dPtr->m_completed = true;
    m_dPtr->m_status = WaitStatus::Canceled;
    m_dPtr->updateElapsedTime();
    m_dPtr->stopTimer(this);

    if (m_dPtr->m_loop) {
        m_dPtr->m_loop->quit();
    }
}

void QMultiSignalWaiter::onSignalReceived(int index)
{
    if (index < 0 || index >= static_cast<int>(m_dPtr->m_entries.size())) {
        // Индекс невалидный - возможно, обработчик от удаленного сигнала
        qWarning() << "QMultiSignalWaiter: invalid signal index" << index;
        return;
    }

    m_dPtr->m_entries[index].m_triggered = true;

    if (m_dPtr->m_waiting && !m_dPtr->m_completed) {
        m_dPtr->m_capturedIndex = index;
        m_dPtr->m_completed = true;
        m_dPtr->m_status = WaitStatus::Signal;
        m_dPtr->updateElapsedTime();
        m_dPtr->stopTimer(this);

        if (m_dPtr->m_loop) {
            m_dPtr->m_loop->quit();
        }
    }
}

void QMultiSignalWaiter::onSenderDestroyed(int index)
{
    if (index < 0 || index >= static_cast<int>(m_dPtr->m_entries.size())) {
        qWarning() << "QMultiSignalWaiter: invalid signal index" << index;
        return;
    }

    m_dPtr->m_entries[index].m_sender.clear();

    if (m_dPtr->m_waiting && !m_dPtr->m_completed) {
        m_dPtr->m_completed = true;
        m_dPtr->m_status = WaitStatus::SenderDestroyed;
        m_dPtr->updateElapsedTime();
        m_dPtr->stopTimer(this);

        if (m_dPtr->m_loop) {
            m_dPtr->m_loop->quit();
        }
    }
}

void QMultiSignalWaiter::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_dPtr->m_timerId || !m_dPtr->m_waiting) {
        return;
    }

    m_dPtr->m_completed = true;
    m_dPtr->m_status = WaitStatus::Timeout;
    m_dPtr->updateElapsedTime();
    m_dPtr->stopTimer(this);

    if (m_dPtr->m_loop) {
        m_dPtr->m_loop->quit();
    }
}

#include "qmultisignalwaiter.moc"
