# QSignalWaiter

[![QSignalWaiter 1.0.0](https://github.com/overlapped/QSignalWaiter/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/overlapped/QSignalWaiter/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](https://opensource.org/licenses/MIT)
[![Qt6](https://img.shields.io/badge/Qt-6.0+-green.svg)](https://www.qt.io)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://en.cppreference.com/w/cpp/17)

Библиотека для синхронного ожидания сигналов Qt 6 с поддержкой C++17.
Ожидание реализовано через вложенный `QEventLoop`, поэтому не блокирует
обработку остальных событий приложения.

## Возможности

- Ожидание одного сигнала (`QSignalWaiter`) или любого из группы (`QMultiSignalWaiter`).
- Подключение по указателю на член-функцию и по строковой сигнатуре (`SIGNAL`-стиль).
- Таймауты и неблокирующая проверка `wait(0)`.
- Причина завершения ожидания: `waitStatus()` (`Signal`, `Timeout`, `Canceled`, `SenderDestroyed`, ...).
- Защита от уничтожения отправителя во время ожидания.
- Измерение фактического времени ожидания (`elapsedTime()`).
- Настоящий pimpl: детали реализации не попадают в публичные заголовки.

## Требования

- Компилятор с поддержкой C++17 (GCC, Clang, MSVC).
- Qt 6 (модуль Core).
- CMake 3.21+.

## Сборка и тесты

```bash
cmake --preset debug          # Debug с ASan/UBSan
cmake --build --preset debug
ctest --preset debug
```

Пресет `release` собирает оптимизированную версию. Без пресетов:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DBUILD_EXAMPLES=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Качество кода

```bash
cmake --build --preset debug --target format   # автоформатирование clang-format
cmake --preset lint                            # отдельная сборка с clang-tidy
cmake --build --preset lint --target QSignalWaiter
cmake --build --preset debug --target docs     # Doxygen → build/doxygen
```

## Установка

```bash
cmake --install build/release --prefix /path/to/prefix
```

Подключение в проекте-потребителе:

```cmake
find_package(QSignalWaiter REQUIRED)

target_link_libraries(your_target PRIVATE QSignalWaiter::QSignalWaiter)
```

Если библиотека установлена в нестандартный префикс, передайте его через
`CMAKE_PREFIX_PATH`.

## Использование

### Ожидание одного сигнала

```cpp
#include <qsignalwaiter.h>

QSignalWaiter waiter(worker, &Worker::finished);
if (waiter.wait(1000)) {
    qDebug() << "Получен сигнал" << waiter.capturedSignalSignature();
} else {
    qDebug() << "Ожидание завершилось:" << waiter.waitStatus();
}
```

Строковая сигнатура поддерживается для обратной совместимости:

```cpp
QSignalWaiter waiter(worker, "finished()");
```

### Ожидание любого из нескольких сигналов

```cpp
#include <qmultisignalwaiter.h>

QMultiSignalWaiter waiter;
waiter.add(worker, &Worker::finished, "finished");
waiter.add(worker, &Worker::failed, "failed");

const int index = waiter.wait(5000);
if (index >= 0) {
    qDebug() << "Сработал сигнал" << waiter.capturedName();
}
```

### Статус ожидания

```cpp
switch (waiter.waitStatus()) {
case QMultiSignalWaiter::WaitStatus::Signal:
    break;
case QMultiSignalWaiter::WaitStatus::Timeout:
    break;
case QMultiSignalWaiter::WaitStatus::Canceled:
    break;
case QMultiSignalWaiter::WaitStatus::SenderDestroyed:
    break;
default:
    break;
}
```

`wait(0)` выполняет неблокирующую проверку без запуска цикла ожидания.
`QSignalWaiter` в этом режиме сразу возвращает `false` (статус `Timeout`),
а `QMultiSignalWaiter` обрабатывает уже накопившиеся события и возвращает
индекс сработавшего сигнала или `-1`.

## Контракт использования

- `wait()` вызывается из потока, которому принадлежит объект, и в этом потоке
  должен работать цикл обработки событий (`QCoreApplication`).
- Отправитель сигнала может жить в другом потоке: соединение будет доставлено
  в поток waiter'а через его event loop.
- Не уничтожайте waiter, пока выполняется `wait()`.
- Вложенный event loop обрабатывает события приложения, но `wait()` остаётся
  блокирующим вызовом для вызывающего кода: не используйте его там, где
  блокировка недопустима.

## Лицензия

MIT.
