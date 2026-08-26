#ifndef QCOROUTINESIGNALWAITER_H
#define QCOROUTINESIGNALWAITER_H

#include "signalwaiter_global.h"
#include <coroutine>
#include <QObject>
#include <QEventLoop>
#include <QPointer>
#include <QMetaMethod>
#include <optional>
#include <variant>
#include <functional>
#include <chrono>

/**
 * @brief Асинхронное ожидание сигналов с использованием C++20 корутин
 * 
 * Позволяет использовать co_await для ожидания сигналов без блокировки
 * главного потока.
 * 
 * Пример использования:
 * @code
 * Task<void> myCoroutine() {
 *     auto result = co_await asyncWait(obj, &MyObject::finished);
 *     if (result) {
 *         qDebug() << "Сигнал получен!";
 *     }
 * }
 * @endcode
 */
namespace SignalWaiter {

// ============== Базовый Awaiter ==============

/**
 * @brief Базовый класс для всех ожидателей сигналов
 */
class SIGNALWAITER_EXPORT SignalAwaiterBase {
public:
    virtual ~SignalAwaiterBase() = default;
    
    /**
     * @brief Проверяет, готов ли результат (не приостанавливаем)
     */
    virtual bool await_ready() const = 0;
    
    /**
     * @brief Действие при приостановке
     */
    virtual void await_suspend(std::coroutine_handle<> handle) = 0;
    
    /**
     * @brief Возвращает результат
     */
    virtual bool await_resume() = 0;
    
    /**
     * @brief Отменяет ожидание
     */
    virtual void cancel() = 0;
    
    /**
     * @brief Проверяет, было ли ожидание отменено
     */
    virtual bool isCancelled() const = 0;
};

// ============== Ожидатель одного сигнала ==============

/**
 * @brief Awaiter для одного сигнала
 */
template<typename Sender, typename Signal>
class SignalAwaiter : public SignalAwaiterBase {
public:
    SignalAwaiter(Sender* sender, Signal signal, int timeoutMs = -1)
        : m_sender(sender)
        , m_timeoutMs(timeoutMs)
        , m_cancelled(false)
        , m_completed(false)
        , m_result(false)
    {
        static_assert(std::is_member_function_pointer_v<Signal>,
                      "Signal must be a member function pointer");
        
        // Сохраняем отправитель для безопасного доступа
        m_senderPtr = sender;
        
        // Подключаемся к сигналу
        m_connection = QObject::connect(
            sender, signal,
            [this]() {
                if (!m_completed) {
                    m_result = true;
                    m_completed = true;
                    resume();
                }
            }
        );
        
        // Следим за разрушением отправителя
        m_destroyedConnection = QObject::connect(
            sender, &QObject::destroyed,
            [this]() {
                if (!m_completed) {
                    m_completed = true;
                    m_result = false;
                    resume();
                }
            }
        );
        
        // Запускаем таймер если нужно
        if (m_timeoutMs > 0) {
            m_timer.start(m_timeoutMs, this);
        }
    }
    
    ~SignalAwaiter() {
        cancel();
        QObject::disconnect(m_connection);
        QObject::disconnect(m_destroyedConnection);
        m_timer.stop();
    }
    
    bool await_ready() const override {
        return false; // Всегда приостанавливаемся
    }
    
    void await_suspend(std::coroutine_handle<> handle) override {
        m_handle = handle;
    }
    
    bool await_resume() override {
        return m_result;
    }
    
    void cancel() override {
        if (!m_cancelled) {
            m_cancelled = true;
            m_completed = true;
            resume();
        }
    }
    
    bool isCancelled() const override {
        return m_cancelled;
    }
    
private:
    void resume() {
        if (m_handle && !m_handle.done()) {
            m_handle.resume();
        }
    }
    
    void timerEvent(QTimerEvent* event) override {
        if (!m_completed) {
            m_completed = true;
            m_result = false;
            resume();
        }
    }
    
private:
    QPointer<Sender> m_sender;
    QPointer<QObject> m_senderPtr;
    int m_timeoutMs;
    bool m_cancelled;
    bool m_completed;
    bool m_result;
    std::coroutine_handle<> m_handle;
    QMetaObject::Connection m_connection;
    QMetaObject::Connection m_destroyedConnection;
    QBasicTimer m_timer;
};

// ============== Ожидатель множественных сигналов ==============

/**
 * @brief Результат ожидания множественных сигналов
 */
struct MultiSignalResult {
    int index = -1;          // Индекс сработавшего сигнала
    QString name;            // Имя сигнала
    QPointer<QObject> sender; // Отправитель
    bool success = false;    // Успешно ли завершено
    
    explicit operator bool() const { return success && index >= 0; }
};

/**
 * @brief Awaiter для множественных сигналов
 */
template<typename... Signals>
class MultiSignalAwaiter : public SignalAwaiterBase {
public:
    template<typename... SendersAndSignals>
    MultiSignalAwaiter(int timeoutMs, SendersAndSignals&&... args)
        : m_timeoutMs(timeoutMs)
        , m_cancelled(false)
        , m_completed(false)
        , m_result{false}
    {
        static_assert(sizeof...(Signals) > 0, "At least one signal required");
        
        // Используем fold expression для добавления всех сигналов
        (addSignal(std::forward<SendersAndSignals>(args)), ...);
        
        // Запускаем таймер если нужно
        if (m_timeoutMs > 0) {
            m_timer.start(m_timeoutMs, this);
        }
    }
    
