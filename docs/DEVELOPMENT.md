# Разработка и запуск DayPick

## 1. Среда

Подтверждённая пользовательская среда: Windows, Visual Studio 2022 с workload **Desktop development with C++**, Developer PowerShell, CMake и vcpkg. Проект использует C++20. Минимальная версия CMake по `CMakeLists.txt` — 4.3.

Зависимости из `vcpkg.json`:

- `sqlite3`;
- `gtest`;
- `cpp-httplib` (feature `openssl` включается на платформах, отличных от Windows);
- `nlohmann-json`.

На Windows HTTPS транспорт использует системный WinHTTP и хранилище сертификатов Windows. На других платформах включается cpp-httplib/OpenSSL. Windows Reminders target собирается только в `WIN32` конфигурации.

## 2. Установка vcpkg

Если vcpkg ещё не установлен:

```powershell
git clone https://github.com/microsoft/vcpkg.git C:\dev\vcpkg
C:\dev\vcpkg\bootstrap-vcpkg.bat
```

Эти команды относятся к установке инструментария, а не к публикации DayPick на GitHub. На машине пользователя vcpkg может уже находиться в `C:\dev\vcpkg`.

## 3. Конфигурация, сборка и тесты (Windows)

В Visual Studio 2022 Developer PowerShell:

```powershell
cd C:\dev\DayPick
cmake -S . -B build `
  -DCMAKE_TOOLCHAIN_FILE=C:/dev/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Debug --parallel 1
ctest --test-dir build -C Debug --output-on-failure
```

`--parallel 1` используется для последовательной сборки и более читаемого диагностического вывода. На MSVC включены `/W4 /permissive-`; исправляйте причины предупреждений, а не отключайте диагностику.

Для пересборки после изменения только исходников/header обычно достаточно `cmake --build`. После изменения `CMakeLists.txt` или зависимостей следует повторно выполнить configure. При необходимости полной чистой конфигурации можно удалить только `build/`; не удаляйте `data/daypick.db`.

В проекте два тестовых executable: `daypick_unit_tests` и `daypick_http_tests`. CTest обнаруживает отдельные GoogleTest cases через `gtest_discover_tests`.

## 4. Запуск backend и frontend

Из корня проекта:

```powershell
.\build\Debug\daypick_server.exe
```

По умолчанию:

- HTTP адрес: `http://127.0.0.1:8080`;
- health check: `http://127.0.0.1:8080/api/health`;
- база данных: `data/daypick.db` относительно текущей рабочей директории;
- статический интерфейс: папка `web/`.

Можно передать иной путь к базе и порт:

```powershell
.\build\Debug\daypick_server.exe .\data\daypick.db 8081
```

Сервер по умолчанию слушает только `127.0.0.1`, а не все сетевые интерфейсы. Остановка — `Ctrl+C` в PowerShell.

## 5. Astrology API

Для запросов гороскопа активный адаптер `AstrologyApiHoroscopeProvider` использует endpoint:

`POST https://api.astrology-api.io/api/v3/horoscope/sign/daily/text`

Ключ читается при запуске backend из переменной окружения `ASTROLOGY_API_KEY`:

```powershell
$env:ASTROLOGY_API_KEY = "<ваш ключ>"
.\build\Debug\daypick_server.exe
```

Ключ действует только в текущем PowerShell-процессе и его дочерних процессах. В новом окне его нужно задать снова. Не передавайте ключ в чат, не записывайте его в исходники или README и не включайте `.env`/секреты в архив.

Если ключ не настроен, сервер всё равно запускается; гороскопные запросы завершаются ошибкой. Остальные функции могут работать.

### Месячный лимит

`HoroscopeService::monthlyRequestLimit()` равен 50. `astrology_api_usage` хранит счётчик в SQLite. Cache hit не резервирует новое обращение; cache miss резервирует попытку перед вызовом провайдера. В результате timeout тоже может увеличить local counter.

`ASTROLOGY_API_MONTHLY_USED` считывается в `main.cpp` при `ensureMonth` и служит начальным значением при создании строки месяца. Из-за `INSERT OR IGNORE` повторные запуски не сбрасывают уже сохранённый счётчик. Не задавайте эту переменную при обычной работе с существующей БД.

## 6. Установка Windows Reminders

`daypick_reminder.exe` включён в CMake только на Windows. Сначала соберите проект и хотя бы один раз запустите backend, чтобы создалась БД. Затем:

```powershell
.\scripts\install-daypick-reminders.ps1
```

Скрипт создаёт ярлык меню «Пуск» с AppUserModelID, регистрирует задачу `DayPick Reminders` на вход текущего пользователя с интерактивным principal и запускает её. Состояние можно проверить:

```powershell
Get-ScheduledTask -TaskName "DayPick Reminders" |
    Select-Object TaskName, State
```

Проверка native toast:

```powershell
.\build\Debug\daypick_reminder.exe --test-notification
```

Удаление задачи и ярлыка:

```powershell
.\scripts\uninstall-daypick-reminders.ps1
```

Удаление не удаляет SQLite календарь и историю отправок. Лог фонового процесса: `data\daypick_reminder.log`.

## 7. Локальная структура и данные

- `include/` и `src/` — C++ headers и реализации;
- `tests/` — unit/HTTP tests;
- `web/` — интерфейс;
- `docs/` — проектная документация;
- `scripts/` — установка/удаление Windows Reminders;
- `patches/` — PowerShell patch scripts, оставшиеся от отдельных этапов разработки;
- `data/` — локальная БД и лог; не распространять;
- `build/` — генерируемые CMake outputs; не включать в архив исходников.

## 8. Проверка без внешних квот

Unit/HTTP tests используют fake providers/transports и не должны обращаться к реальному Astrology API или Open-Meteo. Для ручной проверки weather/recommendations можно использовать live источники; запрос `/api/recommendations` может потребовать до трёх обращений Astrology API при настроенном знаке и cache miss. Не выполняйте ненужные повторы.
