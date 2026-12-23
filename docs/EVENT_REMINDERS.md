# Системные напоминания DayPick (Windows)

## 1. Общая схема

`daypick_reminder.exe` — отдельное Windows GUI-приложение без окна основного интерфейса. Оно открывает тот же `data/daypick.db`, читает события через `SqliteEventRepository` и отображает native Windows toast через `WindowsToastNotificationProvider`.

Фоновый процесс не зависит от браузера или `daypick_server.exe`. Планировщик заданий Windows запускает его при входе текущего пользователя. Чтобы напоминания отправлялись в заданное время, пользователь должен оставаться в активной Windows-сессии, а компьютер должен быть включён.

## 2. Правила расписания

Для обычных событий:

- за 24 часа до начала;
- за 1 час до начала;
- в момент начала.

Для событий на весь день:

- накануне в 09:00;
- в день события в 09:00.

В редакторе события есть флажок «Напоминать об этом событии». По умолчанию он включён; для старых строк миграция добавляет `reminders_enabled DEFAULT 1`.

## 3. Окна опоздания

После запланированного момента уведомление может быть отправлено только в пределах grace period:

| Тип | Допустимое опоздание |
|---|---:|
| Напоминание за 24 часа / накануне all-day | До 8 часов |
| Напоминание за 1 час | До 30 минут |
| Момент начала / 09:00 в день all-day | До 15 минут |

После истечения окна уведомление не отправляется задним числом. Время берётся из локальных системных часов Windows (`GetLocalTime`).

## 4. Защита от повторов и журнал

Worker опрашивает БД каждые 30 секунд. Named mutex `Local\DayPick.EventReminderWorker` не допускает одновременную работу нескольких экземпляров. После успешного показа уведомления helper добавляет запись в `event_reminder_deliveries` с ключом `(event_id, event_start, reminder_type)`. Благодаря этому отправленное уведомление не должно повторяться после перезапуска процесса.

Файл журнала: `data/daypick_reminder.log`. В нём фиксируется старт worker, итоги циклов с отправками/ошибками и диагностические сообщения.

## 5. Сборка

В Visual Studio 2022 Developer PowerShell:

```powershell
cd C:\dev\DayPick
cmake -S . -B build `
  -DCMAKE_TOOLCHAIN_FILE=C:/dev/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Debug --parallel 1
ctest --test-dir build -C Debug --output-on-failure
```

`daypick_reminder` target создаётся только в Windows (`WIN32`).

## 6. Установка

1. Запустите backend хотя бы один раз, чтобы появилась база `data/daypick.db`.
2. Из корня проекта выполните:

```powershell
.\scripts\install-daypick-reminders.ps1
```

Скрипт:
- проверяет наличие `build/Debug/daypick_reminder.exe` и базы;
- создаёт ярлык Start Menu с AppUserModelID;
- регистрирует задачу `DayPick Reminders` с триггером AtLogOn для текущего пользователя;
- запускает задачу.

Проверить задачу:

```powershell
Get-ScheduledTask -TaskName "DayPick Reminders" |
    Select-Object TaskName, State
```

Проверить toast:

```powershell
.\build\Debug\daypick_reminder.exe --test-notification
```

Проверить один цикл без постоянного worker:

```powershell
.\build\Debug\daypick_reminder.exe --check-once .\data\daypick.db
```

## 7. Удаление

```powershell
.\scripts\uninstall-daypick-reminders.ps1
```

Удаляются задача запуска и ярлык меню «Пуск». Календарные события, база и история отправок сохраняются.

## 8. Ограничения

- Нет доставки при выключенном компьютере или завершённой пользовательской Windows-сессии.
- После пробуждения/входа отправляются только напоминания, которые ещё находятся в соответствующем grace window.
- Даты и время событий интерпретируются как локальные значения Windows без UTC offset.
- Это локальная система уведомлений, не облачный push-сервис.
- Автозапуск настроен триггером AtLogOn; фактическая отправка при следующем новом входе в систему должна оцениваться по Task Scheduler и журналу на целевом компьютере.