    ~MultiSignalAwaiter() {
        cancel();
        for (auto& conn : m_connections) {
            QObject::disconnect(conn);
        }
        m_timer.stop();
    }
    
    bool await_ready() const override {
        return false;
    }
    
    void await_suspend(std::coroutine_handle<> handle) override {
        m_handle = handle;
    }
    
    MultiSignalResult await_resume() override {
        return m_result;
    }
    
    void cancel() override {
        if (!m_cancelled) {
            m_cancelled = true;
            m_completed = true;
            resume();
        }
    }
    
    bool isCancelled() const override {
        return m_cancelled;
    }
    
private:
    template<typename Sender, typename Signal>
    void addSignal(Sender* sender, Signal signal, const QString& name = QString()) {
        int index = m_results.size();
        m_results.emplace_back();
        m_results.back().sender = sender;
        m_results.back().name = name;
        
        auto conn = QObject::connect(
            sender, signal,
            [this, index]() {
                if (!m_completed) {
                    m_result.index = index;
                    m_result.success = true;
                    m_result.sender = m_results[index].sender;
                    m_result.name = m_results[index].name;
                    m_completed = true;
                    resume();
                }
            }
        );
        m_connections.push_back(conn);
        
        // Следим за разрушением отправителя
        auto destroyedConn = QObject::connect(
            sender, &QObject::destroyed,
            [this, index]() {
                if (!m_completed) {
                    m_completed = true;
                    m_result.success = false;
                    m_result.index = index;
                    resume();
                }
            }
        );
        m_destroyedConnections.push_back(destroyedConn);
    }
    
    void resume() {
        if (m_handle && !m_handle.done()) {
            m_handle.resume();
        }
    }
    
    void timerEvent(QTimerEvent* event) override {
        if (!m_completed) {
            m_completed = true;
            m_result.success = false;
            resume();
        }
    }
    
private:
    int m_timeoutMs;
    bool m_cancelled;
    bool m_completed;
    MultiSignalResult m_result;
    std::coroutine_handle<> m_handle;
    std::vector<QMetaObject::Connection> m_connections;
    std::vector<QMetaObject::Connection> m_destroyedConnections;
    std::vector<MultiSignalResult> m_results;
    QBasicTimer m_timer;
};

// ============== Вспомогательные функции ==============

/**
 * @brief Создает ожидатель для одного сигнала
 */
template<typename Sender, typename Signal>
auto asyncWait(Sender* sender, Signal signal, int timeoutMs = -1) {
    return SignalAwaiter<Sender, Signal>(sender, signal, timeoutMs);
}

/**
 * @brief Создает ожидатель для множественных сигналов
 */
template<typename... Args>
auto asyncWaitAny(int timeoutMs, Args&&... args) {
    return MultiSignalAwaiter<Args...>(timeoutMs, std::forward<Args>(args)...);
}

/**
 * @brief Вспомогательная функция для ожидания с таймаутом
 */
template<typename Sender, typename Signal>
auto asyncWaitWithTimeout(Sender* sender, Signal signal, 
                          std::chrono::milliseconds timeout) {
    return SignalAwaiter<Sender, Signal>(
        sender, signal, 
        static_cast<int>(timeout.count())
    );
}

// ============== Тип Task для корутин ==============

/**
 * @brief Простой Task для корутин (возвращающий значение)
 */
template<typename T = void>
class Task {
public:
    struct promise_type {
        T value;
        std::exception_ptr exception;
        
        Task get_return_object() {
            return Task{
                std::coroutine_handle<promise_type>::from_promise(*this)
            };
        }
        
        std::suspend_never initial_suspend() { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        
        void return_value(T val) { value = std::move(val); }
        void unhandled_exception() { exception = std::current_exception(); }
        
        // Для void
        void return_void() {}
    };
    
    std::coroutine_handle<promise_type> handle;
    
    Task(std::coroutine_handle<promise_type> h) : handle(h) {}
    ~Task() { if (handle) handle.destroy(); }
    
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    Task(Task&& other) noexcept : handle(other.handle) {
        other.handle = nullptr;
    }
    Task& operator=(Task&& other) noexcept {
        if (this != &other) {
            if (handle) handle.destroy();
            handle = other.handle;
            other.handle = nullptr;
        }
        return *this;
    }
    
    T get() {
        if (!handle.done()) {
            handle.resume();
        }
        if (handle.promise().exception) {
            std::rethrow_exception(handle.promise().exception);
        }
        return std::move(handle.promise().value);
    }
};

// Специализация для void
template<>
class Task<void> {
public:
    struct promise_type {
        std::exception_ptr exception;
        
        Task get_return_object() {
            return Task{
                std::coroutine_handle<promise_type>::from_promise(*this)
            };
        }
        
        std::suspend_never initial_suspend() { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { exception = std::current_exception(); }
    };
    
    std::coroutine_handle<promise_type> handle;
    
    Task(std::coroutine_handle<promise_type> h) : handle(h) {}
    ~Task() { if (handle) handle.destroy(); }
    
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    Task(Task&& other) noexcept : handle(other.handle) {
        other.handle = nullptr;
    }
    Task& operator=(Task&& other) noexcept {
        if (this != &other) {
            if (handle) handle.destroy();
            handle = other.handle;
            other.handle = nullptr;
        }
        return *this;
    }
    
    void get() {
        if (!handle.done()) {
            handle.resume();
        }
        if (handle.promise().exception) {
            std::rethrow_exception(handle.promise().exception);
        }
    }
};

} // namespace SignalWaiter

#endif // QCOROUTINESIGNALWAITER_H