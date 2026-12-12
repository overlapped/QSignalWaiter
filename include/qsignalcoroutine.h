#ifndef QSIGNALCOROUTINE_H
#define QSIGNALCOROUTINE_H

// Проверка до включения <coroutine>: иначе C++17-сборка падает с невнятной
// ошибкой внутри системного заголовка.
#if !defined(__cpp_impl_coroutine)
#error "qsignalcoroutine.h требует C++20 с поддержкой корутин (CMAKE_CXX_STANDARD 20)"
#endif

#include "qsignalwaiter.h"
#include "qsignalwaiter_global.h"

#include <QMetaObject>
#include <QObject>
#include <QTimerEvent>

#include <chrono>
#include <coroutine>
#include <exception>
#include <functional>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace QSignalWaiterCoro
{

// Имена await_ready/await_suspend/await_resume и членов обещания
// (initial_suspend, final_suspend, return_void, unhandled_exception,
// get_return_object) зафиксированы стандартом C++20 и не могут быть
// переименованы под стиль проекта.
// NOLINTBEGIN(readability-identifier-naming)

template<typename T = void> class Task;

namespace detail
{

/// @brief Список сырых типов параметров сигнала.
template<typename... Args> struct ArgumentList
{
};

/// @brief Извлекает типы из указателя на функцию-член (сигнал).
template<typename Signal> struct SignalTraits;

template<typename R, typename Sender, typename... Args> struct SignalTraits<R (Sender::*)(Args...)>
{
    using SenderType = Sender;
    using RawArguments = ArgumentList<Args...>;
};

template<typename R, typename Sender, typename... Args>
struct SignalTraits<R (Sender::*)(Args...) const> : SignalTraits<R (Sender::*)(Args...)>
{
};

template<typename R, typename Sender, typename... Args>
struct SignalTraits<R (Sender::*)(Args...) noexcept> : SignalTraits<R (Sender::*)(Args...)>
{
};

template<typename R, typename Sender, typename... Args>
struct SignalTraits<R (Sender::*)(Args...) const noexcept> : SignalTraits<R (Sender::*)(Args...)>
{
};

/**
 * @brief Общая часть обещания задачи.
 *
 * Задача ленивая (initial_suspend = suspend_always): тело начинает выполняться
 * только при первом resume(). Завершение передаёт управление продолжению
 * симметрично (symmetric transfer), без роста стека.
 */
class TaskPromiseBase
{
public:
    static std::suspend_always initial_suspend() noexcept { return {}; }

    struct FinalAwaiter
    {
        [[nodiscard]] static bool await_ready() noexcept { return false; }

        template<typename Promise>
        std::coroutine_handle<> await_suspend(std::coroutine_handle<Promise> handle) noexcept
        {
            TaskPromiseBase &promise = handle.promise();

            if (promise.m_continuation) {
                return promise.m_continuation;
            }

            if (promise.m_error) {
                qCritical()
                    << "QSignalWaiterCoro: необработанное исключение в отсоединённой задаче";
            }

            if (promise.m_onFinished) {
                // Копия на стеке: колбэк не должен пережить уничтожение кадра.
                auto onFinished = std::move(promise.m_onFinished);
                promise.m_onFinished = nullptr;
                onFinished();
            }

            if (promise.m_detached) {
                handle.destroy();
            }

            return std::noop_coroutine();
        }

        void await_resume() const noexcept {}
    };

    static FinalAwaiter final_suspend() noexcept { return {}; }

    void unhandled_exception() noexcept { m_error = std::current_exception(); }

    void setContinuation(std::coroutine_handle<> continuation) noexcept
    {
        m_continuation = continuation;
    }

    [[nodiscard]] std::coroutine_handle<> continuation() const noexcept { return m_continuation; }

    [[nodiscard]] std::exception_ptr error() const noexcept { return m_error; }

    /// @brief Помечает кадр как самоуничтожающийся при завершении.
    void detachFromOwner() noexcept { m_detached = true; }

    /// @brief Задаёт колбэк, вызываемый при завершении отсоединённой задачи.
    void setOnFinished(std::function<void()> onFinished) { m_onFinished = std::move(onFinished); }

private:
    std::coroutine_handle<> m_continuation;
    std::exception_ptr m_error;
    bool m_detached = false;
    std::function<void()> m_onFinished;
};

/// @brief Обещание задачи со значением.
template<typename T> struct TaskPromise : TaskPromiseBase
{
    Task<T> get_return_object() noexcept;

    void return_value(T value) { m_value.emplace(std::move(value)); }

    T takeResult()
    {
        if (error()) {
            std::rethrow_exception(error());
        }

        if (!m_value) {
            throw std::logic_error("QSignalWaiterCoro: задача не вернула значение");
        }

        return std::move(*m_value);
    }

    std::optional<T> m_value;
};

/// @brief Обещание задачи без значения.
template<> struct TaskPromise<void> : TaskPromiseBase
{
    Task<void> get_return_object() noexcept;

    void return_void() noexcept {}

    void takeResult()
    {
        if (error()) {
            std::rethrow_exception(error());
        }
    }
};

template<typename T> class TaskAwaiter;

} // namespace detail

/**
 * @brief Ленивая корутинная задача.
 *
 * Значение возвращается через co_return. Задача владеет своим кадром и
 * уничтожает его при разрушении, если кадр не был отсоединён через detach().
 *
 * @note Задачу ожидают через co_await внутри другой корутины или запускают
 *       через start(). Копирование запрещено.
 */
template<typename T> class [[nodiscard]] Task
{
public:
    using promise_type = detail::TaskPromise<T>;
    using Handle = std::coroutine_handle<promise_type>;

    Task() noexcept = default;

    explicit Task(Handle handle) noexcept
        : m_handle(handle)
    {
    }

    Task(Task &&other) noexcept
        : m_handle(std::exchange(other.m_handle, {}))
    {
    }

    Task &operator=(Task &&other) noexcept
    {
        if (this != &other) {
            reset();
            m_handle = std::exchange(other.m_handle, {});
        }

        return *this;
    }

    Task(const Task &) = delete;
    Task &operator=(const Task &) = delete;

    ~Task() { reset(); }

    [[nodiscard]] bool isValid() const noexcept { return static_cast<bool>(m_handle); }

    /// @brief Возвращает кадр, снимая с задачи владение им.
    Handle release() noexcept { return std::exchange(m_handle, {}); }

    /// @brief Отсоединяет кадр: он будет уничтожен сам при завершении корутины.
    Handle detach() noexcept
    {
        if (m_handle) {
            m_handle.promise().detachFromOwner();
        }

        return release();
    }

    /// @brief Ожидание задачи; владение кадром переходит авайтеру.
    detail::TaskAwaiter<T> operator co_await() &&;

    detail::TaskAwaiter<T> operator co_await() & = delete;

private:
    void reset() noexcept
    {
        if (m_handle) {
            m_handle.destroy();
            m_handle = {};
        }
    }

    Handle m_handle{};
};

namespace detail
{

/**
 * @brief Авайтер задачи: запускает дочернюю корутину и забирает результат.
 *
 * Владение кадром дочерней задачи переходит сюда, поэтому кадр жив на момент
 * await_resume() и уничтожается только в деструкторе авайтера.
 */
template<typename T> class TaskAwaiter
{
public:
    explicit TaskAwaiter(Task<T> task) noexcept
        : m_handle(task.release())
    {
    }

    TaskAwaiter(TaskAwaiter &&other) noexcept
        : m_handle(std::exchange(other.m_handle, {}))
    {
    }

    TaskAwaiter &operator=(TaskAwaiter &&other) = delete;
    TaskAwaiter(const TaskAwaiter &) = delete;
    TaskAwaiter &operator=(const TaskAwaiter &) = delete;

    ~TaskAwaiter()
    {
        if (m_handle) {
            m_handle.destroy();
        }
    }

    [[nodiscard]] bool await_ready() const noexcept { return !m_handle; }

    std::coroutine_handle<> await_suspend(std::coroutine_handle<> awaiting) noexcept
    {
        m_handle.promise().setContinuation(awaiting);
        return m_handle;
    }

    T await_resume() { return m_handle.promise().takeResult(); }

private:
    std::coroutine_handle<typename Task<T>::promise_type> m_handle{};
};

template<typename T> Task<T> TaskPromise<T>::get_return_object() noexcept
{
    return Task<T>{std::coroutine_handle<TaskPromise>::from_promise(*this)};
}

inline Task<void> TaskPromise<void>::get_return_object() noexcept
{
    return Task<void>{std::coroutine_handle<TaskPromise>::from_promise(*this)};
}

} // namespace detail

template<typename T> detail::TaskAwaiter<T> Task<T>::operator co_await() &&
{
    return detail::TaskAwaiter<T>{std::move(*this)};
}

/**
 * @brief Запускает отсоединённую задачу в текущем потоке.
 *
 * Тело задачи выполняется до первого co_await, дальнейшие шаги выполняются из
 * цикла обработки событий. Кадр уничтожается автоматически при завершении;
 * необработанное исключение выводится через qCritical().
 */
inline void start(Task<void> task)
{
    auto handle = task.detach();

    if (handle) {
        handle.resume();
    }
}

/**
 * @brief Запускает отсоединённую задачу и вызывает колбэк после завершения.
 *
 * Колбэк вызывается в потоке корутины после последнего co_return; если задача
 * завершилась синхронно, колбэк будет вызван внутри start().
 */
template<typename Functor> void start(Task<void> task, Functor &&onFinished)
{
    auto handle = task.detach();

    if (!handle) {
        return;
    }

    handle.promise().setOnFinished(std::forward<Functor>(onFinished));
    handle.resume();
}

/// @brief Результат ожидания одного сигнала.
template<typename... Args> class SignalResult
{
public:
    /// @brief Параметры сигнала с удалёнными ссылками и cv-квалификаторами.
    using Arguments = std::tuple<std::decay_t<Args>...>;

    SignalResult() = default;

    /**
     * @param status Причина завершения ожидания.
     * @param elapsed Фактическое время ожидания.
     * @param arguments Параметры сигнала, если сигнал получен.
     */
    SignalResult(QSignalWaiter::WaitStatus status, std::chrono::milliseconds elapsed,
                 std::optional<Arguments> arguments)
        : m_status(status)
        , m_elapsed(elapsed)
        , m_arguments(std::move(arguments))
    {
    }

    /// @return true, если сигнал получен.
    [[nodiscard]] explicit operator bool() const noexcept
    {
        return m_status == QSignalWaiter::WaitStatus::Signal;
    }

    /// @return Причина завершения ожидания.
    [[nodiscard]] QSignalWaiter::WaitStatus status() const noexcept { return m_status; }

    /// @return Фактическое время ожидания.
    [[nodiscard]] std::chrono::milliseconds elapsed() const noexcept { return m_elapsed; }

    /// @return true, если параметры сигнала сохранены.
    [[nodiscard]] bool hasArguments() const noexcept { return m_arguments.has_value(); }

    /// @return Параметры сигнала; для пустого результата бросает std::logic_error.
    [[nodiscard]] const Arguments &arguments() const
    {
        if (!m_arguments) {
            throw std::logic_error("QSignalWaiterCoro: сигнал не был получен");
        }

        return *m_arguments;
    }

private:
    QSignalWaiter::WaitStatus m_status = QSignalWaiter::WaitStatus::NotStarted;
    std::chrono::milliseconds m_elapsed{0};
    std::optional<Arguments> m_arguments;
};

namespace detail
{

/// @brief Выводит тип результата из списка параметров сигнала.
template<typename List> struct SignalResultFor;

template<typename... Args> struct SignalResultFor<ArgumentList<Args...>>
{
    using Type = SignalResult<Args...>;
};

/**
 * @brief Общая часть авайтера одного сигнала: таймер, подписки, resume.
 *
 * Инварианты:
 * - объект живёт в потоке корутины (создаётся в co_await, то есть в том же потоке);
 * - после handle.resume() нельзя обращаться к полям: корутина могла уничтожить
 *   авайтер (и этот объект) в том же вызове.
 */
// QObject запрещает копирование; перемещение авайтеру не требуется.
// NOLINTNEXTLINE(cppcoreguidelines-special-member-functions)
class SignalAwaitableBase : public QObject
{
public:
    explicit SignalAwaitableBase(int msec)
        : m_start(std::chrono::steady_clock::now())
        , m_timerRequested(msec > 0)
    {
        if (msec > 0) {
            m_timerId = startTimer(msec);
        }
    }

    ~SignalAwaitableBase() override = default;

    SignalAwaitableBase(const SignalAwaitableBase &) = delete;
    SignalAwaitableBase &operator=(const SignalAwaitableBase &) = delete;

    [[nodiscard]] bool await_ready() const noexcept { return m_completed; }

    void await_suspend(std::coroutine_handle<> handle) noexcept { m_handle = handle; }

    [[nodiscard]] QSignalWaiter::WaitStatus status() const noexcept { return m_status; }

    [[nodiscard]] std::chrono::milliseconds elapsed() const noexcept { return m_elapsed; }

    [[nodiscard]] bool isCompleted() const noexcept { return m_completed; }

    /// @return true, если таймер не удалось запустить (нет цикла обработки событий).
    [[nodiscard]] bool timerFailed() const noexcept { return m_timerRequested && m_timerId == 0; }

protected:
    /// @brief Обрабатывает истечение таймаута; таймер одноразовый.
    void timerEvent(QTimerEvent *event) override
    {
        if (m_timerId == 0 || event->timerId() != m_timerId) {
            return;
        }

        killTimer(m_timerId);
        m_timerId = 0;
        complete(QSignalWaiter::WaitStatus::Timeout);
    }

    void addConnection(QMetaObject::Connection connection)
    {
        m_connections.push_back(std::move(connection));
    }

    /**
     * @brief Завершает ожидание и возобновляет корутину.
     *
     * Подписки и таймер снимаются до resume(): после возобновления объект может
     * быть уже уничтожен, поэтому обращаться к полям после handle.resume() нельзя.
     */
    void complete(QSignalWaiter::WaitStatus status)
    {
        if (m_completed) {
            return;
        }

        m_completed = true;
        m_status = status;
        m_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - m_start);

        const auto connections = std::exchange(m_connections, {});
        for (const auto &connection : connections) {
            QObject::disconnect(connection);
        }

        if (m_timerId) {
            killTimer(m_timerId);
            m_timerId = 0;
        }

        auto handle = std::exchange(m_handle, {});
        if (handle) {
            handle.resume();
        }
    }

private:
    std::vector<QMetaObject::Connection> m_connections;
    std::coroutine_handle<> m_handle;
    std::chrono::steady_clock::time_point m_start;
    std::chrono::milliseconds m_elapsed{0};
    QSignalWaiter::WaitStatus m_status = QSignalWaiter::WaitStatus::NotStarted;
    int m_timerId = 0;
    bool m_timerRequested = false;
    bool m_completed = false;
};

} // namespace detail

