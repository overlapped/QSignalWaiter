# QSignalWaiter

[![QSignalWaiter 1.0.0](https://github.com/overlapped/QSignalWaiter/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/overlapped/QSignalWaiter/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](https://opensource.org/licenses/MIT)
[![Qt6](https://img.shields.io/badge/Qt-6.0+-green.svg)](https://www.qt.io)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://en.cppreference.com/w/cpp/17)

Библиотека для синхронного ожидания сигналов в Qt6 с поддержкой C++17.

## 📦 Особенности

- ✅ **Современный C++17** - безопасные типы, умные указатели
- ✅ **Qt6 совместимость** - новые сигналы и слоты
- ✅ **Обработка destroyed()** - защита от использования удаленных объектов
- ✅ **Reentrant** - можно использовать несколько экземпляров
- ✅ **Множественные сигналы** - ожидание любого из списка сигналов
- ✅ **Таймауты** - контроль времени ожидания
- ✅ **Профилирование** - измерение времени ожидания
- ✅ **Поддержка строковых сигналов** - обратная совместимость
- ✅ **100% тестовое покрытие** - стабильность гарантирована

## 🚀 Установка

### Через CMake

```cmake
# Включите в ваш CMakeLists.txt
find_package(QSignalWaiter REQUIRED)

target_link_libraries(your_target
    PRIVATE
        QSignalWaiter::QSignalWaiter
)
