# Контракт интерфейса обновлений StyleOS 130

Визуальная часть намеренно не проектируется до получения макета владельца.
Это контракт данных и доверенного системного контроллера, не утверждённый дизайн.

## Состояния и источники

- `s130_read_update_view`: текущая, кандидатная, предыдущая и максимальная попытка сборки; фаза IDLE/PREPARING/STAGED/TRIAL; доступность записи; одноразовый запрос; допустимость submit/cancel.
- Не показывать версию, если snapshot не получен. В режиме degraded отображать недоступность обновления. Номер previous_build означает запись журнала, а не подтверждение целостности файла.
- READY означает сохранённый запрос, а не проверенную подпись. Подпись, хеш, архитектура и ABI проверяются загрузчиком перед записью резерва. Не обещать проверку до перезапуска.
- Кнопка подтверждения требует явно выбранного файла из DATA/Обновления и согласия пользователя; формируется точный name/build/bytes/digest. Не передавать сырые указатели или Control LBA приложению .tea.
- `s130_queue_update`: сохранение запроса; только после подтверждения; повторный запрос не заменяет существующий. `s130_cancel_update`: отмена ожидающего запроса, не прерывание активного staging/trial.
- После сохранения запроса штатное завершение работы и перезапуск должны быть отдельным явно подтверждённым действием. Не симулировать проценты, длительность или успешную установку.
- После загрузки повторно получить snapshot. ACTIVE/previous/high_build отражают журнал; причины отказа пока доступны только в диагностических журналах. Не выдавать high_build > active_build за доказательство конкретной ошибки.
- Независимый watchdog подтверждён только в QEMU Q35/TCG с i6300esb. Без него post-EBS зависание требует внешнего перезапуска; автоматический холодный откат на следующей загрузке сохраняется.

## Приёмка интерфейса (после получения макета)

Проверить настоящий выбранный пакет, явное согласие, отмену, отсутствие доступа SDK к Control и A/B, перезапуск, корректное отображение нового и прежнего поколения, отказ неподписанного/подменённого пакета, отсутствие ложных показателей прогресса. Вызов очереди из самого GUI пока отсутствует. Отдельно проверить единый StyleFS и полный набор 49 регрессионных заданий.

## Формирование запроса

`iu_request_from_header` принимает имя, ровно 512 байт заголовка и полный размер из одного неизменяемого снимка файла. Проверяет magic, формат, архитектуру, ABI, длину и канонические зарезервированные байты. Возвращаемые build/digest — заявленные метаданные, не результат криптографической проверки. Интерфейс не должен называть их проверенными. EFI повторно читает файл и проверяет подпись и payload перед staging. Гостевой тест проверяет реальное состояние ядра после свежей установки, принятого поколения и отката. UI по-прежнему ожидает макет.

**Обновление контракта по макету владельца:** прежняя схема только после перезапуска недостаточна. Новый дизайн и pre-reboot state machine описаны в docs/architecture/UPDATE_WIZARD_DESIGN_130.md. До подключения доверенного runtime не считать интерфейс готовым.

## 130.34 — separate modifying EFI mailbox session from trial

130.31 full CI 49/49 accepted, including actual streaming GUI and >2 MiB pending verification. 130.32/33 host update plan and hold journal GCC/Clang sanitizer tests passed, as did streaming capacity and direct DATA guest; both failed in the separate legacy EFI-mailbox trial. 130.33 serial ends after IMPORT STAGED / BUFFER 757760, before TRIAL. 130.30 had instead reached runtime BAR4. Root cause remains unproven. This checkpoint switches the legacy mailbox from buffered import to the already host/guest exercised streaming stage; after successful durable publication reopens exact STAGED and verifies empty mailbox, then requests firmware cold ResetSystem, refusing to continue that session if reset returns. The new firmware session independently verifies the pending image, durably records TRIAL and launches with existing watchdog contract. No host reset, retry, timeout increase or relaxed health/protected-data checks. Extra ordered acceptance markers require two loader sessions, exactly one import, no rollback on healthy trial. Added read/load/journal boundary diagnostics. Existing GUI staged trial and all negative watchdog/recovery cases remain. Firmware LoadImage still needs full source buffer. CI pending; shared pool reserve remains a separate candidate, not wired to current fixed GPT.
