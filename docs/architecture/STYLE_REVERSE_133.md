# Style Reverse — блок 133

Требование владельца: глобальная отмена последнего действия горячей клавишей и история/состояние в «Управлении». Ctrl+Alt+Z предложено; Ctrl+Z остаётся локальным. См. STYLEOS_FUNCTIONAL_CONCEPT.md.

## Первый провайдер 133.167

Supervisor-owned rev133_service, динамические записи через переданный аллокатор без фиксированного числа операций. Для обычного файла на одном текущем restricted mount: точная строка до/после, ID/revision/bytes, активный пользователь/профиль/сеанс/mount. Резервирование памяти до изменения; po64_change_file; проверка опубликованного результата, неопределённость — отдельное состояние. Отмена последнего неотменённого действия пользователя с ожидаемым ID, проверкой точного файла и отсутствия назначения; без перезаписи и автоматического повторения. Блокировка и чужая сессия не получают действующую отмену. Host-тест использует реальную StyleFS: отказ аллокации, коллизия, отмена, подмена ID, блокировка. CI нового кода ещё не выполнен.

## Границы и следующий шаг

Сейчас записи в памяти, только один текущий mount и сеанс; нет подключения к производственному брокеру, UI, shortcut, защищённого долговременного журнала или полной системной истории. Подключить к реальным операциям файлового брокера без дублирования в Explorer; до активации горячей клавиши сделать долговременную защищённую историю, устойчивую идентичность тома/профиля, согласованный журнал намерения/результата с восстановлением после сбоя. Затем история в Управлении, глобальное сочетание, остальные провайдеры для поддерживаемых файловых действий, настроек, установщика и SDK. Необратимость/конфликты явно показывать; не пропускать молча, не затирать новые изменения. Политика хранения и redo требуют согласования. Не менять фундамент без блокирующей ошибки.


## 133.168 — маршрут файлового брокера и общая история (кандидат)

