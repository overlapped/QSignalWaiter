#include <QCoreApplication>
#include <QDebug>
#include <QTimer>

#include <qsignalcoroutine.h>

#include <stdexcept>

using namespace QSignalWaiterCoro;

/**
 * @brief Асинхронный поставщик данных.
 */
class DataProvider : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Выполняет запрос и испускает результат через 100 мс.
     * @param query Текст запроса.
     */
    void request(const QString &query)
    {
        qDebug() << "DataProvider: запрос" << query;

        if (m_unresponsive) {
            qDebug() << "DataProvider: сервис не отвечает";
            return;
        }

        QTimer::singleShot(100, this, [this, query] { emit ready(query.toUpper()); });
    }

    /// @brief Имитирует зависший сервис, который не отвечает на запросы.
    /// @param unresponsive true — запросы игнорируются.
    void setUnresponsive(bool unresponsive) { m_unresponsive = unresponsive; }

signals:
    /// @brief Результат готов.
    /// @param data Данные ответа.
    void ready(const QString &data);

private:
    bool m_unresponsive = false;
};

/**
 * @brief Ожидает готовый результат запроса.
 * @param provider Поставщик данных.
 * @param query Текст запроса.
 * @return Данные ответа или пустая строка при таймауте.
 */
Task<QString> fetch(DataProvider *provider, const QString &query, int msec = 1000)
{
    auto ready = waitSignal(provider, &DataProvider::ready, msec);

    // Подписка уже активна: запрос можно запускать после создания авайтера.
    provider->request(query);

    const auto result = co_await ready;

    if (!result) {
        qWarning() << "fetch:" << query << "- таймаут";
        co_return QString();
    }

    co_return std::get<0>(result.arguments());
}

/**
 * @brief Проверяет ответ и бросает исключение, если он пустой.
 * @param provider Поставщик данных.
 * @param query Текст запроса.
 * @return Данные ответа.
 * @throws std::runtime_error Если ответ пустой или не получен.
 */
Task<QString> checkedFetch(DataProvider *provider, const QString &query)
{
    const QString data = co_await fetch(provider, query, 300);

    if (data.isEmpty()) {
        throw std::runtime_error("пустой ответ");
    }

    co_return data;
}

/**
 * @brief Пример 2: таймаут, если запрос никто не запускал.
 */
Task<void> timeoutExample(DataProvider *provider)
{
    const auto result = co_await waitSignal(provider, &DataProvider::ready, 300);

    if (!result) {
        qDebug() << "Ожидание завершилось по таймауту за" << result.elapsed().count() << "мс";
    }
}

/**
 * @brief Пример 3: цепочка задач, значение передаётся через co_await.
 */
Task<void> pipelineExample(DataProvider *provider)
{
    const QString first = co_await fetch(provider, QStringLiteral("first"));
    qDebug() << "Шаг 1:" << first;

    const QString second = co_await fetch(provider, first);
    qDebug() << "Шаг 2:" << second;
}

/**
 * @brief Пример 4: исключение из дочерней задачи ловится в родительской.
 */
Task<void> errorExample(DataProvider *provider)
{
    provider->setUnresponsive(true);

    try {
        const QString data = co_await checkedFetch(provider, QStringLiteral("broken"));
        qDebug() << "Результат:" << data;
    } catch (const std::exception &error) {
        qDebug() << "Поймано исключение:" << error.what();
    }

    provider->setUnresponsive(false);
}

/**
 * @brief Последовательно выполняет все примеры.
 */
Task<void> runAll()
{
    DataProvider provider;

    qDebug() << "=== Пример 1: ожидание сигнала с параметром ===";
    const QString result = co_await fetch(&provider, QStringLiteral("hello world"));
    qDebug() << "Результат:" << result;

    qDebug() << "\n=== Пример 2: таймаут ===";
    co_await timeoutExample(&provider);

    qDebug() << "\n=== Пример 3: цепочка задач ===";
    co_await pipelineExample(&provider);

    qDebug() << "\n=== Пример 4: исключение в задаче ===";
    co_await errorExample(&provider);

    qDebug() << "\nГотово!";
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    start(runAll(), [] { QCoreApplication::quit(); });

    return app.exec();
}

#include "coroutine_example.moc"