/**
 * @brief Авайтер одного сигнала с сохранением параметров.
 *
 * Подписка создаётся в конструкторе: сигнал, испущенный до co_await, не
 * теряется, а await_ready() сразу вернёт true.
 *
 * @tparam Sender Класс-отправитель, наследник QObject.
 * @tparam Signal Тип указателя на сигнал.
 */
template<typename Sender, typename Signal>
class SignalAwaitable : public detail::SignalAwaitableBase
{
public:
    using Traits = detail::SignalTraits<Signal>;
    using Result = typename detail::SignalResultFor<typename Traits::RawArguments>::Type;

    /**
     * @param sender Отправитель сигнала.
     * @param signal Указатель на сигнал, например &Worker::finished.
     * @param msec Таймаут в миллисекундах: -1 — без таймаута, 0 — не ждать.
     */
    SignalAwaitable(Sender *sender, Signal signal, int msec)
        : detail::SignalAwaitableBase(msec)
    {
        static_assert(std::is_member_function_pointer_v<Signal>,
                      "Signal должен быть указателем на функцию-член");
        static_assert(std::is_base_of_v<QObject, Sender>, "Sender должен быть наследником QObject");
        static_assert(std::is_convertible_v<Sender *, typename Traits::SenderType *>,
                      "Signal не принадлежит классу Sender");

        if (!sender) {
            complete(QSignalWaiter::WaitStatus::Invalid);
            return;
        }

        if (msec == 0) {
            complete(QSignalWaiter::WaitStatus::Timeout);
            return;
        }

        if (timerFailed()) {
            complete(QSignalWaiter::WaitStatus::Invalid);
            return;
        }

        attach(sender, signal, static_cast<typename Traits::RawArguments *>(nullptr));
        addConnection(QObject::connect(sender, &QObject::destroyed, this, [this] {
            complete(QSignalWaiter::WaitStatus::SenderDestroyed);
        }));
    }

