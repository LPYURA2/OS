# StyleFS 129 — итоговая приёмка, 29.11.2026

Принятая точка исходников: `da2a3c79129152945c7a0ef5c5a4442ec2574c89`, ветка feature/styleos-unified-stylefs-129. Все семь workflows завершились успешно: 49 PASS, 0 FAIL, 0 SKIPPED.

| Workflow | Run | Jobs |
|---|---|---:|
| Explorer volume 117 | [46280145151](https://github.com/LPYURA2/OS/actions/runs/46280145151) | 1 |
| Explorer namespace 120 | [46280145208](https://github.com/LPYURA2/OS/actions/runs/46280145208) | 1 |
| Explorer mutation 121 | [46280145129](https://github.com/LPYURA2/OS/actions/runs/46280145129) | 1 |
| Explorer package 123 | [46280145122](https://github.com/LPYURA2/OS/actions/runs/46280145122) | 1 |
| Explorer application 125 | [46280145126](https://github.com/LPYURA2/OS/actions/runs/46280145126) | 1 |
| Installed paged StyleFS | [46280145104](https://github.com/LPYURA2/OS/actions/runs/46280145104) | 1 |
| Native apps and Deep Drop | [46280145149](https://github.com/LPYURA2/OS/actions/runs/46280145149) | 43 |

Исправление коллизии saved: 468b1fb49df986f25ca7198df2fdbefd4c015ab4. Усиление проверки сохранности данных: 0e8f715764a9f562f11b6c83a97566f8254d3c74. В финальном SHA восстановлены отсутствовавшие условия запуска guest107 и gate108, имена ISO/артефакта. История Astra сохранена.

Установленный профиль: реальное создание документа и заметки, повторное сохранение, холодное открытие, хостовая проверка байтов после последующих операций и восстановления, сравнение защищённых диапазонов, включая деградированный режим. Native TEA107: отмена и явная установка, удаление исходного пакета, CPL3 запуск установленного приложения в том же сеансе и после холодной загрузки, завершение, ноль холодных записей. Live StyleFS 39: подключение, рабочий стол, чтение, отказ чужому носителю, ноль записей. Gate108: 1 положительный и 12 отрицательных self-test, проверка зависимостей, SHA исходного архива и ISO.

Артефакты проверенного SHA:
- [ISO/EFI установленного StyleFS](https://github.com/LPYURA2/OS/actions/runs/46280145104/artifacts/15317318942)
- [Доказательства установленного профиля](https://github.com/LPYURA2/OS/actions/runs/46280145104/artifacts/15318141219)
- [Обычный ISO native apps](https://github.com/LPYURA2/OS/actions/runs/46280145149/artifacts/15318086061)
- [Исходный архив](https://github.com/LPYURA2/OS/actions/runs/46280145149/artifacts/15317428428)
- [Gate108](https://github.com/LPYURA2/OS/actions/runs/46280145149/artifacts/15317798021)

Границы: QEMU, не физическое железо и не VirtualBox; обычный ISO ещё не полностью переведён на новый StyleFS. Самостоятельные приложения редактора/заметок, готовность всех 20 экранов Explorer, подписанная загрузка A/B, поддержка 100+ ГБ через штатные приложения и измерения целевой Beta не приняты этим блоком. Локальная независимая сборка в этом чате не выполнена; доказательства получены из GitHub Actions.

Ветка 129 оставлена на проверенном SHA, main не изменялся. Документ записывается в следующий рабочий ответвлённый блок, не перезапуская принятый CI.