База 133.167 `abad48c842e4cc5f9e7b83ced27341d82bcfa82c`: [CI 7/7 PASS](https://github.com/LPYURA2/OS/actions/runs/49172937381), включая installed-regression, три workspace-варианта и GCC/Clang ASAN/UBSAN host-проверку Reverse (REVERSE133 в [broker-host](https://github.com/LPYURA2/OS/actions/runs/49172937381/job/151267723564)).

Добавлен supervisor-only opt-in callback в существующий ex111/ex131 файловый маршрут для переименования и перемещения обычного файла, включая same-volume CUT/paste. До callback действуют прежние проверки сессии, прав, видимой строки, snapshot и назначения. Один rev133_service может быть разделён несколькими контекстами; без привязки поведение старых маршрутов не меняется. Host-тест двух аутентифицированных контекстов проверяет общую последовательность, stale snapshot, отказ аллокации и последовательную отмену. Новый код ещё не проверен CI; штатный supervisor не активирует callback, не переносить привязку автоматически на другой mount. История только RAM; остальные действия, включая неподдерживаемые операции, пока не интегрированы. Не включать глобальную отмену до полного журнала/барьеров и штатной интеграции.

Владелец подтвердил цель: StyleOS с родной StyleFS и фирменными функциями должна работать на реальном поддерживаемом ПК/ноутбуке. Стандартные блочные накопители не требуют знания StyleFS; отдельный рубеж драйверов, UEFI, FAT32 ESP, совместимых ФС и физической приёмки описан в HARDWARE_AND_FILESYSTEM_COMPATIBILITY.md. Не обещать все устройства и не изменять фундамент ради предположений.

Точка 133.169: проверить CI кандидата; затем shared supervisor lifecycle/rebind и защищённая долговременная история с устойчивой идентичностью тома и согласованным журналом намерения/результата. После этого штатная активация, глобальная клавиша, история в Управлении. Main, Alpha, Setup, Figma не менять. GitHub-only, без force push.



## 133.169 — формат долговременной записи Reverse (кандидат)

База 133.168 `00f187f62538cadceee769d58b655a77e1d0402c`: [CI](https://github.com/LPYURA2/OS/actions/runs/49245770995) ещё выполнялся при сверке, не считать PASS. Последняя проверенная база 133.167 — [7/7](https://github.com/LPYURA2/OS/actions/runs/49172937381). Независимый следующий шаг не меняет провайдер и файловый маршрут 133.168.

Добавлен STYREV01: канонический фиксированный wire одной записи (не квота количества записей), явные LE поля, версия, CRC, точные до/после ключи, object/revision/bytes, account/profile, opaque stable volume identity. Фазы intent/committed/undo-intent/undone/cancelled/uncertain, проверка переходов; наблюдение фактического расположения в одном свежем аутентифицированном snapshot без записи, replay или автоматического признания commit. Несовпадающий том, профиль, объект, ревизия, занятые оба имени и ошибки не разрешают автоматическое действие. CRC — не аутентификация. Host-тест использует реальную StyleFS и повреждённые записи; новый CI не завершён. Пока нет фактической записи журнала на диск, доказанной durable volume identity, интеграции с protected storage, штатного lifecycle/rebind и полной истории. Запрещена автоматическая активация undo до завершения этих задач.

Сверено оборудование: CPU132 штатная UEFI MP inventory + ACPI MADT/CPUID, динамический roster, отдельные PCI/ACPI реализации и SMP-проверки. Проверенный сценарий tools/test_smp_guest_133.py задаёт GenuineIntel; не объявлять физический Intel/AMD или работу всех устройств принятой. Дополнено HARDWARE_AND_FILESYSTEM_COMPATIBILITY.md без изменения железного фундамента.

Точка 133.170: проверить CI 133.168/169, затем protected durable journal и доказанная устойчивая идентичность тома, supervisor lifecycle/rebind. Проверить холодный запуск и прерывания записи; затем штатная активация и Управление/shortcut. Main, Alpha, Setup, Figma не менять. GitHub-only, без force push.



## 133.170 — защищённое хранение записи Reverse (кандидат)

[133.168 CI 7/7 PASS](https://github.com/LPYURA2/OS/actions/runs/49245770995) и [133.169 CI 7/7 PASS](https://github.com/LPYURA2/OS/actions/runs/49246485858); журналы broker-host GCC/Clang ASAN/UBSAN содержат REVERSE168/169 PASS. База `6094dd91fbaf885f5ed5e941ae93ed616e5d17a7`.

Добавлен supervisor-only store STYREV01 в System/Reverse.v1/<account-profile>/<operation-id>. Реальная StyleFS: create-only INTENT, атомарное обновление точного файла при допустимом переходе и совпадении всей неизменной идентичности, проверка CRC и активного пользователя по защищённому каталогу учётных записей. Restricted mount запрещён; модуль сам не расширяет права. Host-тест cold remount после записи, повторное создание, чужой профиль, другой том, неверный предыдущий phase и недоступность системной папки из профиля. Тест фаз отдельно от реального rename; не доказательство согласованной транзакции rename+journal. Новый CI ещё не проверен. Не включать в штатную систему до stable volume admission, supervisor gate/rebind, последовательности intent→mutation→result, испытаний прерываний и полного history enumeration.

Уточнение владельца 14.12.2026: существующий интерфейс аккуратно доводить до полноценного, недостающие экраны/элементы предварительно проектировать в Figma на основе действующих утверждённых макетов, не заменять рабочий стол или иконки; Reverse в Управлении. Это направление дизайна, не заявление о создании макетов в текущем коммите.

Точка 133.171: проверить CI; подключить долговременный store к доверенному последовательному маршруту с доказанной идентичностью тома и восстановлением/rebind, испытать холодный запуск и прерывания; затем история и глобальная клавиша. Main, Alpha, Setup не менять. GitHub-only, без force push.



## 133.171 — согласование файловой операции и долговременного журнала (кандидат)

База `24321860df26e68916932de140a36b6aa99d476c`. [CI 133.170](https://github.com/LPYURA2/OS/actions/runs/49251126806) выполнялся при сверке, не считать PASS; [133.169 принят 7/7](https://github.com/LPYURA2/OS/actions/runs/49246485858).

Добавлен supervisor-only rev171: проверка точного объекта, обоих каталогов в пределах профиля (реальная ancestry), внешне предоставленной stable volume identity и отсутствия назначения; durable INTENT → rename/move → COMMITTED, COMMITTED → UNDO_INTENT → inverse → UNDONE. Любой сбой после намерения не выдаётся за успех; read-only инспекция после холодного перемонтирования возвращает phase и положение файла, ничего не повторяет и не меняет фазу автоматически. Тесты двух границ прерывания (после intent / после mutation до result), запрета повторного запуска того же ID, чужого каталога, неверного тома и коллизии. Это намеренно отдельный доверенный coordinator, не глобальная политика последней операции: pending запись пока не блокирует другие ID, автоматический replay запрещён, ID/том предоставляются доверенным вызывающим. Реальные ошибки записи и flush, durable volume admission, cold login, protected supervisor gate/rebind и штатная интеграция ещё не приняты. Тесты нового кандидата не завершены.

Точка 133.172: проверить CI 133.170/171; реализовать перечисление защищённой истории и выбор последней операции/барьер незавершённых записей; затем stable volume admission, supervisor lifecycle/rebind и проверка отказов с реальным write/flush. UI в Управлении и глобальная клавиша после функциональной готовности, недостающее оформить в существующем Figma. Main, Alpha, Setup не менять. GitHub-only, без force push.



## 133.172 — исправление создания записи Reverse (кандидат)

[133.170 broker-host FAIL](https://github.com/LPYURA2/OS/actions/runs/49251126806/job/151521177914): GCC assertion reverse_store_test, first rev170_save(create INTENT). Точная причина в исходниках: rev170_save передавал NULL как out в po64_create_file, но create_file требует span(s,out,sizeof *out) и возвращает PO64_INVALID при NULL. Исправлен вызов: передаёт локальную disjoint po64_row receipt. Добавлено немедленное чтение опубликованной записи и диагностический код статуса на отказе. Не изменены StyleFS, ядро, ранее принятые функции или их проверки. Существующий тест cold remount/transaction сохранён без ослабления. База `36a8c6600745d86469f9e86f62c373a829d34f32`. [133.171 CI](https://github.com/LPYURA2/OS/actions/runs/49251672111) при проверке выполнялся; исправление требует повторной полной приёмки. Последняя принятая база [133.169 7/7](https://github.com/LPYURA2/OS/actions/runs/49246485858).

Точка 133.173: проверить новый CI, не объявлять 170/171 принятыми до успешного результата. Далее protected history enumeration + latest operation/pending barrier, durable volume admission, supervisor lifecycle/rebind и write/flush failure tests. Штатный Reverse и UI только после функциональной готовности. Недостающие UI элементы предварительно в существующем Figma. Main, Alpha, Setup не менять. GitHub-only, без force push.



## 133.173 — долговременная глобальная история файлового провайдера (кандидат)

[133.172 полный CI 7/7 PASS](https://github.com/LPYURA2/OS/actions/runs/49251968116), база `601b2b2f26605d3fa188a0b6bc1e46560a4c71f4`. GCC/Clang ASAN/UBSAN [broker-host](https://github.com/LPYURA2/OS/actions/runs/49251968116/job/151524043725) подтвердили REVERSE168/169/170/171; прежние 170/171 были 6/7 из-за исправленного NULL receipt.

Добавлен rev173: авторизованное чтение одного профиля и проверка каждой записи на одном snapshot, canonical ID в имени, CRC и совпадение account/profile. Без фиксированного общего лимита записей. Максимальный ID восстанавливается после холодного remount; новый ID строго следующий. До согласования политики хранения пропуски ID не допускаются. Выбор последней COMMITTED среди всех зарегистрированных томов; любой INTENT/UNDO_INTENT/UNCERTAIN блокирует новые tracked операции и undo. Отмена только exact latest expected ID, не перескакивает на другой том/более старую запись при конфликте. Read-one API для будущего постраничного UI; тесты реальной StyleFS с последовательной отменой, cold remount, неверным ID/томом, pending barrier, повреждённой строкой и чужим профилем. CI кандидата ещё не проверен.

Ограничения: scan перечитывает историю, оптимизация при росте нужна, низкоуровневый rev171 остаётся только доверенным внутренним механизмом, все провайдеры/обычные мутации ещё не маршрутизированы через rev173. Нет штатного stable volume admission, supervisor lifecycle/rebind, испытаний реального отказа записи/flush и cold login; нет полного UI и hotkey. Нет политики удаления/redo, автоматическое восстановление pending не включено. Не считать глобальную функцию готовой.

Точка 133.174: сверить CI; stable volume admission + supervisor gate/rebind и write/flush fault tests. Затем штатная интеграция, барьеры прочих действий и Управление/shortcut. Недостающие UI элементы предварительно в существующем Figma. Main, Alpha, Setup не менять. GitHub-only, без force push.



## 133.174 — матрица реальных отказов записи Reverse (кандидат)

База `231ec2a512947cd93fc7b6e20acd582f61a5be37`. [CI 133.173](https://github.com/LPYURA2/OS/actions/runs/49255626970) выполнялся при сверке, не объявлять PASS. Последняя принятая ревизия [133.172 7/7](https://github.com/LPYURA2/OS/actions/runs/49251968116). Независимые испытания добавлены без изменения production-кода или ослабления предыдущих проверок.

Host fixture реальной StyleFS теперь инъецирует первый отказ write или flush непосредственно в существующем bs_backend. 12 случаев: forward/undo × intent/mutation/result × write/flush. Каждый сценарий использует отдельную исходную копию тестового диска; после отказа cold() читает только фактически подтверждённые durable sectors, без восстановления исходной копии в recovery. Проверяются отсутствие ложного успеха, точная durable фаза/позиция файла, отсутствие replay/записей при инспекции, блокирование pending. Исходная копия восстанавливается лишь между независимыми тестами, не в production. Это моделирование первого отказа каждого этапа, не exhaustive перебор всех секторов, не физический power loss и не гарантия всех устройств. Новый CI не выполнен.

Для stable volume admission использовать уже существующий installed_pool_disk/installed_part GPT identity, pg130_boot_context (disk_id/control_id/pool_id) и pg130_running_match_detail/pg130_mount_data; не считать номер mount, backend.identity=1 или UEFI MediaId долговременной идентичностью. Формат STYREV01 допускает 128-битный ID; привязка к уже проверенному системному разделу и защита от перепутанного тома ещё не реализованы. Файловые операции на независимом носителе требуют отдельного маршрута, текущий store и mutation работают на одном пуле.

Точка 133.175: сверить CI 133.173/174; если fault test выявит дефект, исправить его до штатной активации. Затем stable volume admission и supervisor lifecycle/rebind, маршрутизация и барьеры unsupported действий; затем горячая клавиша и Управление с существующим Figma. Main, Alpha, Setup, дизайн и фундамент не менять. GitHub-only, без force push.



## 133.175 — привязка истории к системному пулу и штатный read-only маршрут (кандидат)

База `94df4040532cfcb67c097ac68dbaf61f6e2d2873`. [CI 133.173](https://github.com/LPYURA2/OS/actions/runs/49255626970) и [CI 133.174](https://github.com/LPYURA2/OS/actions/runs/49256185060) ещё выполнялись при сверке, не объявлять PASS; [133.172 принят 7/7](https://github.com/LPYURA2/OS/actions/runs/49251968116).

Добавлен rev175 adapter к существующей доверенной installed-pool admission: copied pg130_boot_context, GPT disk/control/pool IDs, geometry, точные четыре действующих RW block grants, generation/backend context, no recovery/holds. Stable ID — полный 128-bit pool GUID, не номер mount; не новая криптоаутентификация и не защита от клона GPT. Добавлен кандидат штатной supervisor-only функции s133_reverse_summary в stylefs_paged_guest_34.inc: использует tea133_prepare / sp133_catalog_scoped_query (read-only) / tea133_rebound, выдаёт результаты только после возврата restricted profile и rebind. Нет вызова из UI или hotkey, нет штатной записи/отмены; independent media отдельно. Host fixture проверяет ID/grants на реальной StyleFS с синтетическим boot receipt и холодную историю, отказ неверного GUID/generation/geometry/backend и старого snapshot, сохранение профиля и отсутствие записей. Существующая boot admission отдельно; новая функция ещё не испытана в запущенной системе. CI кандидата не завершён.

Точка 133.176: сверить CI 133.173–175, исправить обнаруженные дефекты; затем специализированный trusted mutation gate, supervisor lifecycle/rebind и штатный маршрут файлового брокера с барьерами неподдерживаемых действий. Проверить live installed UI/shortcut и cold login после этого. UI в Управлении по существующему дизайну, недостающее предварительно в Figma. Main, Alpha, Setup, дизайн и фундамент не менять. GitHub-only, без force push.



## 133.176 — исправление freestanding EFI stack frame Reverse (кандидат)

База `d9d1e012040a6f6091e7534e2db1c5806e28e399`. [133.175 installed-regression](https://github.com/LPYURA2/OS/actions/runs/49256908932/job/151540786893) завершился ошибкой линковки: undefined __chkstk, точная ссылка boot_x86_64_desktop_preflight_850.o:(rev175_summary_query). Аналогичный сбой сборки guest jobs. [133.173 broker-host](https://github.com/LPYURA2/OS/actions/runs/49255626970/job/151536416057) PASS с REVERSE173 GCC/Clang; [133.174 broker-host](https://github.com/LPYURA2/OS/actions/runs/49256185060/job/151538324222) PASS. Полные CI 173/174 ещё выполнялись при сверке, последняя полная принятая ревизия 133.172. Новый кандидат не проверен.

Исправление ограничено Reverse: разделены кадры rev173_scan / rev173_checked_row / rev170_authorize_profile / rev170_profile_dir / rev170_read_row / rev175_scoped_summary через noinline. Не добавлен stub __chkstk, не отключены stack probes и не изменён размер kernel stack, флаги сборки или общая архитектура. Не добавлено глобальное scratch-состояние; прежние проверки и тесты сохранены. Причина — compiler-generated oversized inlined frame, результат исправления должен быть подтверждён сборкой COFF/EFI и QEMU. Штатный read-only маршрут ещё не прошёл live UI, запись/отмена не подключены.

Точка 133.177: сверить CI 133.173–176, прежде всего EFI linkage и broker-host. При необходимости измерить размер кадров и вынести временные буферы в существующий supervisor allocator, не скрывать __chkstk. Затем trusted mutation gate, supervisor lifecycle/rebind и штатный маршрут файлового брокера, барьеры unsupported действий; далее hotkey и Управление с существующим Figma. Main, Alpha, Setup, дизайн и фундамент не менять. GitHub-only, без force push.



## 133.177 — специализированный защищённый маршрут мутаций Reverse (кандидат)

База `9aae5dcf3a3ae8ad693702fcb49eee26bbc9fbdd`. [133.176 installed-regression](https://github.com/LPYURA2/OS/actions/runs/49257402204/job/151542469923): make system PASS, QEMU ещё выполнялся. [133.173](https://github.com/LPYURA2/OS/actions/runs/49255626970) и [133.174](https://github.com/LPYURA2/OS/actions/runs/49256185060): 6/7 PASS, installed-regression ещё выполнялся при сверке. Не считать полную приёмку закрытой. Новый CI не подтверждён.

rev177_scoped_move/undo: специализированные trusted entry points используют существующий внутренний scoped lifecycle в style_space_catalog_133.c; публичный read-only callback contract не расширен. Exact snapshot/binding, выделение next ID из durable history, проверка latest и тома, реальный rename/undo и возврат restricted profile. Известная pending история -> BUSY без отключения профиля, новое uncertain IO/corrupt -> fail closed через существующий gate. Подготовлен s133_reverse_undo(expected) с существующими tea133_prepare/rebound и rev175 installed volume admission. Никаких UI/shortcut/app syscall вызовов пока нет, ordinary Explorer/provider move не подключён. Не активировать до общего fencing ordinary/unsupported actions. Сохраняются отдельные stack frames на mutation path; не отключать stack probes. Host-тесты защищённого move/undo, stale mount/ID, pending preserves profile; QEMU live mutation не проверена.

Точка 133.178: проверить все CI и устранить дефекты; затем штатный route rename/CUT-paste на безопасной внешней supervisor границе (не remount внутри busy broker callback), rebind всех окон и invalidation client receipts, барьеры неподдерживаемых действий. Далее hotkey и Управление (недостающие элементы в существующем Figma), live installed cold login tests. Main, Alpha, Setup, дизайн и фундамент не менять. GitHub-only, без force push.



## 133.178 — read-only подготовка штатного Explorer move (кандидат)

База `78c90adc8f96ae102cc476b461a095a45ae32652`. [133.173 CI 7/7 PASS](https://github.com/LPYURA2/OS/actions/runs/49255626970); [133.174](https://github.com/LPYURA2/OS/actions/runs/49256185060) 6/7 PASS, installed ещё выполнялся; [133.176](https://github.com/LPYURA2/OS/actions/runs/49257402204) EFI build и broker-host PASS, guest ещё выполнялись; [133.177](https://github.com/LPYURA2/OS/actions/runs/49258028283) make system PASS, CI ещё выполнялся. 133.175 прежний EFI failure исправлен 176. Новый CI не подтверждён.

ex178_plan_move / ex178_queue_plan: существующие авторизация, точные row/ordinal/revision, destination/ancestor, CUT clipboard checks переиспользуются в read-only branch того же edit_start, без повторного парсера или I/O mutation/provider call. Возвращают только exact copied receipt с owner/snapshot/source/destination; очередь остаётся pending, clipboard не потребляется. Unsupported/cross-volume/directory/copy не выдаются за tracked move; нет fallback после uncertain. Старый ex131_edit_start вызывает тот же internal edit_start без plan, штатное поведение не изменено. Тесты rename/CUT-paste, queued packet, stale ID, отсутствие записей/callback. Штатный routing ещё не включён: потребуется внешний supervisor gate, не remount из busy broker, парковка точного request и clip, rebind/terminal receipt, invalidate old capabilities, unsupported barrier. Не считать глобальную отмену готовой; hotkey/UI не подключены. Main, Alpha, Setup, дизайн и фундамент не менять.

Точка 133.179: сверить CI 133.174/176–178; завершить внешний supervisor handoff и terminal receipt, затем подключить штатный move/undo, проверить multiple windows, reboot/login и барьеры unsupported действий. Далее Управление/shortcut с существующим Figma. GitHub-only, без force push.



## 133.179 — внешний handoff очереди Explorer и terminal receipt (кандидат)

База `6687bd3c11248ce4ce0fbd3e71380e9e8c069486`. [133.173](https://github.com/LPYURA2/OS/actions/runs/49255626970) и [133.174](https://github.com/LPYURA2/OS/actions/runs/49256185060) 7/7 PASS. [133.176](https://github.com/LPYURA2/OS/actions/runs/49257402204) 6/7 PASS, installed ещё выполнялся; [133.177](https://github.com/LPYURA2/OS/actions/runs/49258028283) broker-host PASS, guest ещё выполнялись; [133.178](https://github.com/LPYURA2/OS/actions/runs/49258961160) выполнялся. Новый CI не подтверждён.

ex179_dispatch_move извлекает точный pending request через ex178, в одном serialized supervisor turn временно паркует busy/clipboard markers, сохраняет ID/packet, вызывает trusted external dispatch (exclusive admission, protected commit, rebind), возвращает terminal receipt через существующий ex112_take. BUSY без изменения snapshot откладывает запрос; после callback никакого обычного fallback. Старые clipboard receipt очищаются при remount, результат выдаётся только exact request; проверка rebind/actor и seq. s179_reverse_move candidate связывает existing tea133_prepare/rebound, rev175_bind_system, rev177_scoped_move. Не активирован в обычном pump (пока нет общей политики unsupported mutation barriers и live испытаний). Host fixture двух Explorer scopes использует реальный protected move/undo, проверяет defer, stale sibling, terminal receipt once. Никакого изменения пользовательского ABI, main/Alpha/Setup или дизайна. Ограничения: callback synchronous, не допускать process scheduling/reentrancy; другие busy queues/clipboards могут отложить admission; external media и unsupported операции ещё не учтены в глобальной истории. Не считать функцию готовой.

Точка 133.180: сверить CI 133.176–179; подключить внешний маршрут в штатном supervisor pump с контролируемой активацией и определить безопасный barrier для неподдерживаемых изменений (не блокировать обычные операции и не делать ложную глобальную отмену); QEMU multiple windows/rename/CUT/undo/login. Затем Управление и shortcut с существующим Figma. GitHub-only, без force push.



## 133.180 — читаемость и проверка результата передачи операции Reverse (кандидат)

База `96b200d9bc09f8b915089b5827beb5a33cad982c`. [133.176 CI 7/7 PASS](https://github.com/LPYURA2/OS/actions/runs/49257402204) по всем job results; [133.177 CI](https://github.com/LPYURA2/OS/actions/runs/49258028283) 6/7 PASS, installed ещё выполнялся; 178/179 CI ещё выполнялись. Новый CI не подтверждён.

В ответ на вопрос владельца о качестве кода проведён выборочный обзор дерева и исходников, добавлен [CODE_QUALITY.md](CODE_QUALITY.md), ссылка в PROJECT/AGENTS. Не полный независимый аудит. Локально переименован внутренний новый dispatcher в explorer_dispatch_tracked_move, handler — explorer_tracked_move_handler, installed callback — reverse_commit_explorer_move; более читаемые шаги, без массового форматирования или изменения SDK/ABI. Добавлена проверка точного объекта, ревизии, размера, отсутствия старого пути после защищённого rebind перед успешным receipt; при несогласованности UNCERTAIN, никакого повторного выполнения. Тест ложного OK без мутации, сохранены 179 tests. В штатном pump всё ещё не активирован, требуются барьеры unsupported mutations и live installed checks. Не считать Reverse завершённым.

Точка 133.181: сверить CI 177–180, затем завершить контролируемую штатную маршрутизацию и барьеры неподдерживаемых изменений; проверка QEMU rename/CUT/undo/multiwindow/cold login, hotkey, Управление и недостающие элементы в существующем Figma. Следовать новому стандарту в затрагиваемых модулях; отдельное комплексное ревью перед публичным выпуском предложено, не заменяет план фирменных функций. Main, Alpha, Setup, дизайн и фундамент не менять. GitHub-only, без force push.



## 133.181 — общий маршрут диспетчеризации Reverse и вход владельца в разработку (кандидат)

База `4ff9af6dec4e65a187a912246f32067d0a5835ac`. [133.177 CI](https://github.com/LPYURA2/OS/actions/runs/49258028283) 7/7 PASS по jobs; [133.178](https://github.com/LPYURA2/OS/actions/runs/49258961160) и [133.179](https://github.com/LPYURA2/OS/actions/runs/49259575341) 6/7 PASS по jobs, installed-regression ещё выполнялся; [133.180](https://github.com/LPYURA2/OS/actions/runs/49260608264) make system PASS, CI выполнялся. Новый CI не подтверждён.

explorer_pump_with_tracking / explorer_context_pump: единый планировщик обычных и tracked запросов, сохранена round-robin обработка и приоритет cursor owners; END до dispatch разрешает обычный путь, BUSY не делает fallback и позволяет другой очереди прогрессировать; ошибка проверки завершает исходный запрос без повторного обычного изменения. Тест использует тот же protected handoff 179, временно deferred move и независимое чтение второго окна. Штатный установленный вызов пока остаётся без handler: persistent unsupported-action barriers и конкурирующие tracked запросы должны быть проверены перед активацией. Это не готовая глобальная отмена, не новый ABI или альтернативный планировщик.

Владелец планирует лично подключиться к написанию кода после достижения Beta. Добавлен [DEVELOPER_START.md](DEVELOPER_START.md) с картой исходников, фактической командой Makefile, безопасной отдельной веткой и предложенным маршрутом обучения; не заявлять новую самостоятельную сборку выполненной. CODE_QUALITY сохраняется. Main, Alpha, Setup, дизайн и фундамент не менять.

Точка 133.182: проверить CI 178–181, затем завершить durable barrier политики неподдерживаемых изменений и arbitration конкурирующих запросов, активировать handler после проверки; QEMU rename/CUT/undo/multiwindow/cold login, hotkey, Управление и недостающие элементы в существующем Figma. GitHub-only, без force push.



## 133.182 — долговременная граница неподдерживаемых действий Reverse (кандидат)

База `0da8918a394eef9f6909745d1820cf9d519f480c`. [133.178 CI 7/7 PASS](https://github.com/LPYURA2/OS/actions/runs/49258961160); [133.179](https://github.com/LPYURA2/OS/actions/runs/49259575341), [133.180](https://github.com/LPYURA2/OS/actions/runs/49260608264) 6/7 PASS при сверке, [133.181](https://github.com/LPYURA2/OS/actions/runs/49261897592) make system PASS, CI выполнялся. Новый CI не подтверждён.

Добавлена каноническая терминальная запись REV169_BARRIER в STYREV01: нулевые object/revision/bytes/keys, прежний размер и CRC; старые читатели fail closed на новой фазе, не объявлять обратную совместимость. Она хранится в той же защищённой последовательности, не отменяется, не допускается к файловому transaction provider. rev173_scan возвращает barrier_id и только COMMITTED новее границы; старые записи доступны для истории, pending любого возраста остаётся блокирующим. reverse_scoped_record_barrier через существующий scoped lifecycle записывает границу перед неподдерживаемым изменением; не исполняет его внутри unrestricted mount. После неё новая поддерживаемая операция может отменяться, но не перескакивать за границу. Тесты canonical encode/decode, защищённое перемонтирование, отказ старой отмены, новая отмена и повторная проверка границы. Не заявлять полную guest/physical reboot verification.

Консервативная политика: если обычная операция не состоится после durable barrier, граница остаётся; автоматического удаления нет. Штатный handler пока не включён, ещё требуется упорядочить реальные неподдерживаемые изменения, конкурирующие очереди и invalidation receipts; не выдавать модель за работающую глобальную функцию. Обычные операции пока не изменены. Main, Alpha, Setup, дизайн и фундамент не менять.

Точка 133.183: сверить CI 179–182, устранить ошибки, затем подключить durable boundary к реальным маршрутам и обеспечить отсутствие дедлока конкурирующих запросов, выполнить QEMU rename/CUT/undo/multiwindow/cold login, hotkey, Управление и недостающие элементы в существующем Figma. Следовать CODE_QUALITY и сохранять DEVELOPER_START. GitHub-only, без force push.

## 133.183 — запрет обхода журнала в candidate dispatcher

База `c367efb489fb0d09481ed19cdb0a367300948710`. При сверке [133.179](https://github.com/LPYURA2/OS/actions/runs/49259575341) 7/7 PASS; [133.180](https://github.com/LPYURA2/OS/actions/runs/49260608264) 6/7 PASS, [133.181](https://github.com/LPYURA2/OS/actions/runs/49261897592) 4/7 PASS, [133.182](https://github.com/LPYURA2/OS/actions/runs/49262610484) выполнялся. Новый CI не подтверждён.

В explorer_pump_with_tracking результат END от move planner больше не разрешает обычную файловую мутацию при наличии handler: только MARK_COPY/MARK_MOVE (без изменения диска) проходят обычный worker. Остальные неподдерживаемые новые edit-запросы получают терминальный DENIED до мутации. Добавлен host test на запрет создания файла без записи, сохранение clipboard mark и refresh. Это защитный промежуточный контракт, не пользовательская политика отказа от файловых операций. Штатный handler остаётся отключён; обычные маршруты, фундамент и дизайн не изменены. Не заявлять, что все источники мутаций, действующие streaming cursors или история в Управлении уже защищены.

Проверка кода выявила зависимость tea133_prepare от отсутствия pending/terminal receipts и clipboard tickets во всех окнах: два tracked запроса могут взаимно ждать. Следующий этап 133.184: согласовать безопасное арбитрирование и invalidation/rebind, подключить durable barrier до неподдерживаемой мутации с повторной проверкой исходного ticket, проверить конкуренцию и отсутствие повторного исполнения. Затем реальный QEMU rename/CUT/undo/multiwindow/cold login, hotkey, Управление и недостающие элементы в существующем Figma. CODE_QUALITY применяется к затронутому коду; без массового форматирования, изменения ABI или сокрытия участия ИИ. Полный независимый аудит и физическое железо не подтверждены. Main и Alpha не менять. GitHub-only, без force push.

## 133.184 — арбитрирование конкурирующих запросов Reverse (кандидат)

База `0682ff126a246aec2e1bb6295f1ff4e1b68ea4a4`. При сверке [133.179](https://github.com/LPYURA2/OS/actions/runs/49259575341), [133.180](https://github.com/LPYURA2/OS/actions/runs/49260608264) 7/7 PASS; [133.181](https://github.com/LPYURA2/OS/actions/runs/49261897592) 6/7 PASS; [133.182](https://github.com/LPYURA2/OS/actions/runs/49262610484) 4/7 PASS; [133.183](https://github.com/LPYURA2/OS/actions/runs/49263587924) выполнялся. Новый CI не подтверждён.

В explorer_context_pump добавлен синхронный explorer_dispatch_context_move: только проверенные ещё не начатые tracked requests того же профиля и снимка, без clipboard tickets и активных курсоров, временно паркуются на время protected handler. Оригинальный пакет не переписывается; при BUSY состояние восстанавливается, после remount прежний пакет даёт STALE, не повторяет мутацию. Сохранены исходный round-robin и приоритет cursor owners. Добавлен host test двух запросов на одну исходную запись: deferred restoration без записей, одна durable мутация, один STALE receipt, ровно одна запись в истории и undo. Не заявлять результат теста до CI.

Ограничение кандидата: live clipboard tickets, конкурирующий CUT, непрочитанные receipts, другие источники записи и durable barrier для обычных мутаций ещё не интегрированы. Не включать handler в штатной системе до их решения. Точка 133.185: проверить CI, расширить защищённую парковку и проверку ticket lifecycle, связать durable barrier с реальным worker без переписывания пользовательского запроса или ослабления authority, затем installed QEMU и UI (hotkey, Управление). Main, Alpha, фундамент, дизайн не менять. CODE_QUALITY сохраняется; полное независимое ревью и физические испытания не проводились. GitHub-only, без force push.

## 133.185 — конкурирующий CUT в защищённом диспетчере Reverse (кандидат)

База `ba1b93873727fbcd931c0ac160aa2cacaaa0c681`. При сверке [133.180](https://github.com/LPYURA2/OS/actions/runs/49260608264), [133.181](https://github.com/LPYURA2/OS/actions/runs/49261897592) 7/7 PASS; [133.182](https://github.com/LPYURA2/OS/actions/runs/49262610484) 6/7 PASS; [133.183](https://github.com/LPYURA2/OS/actions/runs/49263587924) 2/7 PASS (broker-host и workspace-capsule); [133.184](https://github.com/LPYURA2/OS/actions/runs/49264311109) выполнялся. Новый CI не подтверждён.

Дополнена временная парковка конкурирующего tracked запроса: допускается точный same-volume CUT ticket, соответствующий проверенной исходной записи, mount/sequence и профилю. Cross-clipboard marker при наличии должен соответствовать тому же ticket на primary slot. При неизменном снимке признаки clipboard возвращаются; после remount ticket не восстанавливается, оригинальный пакет остаётся неизменным и проходит прежнюю проверку STALE. Другие clipboard tickets и активные курсоры не скрываются от storage gate. Расширен host test 184: отдельные сценарии двух rename и rename против CUT/paste, BUSY без записей, сохранение ticket при defer, запрет replay, последовательность истории и undo. Тесты ожидают CI, не объявлять PASS заранее.

Ограничения: idle clipboard tickets, непрочитанные receipts, неподдерживаемые обычные мутации и другие источники записи ещё требуют интеграции. Не включать handler глобально. Точка 133.186: сверить CI 182–185, решить lifecycle idle clipboard/receipt и durable barrier для ordinary worker, затем QEMU installed rename/CUT/undo/multiwindow/cold login, hotkey, Управление и недостающие элементы в существующем Figma. Main, Alpha, фундамент и дизайн не менять. CODE_QUALITY сохраняется; без массового форматирования или изменения SDK/ABI. GitHub-only, без force push.

## 133.186 — idle clipboard для точного исходного файла Reverse (кандидат)

База `09e1eada24914410d211f57b09d334f55bab2c2b`. При сверке [133.182](https://github.com/LPYURA2/OS/actions/runs/49262610484) и [133.183](https://github.com/LPYURA2/OS/actions/runs/49263587924) 6/7 PASS; [133.184](https://github.com/LPYURA2/OS/actions/runs/49264311109) broker-host и workspace-capsule PASS, остальные выполнялись; [133.185](https://github.com/LPYURA2/OS/actions/runs/49264997365) выполнялся. Новый CI не подтверждён.

В синхронном candidate dispatcher разрешена временная парковка idle CUT/COPY marker второго окна только для точного source файла текущего move на primary volume, с проверкой owner, session, mount/sequence, row identity и отсутствия активных операций. При неизменном снимке marker возвращается; после remount прежний ticket не получает нового права. Не создавать фиктивный pending request или terminal receipt для idle окна. Отдельная проверка не допускает освобождение контекста с parked marker. Host test расширен двумя сценариями idle CUT и COPY: defer, последующая запись, invalidation, отказ старого paste и undo. Не объявлять тесты пройденными до CI.

В CODE_QUALITY закреплён приоритет владельца: не ломать работающую систему при параллельной работе над качеством кода; точный SHA, регрессия, кандидаты до подтверждения. Не проводить косметический массовый рефакторинг.

Ограничения: unrelated clipboard/receipt, ordinary mutation barrier и остальные источники записи ещё требуют интеграции; handler не включён в штатной системе. Точка 133.187: сверить CI 182–186, устранить блокеры admission, связать durable barrier с реальным worker, затем installed QEMU и UI (hotkey, Управление). Main, Alpha, фундамент, дизайн не менять. GitHub-only, без force push.

## 133.187 — ordinary create с durable Reverse barrier (кандидат)

База `9f657c078a4292225b166ec0c0cb76cd8b1037ea`. При сверке [133.182](https://github.com/LPYURA2/OS/actions/runs/49262610484) 7/7 PASS; [133.183](https://github.com/LPYURA2/OS/actions/runs/49263587924) и [133.184](https://github.com/LPYURA2/OS/actions/runs/49264311109) 6/7 PASS; [133.185](https://github.com/LPYURA2/OS/actions/runs/49264997365) broker-host PASS; [133.186](https://github.com/LPYURA2/OS/actions/runs/49265643985) выполнялся. Новый CI не подтверждён.

Добавлен отдельный trusted explorer_dispatch_barrier_create для FILE/DIRECTORY на primary profile. Проверяет исходный пакет, identity, права, отсутствие курсоров/clipboard, исходный снимок и свободное имя; паркует запрос только для синхронного callback записи durable boundary. После восстановления restricted mount проверяет новый mount/sequence и повторно свободное имя, вызывает существующий ex119_edit. Пакет приложения не переписывается; нет ordinary fallback или автоматического retry после publication. Host test теперь выполняет создание реального файла через scoped barrier вместо ручного моделирования, проверяет false OK без remount, BUSY без записей, сохранение пакета, одноразовый receipt и отказ отмены более раннего действия. DIRECTORY использует тот же маршрут, отдельный тест ещё нужен.

Ограничения: entry point пока не подключён к штатному pump; тесты новой ревизии ожидают CI. Другие операции, конкурирующие очереди и остальные источники записи ещё требуют integration. Точка 133.188: сверить CI 183–187, добавить маршрутизацию create и проверку DIRECTORY, расширить ordinary barrier на остальные операции с сохранением точного ticket и упорядочиванием; QEMU installed и UI после проверки. Main, Alpha, фундамент, дизайн не менять. CODE_QUALITY сохраняется. GitHub-only, без force push.

## 133.188 — регрессия общего host fixture и план закрытой Beta (кандидат)

База `53ba949ed7f7cda08b5f7f0758933a6f91bf6211`. [133.183 CI](https://github.com/LPYURA2/OS/actions/runs/49263587924) 7/7 PASS; [133.184](https://github.com/LPYURA2/OS/actions/runs/49264311109), [133.185](https://github.com/LPYURA2/OS/actions/runs/49264997365) 6/7 PASS, installed pending. [133.186 broker-host FAIL](https://github.com/LPYURA2/OS/actions/runs/49265643985/job/151570539865): Reverse 186/185/184 markers PASS, затем gcc-catalog abort в stream_import_test при commit Capsule (старый assert не показал status). [133.187](https://github.com/LPYURA2/OS/actions/runs/49266170146) выполнялся. Корневая причина не доказана; дополнительные записи истории могли исчерпать общий маленький host fixture.

Не изменяя production code или assertions Capsule, сохранён предыдущий shared workload 133.185, расширенный Reverse 186–187 дополнительно выполняется на независимо подготовленном StyleFS того же размера, со своей сессией и двумя Explorer. Все варианты, журнал и проверки остаются; в stream import добавлен диагностический status при ошибке. Это кандидат изоляции тестовой нагрузки, не доказанное исправление production. Если CI пройдёт, отдельно воспроизвести совместный Reverse+Capsule сценарий на достаточном диске и проверить поведение при исчерпании ресурсов до активации. Если FAIL — исследовать точный status, не менять функциональность или отключать assertions ради PASS.

Решение владельца 14.12.2026: Beta закрытая, только после утверждённого набора возможностей; в ходе обновлений повышать качество кода и привести репозиторий к зрелой структуре и воспроизводимой сборке. См. [CLOSED_BETA_PLAN.md](CLOSED_BETA_PLAN.md). Не менять видимость GitHub, main, принятые refs или релизы без отдельного согласования.

Точка 133.189: сверить CI 184–188, сначала устранить регрессию и подтвердить shared и independent fixtures. После — продолжить ordinary barrier, installed QEMU и UI. Reverse штатно не включён. Main, Alpha, фундамент, дизайн не менять. GitHub-only, без force push.

## 133.189 — совместное испытание Reverse + Capsule (кандидат, регрессия не закрыта)

База `d25c51bef31d557cc98b2171a69c7afba0e028c8`. [133.184](https://github.com/LPYURA2/OS/actions/runs/49264311109) 7/7 PASS; [133.185](https://github.com/LPYURA2/OS/actions/runs/49264997365) 6/7 PASS, installed pending; [133.186](https://github.com/LPYURA2/OS/actions/runs/49265643985) 5 PASS, broker-host FAIL, installed pending; [133.187](https://github.com/LPYURA2/OS/actions/runs/49266170146) 2 PASS, broker-host FAIL, остальные выполнялись; [133.188](https://github.com/LPYURA2/OS/actions/runs/49266857626) выполнялся. Не объявлять устранение регрессии.

В host catalog test добавлен режим --reverse-capsule. Исходная геометрия малого fixture остаётся 130+130+4096 sectors (без двух секторов receipt); default сохраняет shared workload 133.185 и отдельную extended установку 133.188. Новый режим использует 258+258+8192 sectors, выполняет полный extended Reverse 186–187 на том же профиле и диске, затем оригинальные catalog/Capsule tests, без очистки history между ними. Сохраняет независимые transfer/workspace сценарии. Оба режима входят в прежний broker-host GCC/Clang ASAN/UBSAN. Производственный код, права, формат StyleFS и проверочные assertions не изменены. Это дополнительное испытание гипотезы о ресурсах fixture, не замена теста малого диска и не доказательство причины FAIL.

Точка 133.190: получить результаты 188/189, проверить точный status stream commit; при FAIL диагностировать source (capacity/fragmentation/authority/other) и исправить без ослабления assertions. При PASS совместного теста ещё подтвердить поведение при исчерпании ресурсов и штатный installed маршрут; до этого Reverse не активировать. Не продолжать функциональные изменения затронутого компонента до закрытия регрессии. План закрытой Beta сохраняется. Main, Alpha, фундамент, дизайн не менять. GitHub-only, без force push.

## 133.190 — подтверждение isolated host и проверка предела метаданных (кандидат)

База `db77ad8e4b76fc6d55bacb930921d86469083fed`. [133.184](https://github.com/LPYURA2/OS/actions/runs/49264311109) 7/7 PASS; [133.185](https://github.com/LPYURA2/OS/actions/runs/49264997365) 6/7 PASS; [133.186](https://github.com/LPYURA2/OS/actions/runs/49265643985) и [133.187](https://github.com/LPYURA2/OS/actions/runs/49266170146) 5 PASS, broker-host FAIL, installed pending. [133.188 broker-host](https://github.com/LPYURA2/OS/actions/runs/49266857626/job/151574723484) завершён SUCCESS: в журнале GCC и Clang подтвердили Capsule stream import и отдельный extended Reverse 186–187. Остальные jobs 188 и [133.189](https://github.com/LPYURA2/OS/actions/runs/49267669277) выполнялись. Общая регрессия не закрыта: необходим результат совместного режима 189.

В тестах 190 добавлен отчёт точного выбранного directory/inode metadata перед stream commit через отдельные read-only workspaces, без изменения рабочего состояния службы. В независимой small Reverse installation добавлено заполнение реального directory bank до 98 records (8 pages, 7 leaves по 14 records и root). При свободных data sectors следующая mkdir должна вернуть FULL; после cold login проверяются selected sequence/id_floor, отсутствие новой записи, точные данные прежнего файла и история Reverse. Это конечная геометрия host fixture, не искусственный предел штатной системы; тест не меняет production. Результат 190 ожидается, причина исходного сбоя пока гипотеза, не доказана.

Точка 133.191: проверить 188–190, особенно совместный 189 и metadata pressure 190, подтвердить либо локализовать причину регрессии. Только после этого продолжить интеграцию Reverse, ordinary operations, QEMU installed и UI. Никакого изменения main, Alpha, прав, форматов, фундамента, дизайна или плана закрытой Beta. GitHub-only, без force push.

## 133.191 — отказ записи Reverse barrier при заполнении метаданных (кандидат)

База `5d2d2395bf8909c7eb19bfae50f90454de0bd02a`. [133.185](https://github.com/LPYURA2/OS/actions/runs/49264997365) теперь 7/7 PASS, в том числе installed-regression. [133.186](https://github.com/LPYURA2/OS/actions/runs/49265643985) 6 PASS, 1 FAIL (broker-host); [133.187](https://github.com/LPYURA2/OS/actions/runs/49266170146) 5 PASS, 1 FAIL, installed pending; [133.188](https://github.com/LPYURA2/OS/actions/runs/49266857626) 6/7 PASS (оба компилятора, Capsule, отдельный Reverse), installed pending. [133.189](https://github.com/LPYURA2/OS/actions/runs/49267669277) и [133.190](https://github.com/LPYURA2/OS/actions/runs/49268301515) ещё выполнялись. Общая регрессия не закрыта.

Дополнение к независимому metadata-pressure test 190: после заполнения directory bank и подтверждённого cold recovery выполнить реальную запись защищённой границы reverse_scoped_record_barrier. Допустим только FULL либо UNCERTAIN при retired mount; при FULL подтвердить restricted profile и неизменный sequence. Затем cold login и сверка selected sequence/id_floor, отсутствия отвергнутой записи, идентичности и содержимого исходного файла, last_id/barrier_id/latest/pending защищённого журнала. Этот тест проверяет отказ публикации границы, не пользовательскую операцию через installed dispatcher. Не объявлять PASS до результата CI. Production и прежние assertions не изменены.

Точка 133.192: сначала результаты 188–191 (совместный 189, metadata 190/191); при отрицательном результате локализовать причину без ослабления проверок. Не добавлять функциональные изменения Reverse до подтверждения регрессии. Затем проверка DIRECTORY и маршрутизация ordinary barrier, installed QEMU и UI. Main, Alpha, фундамент, форматы, дизайн и план закрытой Beta сохранены. GitHub-only, без force push.

## 133.192 — кандидат scheduler для ordinary create + подтверждённая совместимость host

База `f7e40f9adb31c0fe193b6ad40911ce41793be456`. [133.185](https://github.com/LPYURA2/OS/actions/runs/49264997365) 7/7 PASS; [133.186](https://github.com/LPYURA2/OS/actions/runs/49265643985) и [133.187](https://github.com/LPYURA2/OS/actions/runs/49266170146) 6 PASS, 1 FAIL (broker-host). [133.188](https://github.com/LPYURA2/OS/actions/runs/49266857626) и [133.189](https://github.com/LPYURA2/OS/actions/runs/49267669277) 6/7 PASS, installed pending; [133.189 broker-host log](https://github.com/LPYURA2/OS/actions/runs/49267669277/job/151577524226) подтверждает REVERSE189 combined durable history and Capsule catalog/import on the same volume PASS для GCC и Clang, также исходный small workload PASS. Это сильное свидетельство зависимости исходного сбоя от тестовой геометрии, но конкретный исчерпанный ресурс не доказан. Metadata-pressure 190/191 ещё выполняется; общую регрессию не считать окончательно закрытой.

Добавлен extended candidate explorer_pump_with_history / explorer_context_pump_with_history. Planner END для FILE/DIRECTORY маршрутизируется в уже проверяемый explorer_dispatch_barrier_create с отдельным trusted boundary callback; clipboard marks остаются ordinary, остальные неподдержанные мутации по-прежнему DENIED, BUSY не теряет request. Старые wrapper и installed callers не изменяют поведения; новая маршрутизация не активирована в штатной системе. Добавлен отдельный host scheduler test создания DIRECTORY на независимой установке: defer без writes, неизменный пакет, успешный реальный create после durable boundary, единственный receipt, история +1. Сценарий с двумя idle scopes; конкурентные ordinary requests ещё не паркуются. Новые тесты не подтверждены.

Точка 133.193: сверить CI 188–192, исправить любые FAIL; затем подключить trusted installed barrier callback к существующим tea133_prepare/rebound и admission, покрыть остальные ordinary mutations и источники записи до штатной активации. QEMU и UI (hotkey, Управление) после готовности маршрутизации. Main, Alpha, фундамент, форматы, дизайн и план закрытой Beta сохранить. GitHub-only, без force push.

## 133.193 — installed candidate: общий admission move и history barrier

База `ae4ec5ddb3d755314413a3b7e952f85632bc5db4`. [133.188](https://github.com/LPYURA2/OS/actions/runs/49266857626) 7/7 PASS; [133.189](https://github.com/LPYURA2/OS/actions/runs/49267669277) и [133.190](https://github.com/LPYURA2/OS/actions/runs/49268301515) 6/7 PASS, installed pending; [133.191](https://github.com/LPYURA2/OS/actions/runs/49268711492) 5/7 PASS, broker-host success; [133.192](https://github.com/LPYURA2/OS/actions/runs/49269796172) выполнялся. GCC/Clang журналы 190/191 подтверждают: combined Reverse+Capsule PASS; metadata pressure 98 entries при 4077 free data sectors, FULL, cold file/history PASS; protected barrier status=9 UNCERTAIN, no publication, cold file/history PASS. Диагностика перед Capsule stream commit: small 82 entries/8 directory pages, combined 84 entries/16 pages. Это подтверждает физическую границу small fixture, но конкретный status исходного 186/187 не записан и не доказан ретроспективно.

В boot/x86_64/stylefs_paged_guest_34.inc добавлены reverse_explorer_admission и reverse_admit_explorer_action для двух неактивных installed callbacks. Общий путь проверяет контекст, pool mode, tea133_prepare, точный mount/sequence, parked request id/state/op, scope и owner session, права редактирования, системный Explorer owner, существующую volume attestation и catalog binding/profile. Move callback использует этот admission и прежний rev177_scoped_move/tea133_rebound; новый barrier callback использует reverse_scoped_record_barrier/tea133_rebound без ordinary mutation внутри private mount. Существующие summary/undo и штатный pump не изменены; callbacks ещё не активированы. Новая ревизия требует CI, не считать runtime coverage. Никаких изменений StyleFS, ABI, main или принятой Alpha.

Точка 133.194: сверить CI 189–193, продолжить подключение в ограниченном installed acceptance режиме, ordinary mutations и competing brokers, не включать историю глобально до покрытия остальных источников записи. QEMU и UI (hotkey, Управление) затем. Стандарт качества и закрытая Beta сохраняются. GitHub-only, без force push.

## 133.194 — изолированный installed Reverse acceptance (кандидат)

База `fa7d354e81b6d9055ceac5402b16c1a9740f5e89`. [133.189](https://github.com/LPYURA2/OS/actions/runs/49267669277) и [133.190](https://github.com/LPYURA2/OS/actions/runs/49268301515) 7/7 PASS; [133.191](https://github.com/LPYURA2/OS/actions/runs/49268711492) 6/7 PASS, installed pending; [133.192](https://github.com/LPYURA2/OS/actions/runs/49269796172) 5/7 PASS, broker-host success; [133.193](https://github.com/LPYURA2/OS/actions/runs/49270407372) выполнялся. Ранее падающий совместный host workload теперь PASS; точный исходный failure status не был записан.

Добавлена явно отдельная опция build.py --reverse-acceptance только для clean installed x86-64, несовместимая с native capacity acceptance. Только при STYLEOS_REVERSE_ACCEPTANCE безопасный supervisor poll использует explorer_context_pump_with_history с installed callbacks 193, после успешного barrier/rebound выдаёт диагностический serial receipt (pid/profile/session/sequence). Обычная make system не меняется. Новый CI job reverse-installed-candidate собирает отдельный образ и запускает tools/test_reverse_installed_194.py на disposable signed pool QEMU 8.2.2: настоящая первичная настройка, два профиля, обычные create через Explorer, проверка барьера до успешного receipt того же владельца, cold duplicate без нового барьера, cold новый файл с барьером, проверка signed pool. Сохраняет только diagnostic logs/screenshots/compiler manifest, не публикует experimental EFI/ISO/raw. Existing production installed-regression сохранён. Не считать runtime PASS до нового CI.

Ограничение: test profile не является штатной системой, не покрывает все mutations, многоконную конкуренцию, native saves, undo hotkey/UI. Не распространять и не включать глобально. Точка 133.195: сверить CI 191–194 (теперь 8 jobs), диагностировать installed candidate по точным receipts; далее реальный move/undo, ordinary mutations и admission. Main, Alpha, фундамент, форматы и дизайн сохраняются; план закрытой Beta действует. GitHub-only, без force push.

## 133.195 — installed candidate: настоящее переименование и холодная проверка содержимого

База `c915ed9e9e48eec6e76844136784eeb33dc1d34b`. [133.191](https://github.com/LPYURA2/OS/actions/runs/49268711492) и [133.192](https://github.com/LPYURA2/OS/actions/runs/49269796172) 6/7 PASS, installed pending; [133.193](https://github.com/LPYURA2/OS/actions/runs/49270407372) 4/7 PASS; [133.194](https://github.com/LPYURA2/OS/actions/runs/49271532230) все 8 jobs выполнялись. Нет новых зарегистрированных FAIL; installed candidate пока не подтверждён.

В отдельном STYLEOS_REVERSE_ACCEPTANCE режиме добавлен serial receipt REVERSE195 MOVE после успешной rev177_scoped_move и tea133_rebound (pid/profile/session/object/destination parent/sequence). Ordinary shipping build не изменяется. Расширен tools/test_reverse_installed_194.py: после прежнего сценария два профиля/create/cold duplicate/new create создать непустой документ abc штатным редактором, открыть настоящий Explorer, через известную папку Документы переименовать его F2 в reverse195.txt, проверить единственный move marker до native terminal receipt и отсутствие barrier в этом интервале. После выхода гостя независимый read-only image helper проверяет имя и точные bytes abc в Документах конкретного профиля. Используется обычный production native editor только для подготовки файла; его собственный save ещё не маршрутизирован через Reverse. Не выдавать это за глобальную историю, real undo, холодную загрузку UI истории или приёмку 195. Предыдущий тест сохранён.

Точка 133.196: проверить результаты 193–195; при FAIL точная диагностика candidate и исправление до новых изменений. При PASS добавить чтение защищённого summary и реальную undo в изолированном госте, затем coverage ordinary mutations и native saves, только затем глобальная активация/Управление. Не распространять test EFI, main/Alpha/фундамент/дизайн не менять. GitHub-only, без force push. План закрытой Beta сохраняется.

## 133.196 — isolated installed cold undo (кандидат)

База `8e120defa6cd1692b0586d4f003fc8211552bb02`. [133.191](https://github.com/LPYURA2/OS/actions/runs/49268711492) и [133.192](https://github.com/LPYURA2/OS/actions/runs/49269796172) 7/7 PASS; [133.193](https://github.com/LPYURA2/OS/actions/runs/49270407372) 6/7 PASS, installed pending; [133.194](https://github.com/LPYURA2/OS/actions/runs/49271532230) 2/8 PASS включая reverse-installed-candidate; [133.195](https://github.com/LPYURA2/OS/actions/runs/49272306505) выполнялся. Новых FAIL на момент проверки нет; rename 195 ещё не подтверждён.

Только в STYLEOS_REVERSE_ACCEPTANCE добавлен временный Ctrl+Alt+Z с idle desktop (без focus/menu/visible legacy window/close wait), флаг запроса и выполнение после input dispatch. Это не утверждение окончательного shortcut. Trusted reverse_acceptance_undo читает защищённый summary через s133_reverse_summary, проверяет pending/точную volume identity, вызывает существующую s133_reverse_undo только с latest.id, повторно читает summary. Diagnostic receipts содержат точные ID/статусы/объект/размер, не предоставляют приложению никаких новых полномочий. Shipping make system неизменна. В гостевом тесте после rename 195 и independent read-only проверки bytes abc открывается новый QEMU guest на том же disposable disk. Проверяются точный cold profile/object/size/latest/barrier, успешная undo, отсутствие latest/pending, сохранённый barrier/last/volume, повторная команда NO UNDO без replay. После закрытия гостя read-only helper проверяет bytes abc по исходному Документ-<object_id>.txt (fresh folder, ожидаемый default allocator name). Это cold reopen, не тест штатного shutdown перед undo; окончательную приёмку и user-visible history/shortcut не заявлять. Новая CI проверка ожидается.

Точка 133.197: получить 193–196; при FAIL устранить причину до расширения. При PASS дополнить доказательство отсутствия переименованной записи и точной сохранности identity, штатный shutdown, изоляцию пользователей, остальные источники ordinary mutations/native saves и admission. Не активировать глобально до coverage. Main, Alpha, фундамент, форматы и дизайн сохраняются; план закрытой Beta действует. GitHub-only, без force push.

## 133.196.1 — исправление проверки гостевого переименования (кандидат)

База `81de150631860170c1dfd4829bfd3767e5489f4f`. [133.195 reverse-installed-candidate](https://github.com/LPYURA2/OS/actions/runs/49272306505/job/151593428919) завершился FAIL на независимом read-only helper после успешного rename receipt. Точный лог: FILE object=44 revision=1 bytes=3 (check_entry печатает это только после полного сравнения bytes, grant/read/revoke), затем check-pool-profile-copy exit 1. Причина: этот helper предназначен для Deep Drop, mode=4 требует одинаковые bytes по двум путям (Документы и корень профиля), с разными object IDs. Для rename второй копии быть не должно. Это ошибка выбора проверяющей команды, не доказанный дефект Reverse. 133.195 не считается принятой. 133.196 cold undo уже опубликован, CI [49272987857](https://github.com/LPYURA2/OS/actions/runs/49272987857) выполняется, его старый неверный helper также не считать приёмкой.

Добавлены отдельные read-only helper modes POOL_CHECK_DOCUMENT/POOL_ABSENT_DOCUMENT с проверкой реальных Документов выбранного profile. Прежняя двухкопийная проверка не ослаблена. Гостевой тест проверяет точные bytes abc, object ID из guest MOVE receipt, revision 1 и length 3, отсутствие исходного имени после rename и отсутствие нового имени после undo. Существующий helper открывает readonly pool; новых путей записи нет. Новый тест всё ещё требует подтверждения CI, включая cold undo. Production code не изменён в 196.1. Main, Alpha, форматы и дизайн сохраняются.

Точка 133.197: проверить CI 193–196.1, при отрицательном результате локализовать точный этап и исправить без послаблений. При PASS дополнить штатный shutdown, пользовательскую изоляцию и остальные источники ordinary mutations/native saves. Не активировать глобально до coverage. GitHub-only, без force push. План закрытой Beta сохраняется.