    Result await_resume() { return Result{status(), elapsed(), std::move(m_arguments)}; }

private:
    template<typename... Args>
    void attach(Sender *sender, Signal signal,
                [[maybe_unused]] detail::ArgumentList<Args...> *arguments)
    {
        addConnection(
            QObject::connect(sender, signal, this, [this](Args... args) { onSignal(args...); }));
    }

    template<typename... Args> void onSignal(Args... args)
    {
        if (isCompleted()) {
            return;
        }

        m_arguments.emplace(std::forward<Args>(args)...);
        complete(QSignalWaiter::WaitStatus::Signal);
    }

    std::optional<typename Result::Arguments> m_arguments;
};

/**
 * @brief Создаёт авайтер одного сигнала.
 * @param sender Отправитель сигнала.
 * @param signal Указатель на сигнал.
 * @param msec Таймаут в миллисекундах: -1 — без таймаута, 0 — не ждать.
 */
template<typename Sender, typename Signal>
SignalAwaitable<Sender, Signal> waitSignal(Sender *sender, Signal signal, int msec = -1)
{
    return SignalAwaitable<Sender, Signal>(sender, signal, msec);
}

// NOLINTEND(readability-identifier-naming)

} // namespace QSignalWaiterCoro

#endif // QSIGNALCOROUTINE_H
