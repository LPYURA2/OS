# Макет установки обновлений — 6 экранов владельца

Архив 03-Установка-обновлений.zip, получен от владельца. Оригинальные PNG 1000×630. Не заменять дизайн без согласования. Обзор и PDF входят в архив; источником визуальной спецификации служат PNG.
 
| Экран | Заголовок | Кнопки |
|---|---|---|
| updates-01-source.png | Выбор обновления | Отмена / Проверить |
| updates-02-verify.png | Проверка пакета | Назад / Далее |
| updates-03-changes.png | Сведения об обновлении | Назад / Подготовить |
| updates-04-progress.png | Подготовка обновления | без активной кнопки перехода |
| updates-05-ready.png | Обновление готово | Позже / Перезагрузить |
| updates-06-failed.png | Пакет не прошёл проверку | Закрыть / Другой пакет |

Стиль: фон окна #292828, панели #222121/#242323, нижняя панель #151515, золотистый акцент; заголовок «Обновление StyleOS», вкладки «Проверка · Изменения · Установка», нижний footer «StyleOS · Обновления». Сохранять структуру, кнопки, относительные размеры и язык. Пример 715→716, StyleOS-716.supdate, 68% и список изменений — демонстрационные данные, не константы.

Важное отличие от предыдущего контракта: реальная криптографическая проверка и подготовка A/B выполняются ДО перезагрузки. На экране 02 verified только после Ed25519+SHA512+ABI; на 04 показывать реальные подтверждённые операции, а не таймер/фиктивные проценты; 05 только после durable STAGED и cold readback. Системный A/B журнал, подписанное содержимое и пользовательский том остаются защищены. Изменения релиза не входят в STYUPD02: до появления проверенных release notes показывать, что описание отсутствует, не использовать пример текста как фактические изменения. «Позже» не отменяет staged, «Перезагрузить» отдельное действие.

В этой точке реализованы переносимая логика шести экранов и реальный pre-reboot backend на существующем IG API, с host тестом на настоящем GPT. Не реализованы подключение trusted worker в работающем ядре, безопасная передача публичного ключа от доверенного загрузчика, ограниченный I/O для неактивного слота, выбор пакета в Explorer/renderer, фактический прогресс в интерфейсе и UI reboot. Прежний EFI путь сохраняется для регрессии. Требуется гостевой QEMU тест до принятия. 

## Интеграция с будущими «Настройки → Обновления»

Владелец уточнил обязательный штатный сценарий: поиск обновлений, установка, скачивание, проверка, подготовка, перезапуск, проба и принятие либо отклонение. Локальный .supdate и сетевой загрузчик используют один и тот же мастер и системный backend. Сетевой компонент скачивает в отдельный временный файл на DATA/Обновления, завершает запись, проверяет полноту и атомарно публикует файл; не имеет прав на ESP, CONTROL, A/B и не подменяет доверенный ключ. Обрыв скачивания не создаёт готовый пакет. Доверенная проверка Ed25519+SHA-512 до подготовки, контрольное чтение после записи, повторная проверка загрузчиком и health accept после reboot обязательны. Источник сервера и UI поиска будут проектироваться на этапе сети и Настроек, сейчас не добавлять фиктивный сервер.

130.18: добавлен отдельный boot context через UEFI ConfigurationTable, не меняющий 64-байтную trial ABI; ключ только из подписанного installed loader, копия до EBS, проверка parent, UUID disk/control/data, slot/build/sequence против журнала перед health accept. Модельные и QEMU receipts. Доверие зависит от целостности ESP/прошивки, не Secure Boot. Передача ключа ещё не используется для проверки из живого ядра. Следом подключить строго ограниченный I/O и рабочий контроллер, не отдавать authority приложениям.

130.19: введён узкий iu_scope (чтение GPT/CONTROL/DATA/inactive, запись только CONTROL+0/+1 и inactive после geometry; preview без записи). Полный sweep всех секторов тестовых разделов, отказ pending/busy, смена A/B. Включены trusted kernel bridge s130_wizard_verify/prepare и crypto/backend в installed profile. Boot context допускается только после начального совпадения с реальным журналом; последующая операция привязана к фактически активной сборке/слоту. Доступ только в shell root при IF=0 и idle FS. Это синхронный мост, ещё не worker и не доказательство готовности интерфейса; требуются проверенные выделение scratch, неблокирующее выполнение, реальный гостевой вызов, renderer и reboot. Никаких новых прав SDK.

130.20: CI 46301713036 подтвердил scope/journal GCC+Clang ASan/UBSan, но компоновка kernel installed profile завершилась undefined __chkstk (im_verify, 4096-byte local buffer). Уменьшён потоковый блок до 1024 bytes, сохранена полная криптографическая проверка, тест проверяет точное число чтений и пересечение PE header границы. Не отключать stack probes и не добавлять фиктивный __chkstk. Host wizard fixture теперь выполняет операции через тот же iu_scope_allow, что и runtime ATA guard, проверяет ноль попыток выйти за scope. Это host испытание, не гостевой вызов. Реальный guest worker/renderer/scratch всё ещё необходимы.


130.21: 130.20 (ea9495d6094e645d91e301f3527dcc9e38a8b130) confirmed all seven workflows, 49/49 successful, installed CI 46302349291 job 141469879958. The __chkstk fix links; scoped host wizard and real signed QEMU A/B boot/rollback pass. New candidate adds ig_import_size and trusted s130_wizard_size: bounded read-only size hint of an exact selected file before scratch allocation, using the same lookup as import and the same preview scope. Missing, invalid, too-small/zero-budget requests leave output untouched; fixture allocates from the hint and exercises rejection without writes. Size is untrusted metadata, never authorization; signature, exact digest/build/length and stage readback remain mandatory. This does not implement allocator, asynchronous worker, renderer or a guest invocation. New CI pending at publication. No changes to main or the approved visual design.
