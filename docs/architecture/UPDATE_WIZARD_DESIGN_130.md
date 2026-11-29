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

## 130.22 — повторно получены оригиналы, оконный renderer

Владелец повторно предоставил архив; шесть PNG 1000×630 визуально сверены. Окно x=64 y=57, 872×510; titlebar 36 px, content x=27..845, footer y=453, кнопки y=464..500 (координаты окна). Основные цвета из пикселей: #292828, #222121, #242323, #66615A, #D2A162, #E5E1DC. SHA256 оригиналов:
- updates-01-source.png: 1fe2dece5843587a9859752c534f70d89408fef0960be02cd5a3d7546967f9dd
- updates-02-verify.png: 59ceaf1c5edb4159f1f5b27cf9b37d52c6ab931812606b2821047e83da8b9f66
- updates-03-changes.png: 855b510ce1db6afad3b31717a51cc584a784e8b0068ea16c4cb7802748b1a76b
- updates-04-progress.png: 19f1bee403a591d604fa58ea7e4063911d0e9834a5acff40a22df674026608b3
- updates-05-ready.png: 0b31841de31eecce75860ce0139df2765974d01b7d0c49ceacc5ba9db3ce3c83
- updates-06-failed.png: 5e790a7b2b18069302f1d9871fc4c640c68d4851331e9fb9c484b22a79a99bd2

uw_paint/uw_hit — оконный renderer с callback для рисования, без дискового доступа; действия — намерения, не полномочия. Источник выбранного имени и снимок текущей версии передаёт доверенный контроллер; прогресс — число завершённых этапов из пяти, не проценты байт. Release notes отсутствуют в STYUPD02, ошибка подготовки отличается от ошибки подписи. Ready требует IG_PUBLISHED. Host fixture проверяет геометрию и действия всех шести экранов, в том числе отсутствие действий в progress. Это ещё не подключение к compositor, не проверка шрифтов/скриншотов и не worker. Оригинальный архив не добавлен в Git; при визуальной приёмке использовать PNG владельца.

## 130.23 — отдельный ограниченный резерв обновления

130.21 и 130.22: 49/49 PASS, 7 workflows success каждый. Для кандидата установленного профиля выделены отдельные image-owned страницы под ig_workspace и 2 MiB scratch; не используются 96 страниц арены процессов. Полная проверка inherited/owned identity RW/NX через действующий preflight. uw_scratch_init/take/drop: строго конечный бюджет, один активный lease, zero-on-acquire/release, stale serial и переполнение отклоняются. s130_private_verify/prepare используют этот резерв и прежний scope, повторную проверку exact package; не принимают scratch из UI. Workspace сохраняется для lifetime, poisoned не сбрасывается. Стартовый receipt SCRATCH READY проверяет lease и очистку, не выбирает пакет и не пишет диск. Host fixture использует lease вокруг обеих операций, проверяет очистку и отрицательные случаи. QEMU runner требует receipt. 2 MiB — временный технический лимит пакета, а не предел StyleFS и не общее решение для обновлений; больший пакет должен отклоняться, позднее потоковый backend или отдельный динамический allocator. Это не worker, не реальный гостевой вызов проверки/подготовки пакета, не GUI integration. Новые CI pending.

## 130.24 — явный read-only guest preview

Пользователь открывает .supdate из корневого DATA/Обновления существующим shell Explorer (Enter/двойной клик). s130_open_preview проверяет текущий snapshot, точную папку, имя, ID, revision и длину выбранного объекта, executor idle, затем вызывает s130_private_verify. Пишет только краткий статус в footer/serial, не подготавливает и не перезагружает. Это временный вход проверки; штатный мастер ещё не подключён. Синхронный вызов пока блокирует shell. QEMU тест на реальном signed GPT: Bad.supdate с повреждённой подписью и Update.supdate с корректной, явные клавиши, ноль writes до/после отказа и проверки, совпадение active/build/bytes, контроль всех разделов; старый A/B request/trial сценарий сохраняется. Новый CI pending. В штатной системе нет автозапуска проверки/установки; подготовка по пользовательскому согласию ещё не подключена.

## 130.25 — modal compositor + explicit actions

130.23 accepted 49/49; 130.24 pending at start 45 PASS, 3 running. Opening exact .supdate now selects source in shell modal, not verify. Explicit Check/Enter, Next/Enter, Prepare/button or Ctrl+Enter only after Changes was painted. Modal input is consumed, clicks do not reach underlying windows. Drawn via existing strip compositor using scaled existing bitmap font; modal-only damage and actual completed-step progress repaint (no other subsystem during callback). Ready Later closes without changing journal; reboot requires coherent STAGED and exact build and refuses unsaved text/native ports, then uses existing shell reset path. At 1280×800 native window size 872×510; smaller-than-window modes refuse safely. Title close wired, minimize/max not implemented; font is approximation. No async claim: scoped I/O is still synchronous IF=0, progress paints only at completed steps. 2 MiB temporary bound remains. Added QEMU screenshots of Source/Failed/Verified/Changes/Ready, read-only tests and separate sparse GPT clone actual prepare/Later/pending verification, with protected partition checks. Real reboot from modal and visual comparison pending; CI pending. Main unchanged.

## 130.26 — serial framing and real modal input acceptance

130.25 installed-storage failed in historical installed guest test before A/B GUI path: wait() returned an unfinished UART line ending at disk-sectors, before writable/id-floor/sequence. Geometry constraints are unchanged; wait now admits only LF-terminated records (strips CR), with all prefix cuts and duplicate receipt tests. No timeout relaxation. Extend modal test: keyboard preview, mouse Check/Next/Prepare/Later on disposable clone, ordinary Enter in Changes must not prepare. Explicit cold boot of GUI-staged clone after Later without mailbox; require direct trial, actual post-EBS accept, watchdog disarm, exact active/previous and unchanged ESP/old generation/DATA. Recheck executor idle at scoped disk admission, not only on source selection. CI pending; no claim of guest pass yet. Still synchronous, 2 MiB, UI direct reset/visual fidelity and unified FS acceptance pending.
