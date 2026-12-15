/* First system Control Panel: one real service, no placeholder categories.
 * Reuse the desktop's ordinary window, typography and theme. Storage
 * operations are deferred until after input dispatch, never from drawing. */
enum management_request {
    MANAGEMENT_IDLE, MANAGEMENT_REFRESH, MANAGEMENT_ENTRY,
    MANAGEMENT_CLEAR, MANAGEMENT_RESUME, MANAGEMENT_POLICY, MANAGEMENT_RESTORE,
    MANAGEMENT_RECOVER_AS
};
struct management_state {
    struct reverse_management_review review;
    struct reverse_storage_usage usage;
    struct reverse_history_display entry;
    uint64_t offset, cleanup_id;
    enum management_request request;
    enum reverse_retention_mode mode, desired;
    enum po64_status status, restore_status;
    bool valid, has_entry, confirm, presented, cleaning, policy_confirm;
    bool restore_presented, restore_reported;
    bool recovery_confirm, recovery_presented;
};
static struct management_state management;

static void management_reset(void)
{
    management = (struct management_state){0};
    shell_refreshed = true;
}

static void management_opened(void)
{
    management_reset();
    management.request = MANAGEMENT_REFRESH;
}

static bool management_can_restore(void)
{
    return management.valid && management.has_entry && !management.cleaning &&
           !management.confirm && !management.policy_confirm &&
           management.mode != REVERSE_RETENTION_DISABLED &&
           reverse_history_can_undo(&management.entry);
}

static bool management_can_recover(void)
{
    const struct reverse_history_display *entry = &management.entry;
    return management.valid && management.has_entry && !management.cleaning &&
           !management.confirm && !management.policy_confirm &&
           management.mode != REVERSE_RETENTION_DISABLED &&
           entry->kind == REVERSE_DISPLAY_DELETE && entry->phase == REV169_COMMITTED &&
           entry->retained_state == REVERSE_RETAINED_NAME_CONFLICT &&
           entry->recovery_length && entry->recovery_length <= REVERSE_RECOVERY_NAME_MAX &&
           win[MANAGEMENT].box.w >= 32 + 16 * (int)entry->recovery_length;
}

static void management_cancel_recovery(void)
{
    management.recovery_confirm = management.recovery_presented = false;
}

static void management_queue(enum management_request request)
{
    if (management.request != MANAGEMENT_IDLE || management.cleaning) return;
    management.request = request;
    management_cancel_recovery();
    management.restore_presented = management.restore_reported = false;
    management.confirm = management.presented = management.policy_confirm = false;
    shell_refreshed = true;
}

static void management_read_entry(void)
{
    /* A completed frame authorizes only the entry it actually displayed.
     * Invalidate that presentation even for an internal refresh. */
    management.restore_presented = false;
    management_cancel_recovery();
    management.has_entry = false;
    if (!management.usage.history_entries) return;
    if (management.offset >= management.usage.history_entries)
        management.offset = management.usage.history_entries - 1;
    management.status = s133_reverse_management_entry(
        &management.review, management.offset, &management.entry);
    management.has_entry = management.status == PO64_OK;
    if (!management.has_entry) management.valid = false;
}

static void management_refresh(void)
{
    management.has_entry = false;
    management.status = s133_reverse_management_review(
        &management.review, &management.usage);
    management.valid = management.status == PO64_OK;
    if (management.valid) {
        management.status = s133_reverse_management_policy(&management.review, &management.mode);
        management.valid = management.status == PO64_OK;
    }
    if (management.valid) management_read_entry();
}

static void management_tick(void)
{
    if (!management_foreground() || close133_waiting) {
        management.restore_presented = false;
        if (management.cleaning || management.confirm || management.policy_confirm ||
            management.recovery_confirm || management.request) {
            management_cancel_recovery();
            management.cleaning = management.confirm = management.presented = management.policy_confirm = false;
            management.request = MANAGEMENT_IDLE;
            management.valid = false;
            management.has_entry = false;
            shell_refreshed = true;
        }
        return;
    }
    const enum management_request request = management.request;
    management.request = MANAGEMENT_IDLE;
    if (request == MANAGEMENT_REFRESH) {
#ifdef STYLEOS_REVERSE_ACCEPTANCE
        /* An explicit refresh of an already reviewed WEEK policy drives
         * at most one step in this test build. Opening the panel is read-only. */
        if (management.valid && management.mode == REVERSE_RETENTION_WEEK) {
            extern void reverse_acceptance_weekly_step(enum reverse_retention_mode);
            reverse_acceptance_weekly_step(management.mode);
        }
#endif
        management.offset = 0;
        management_refresh();
    } else if (request == MANAGEMENT_ENTRY && management.valid) {
        management_read_entry();
    } else if (request == MANAGEMENT_POLICY && management.valid) {
        management.status = s133_reverse_management_set_policy(&management.review,
            management.mode, management.desired, true);
        management.valid = management.has_entry = false;
        if (management.status == PO64_OK) {
#ifdef STYLEOS_REVERSE_ACCEPTANCE
            /* The disposable guest checks the real worker, not a mock policy.
             * Refresh only after the worker has restored the restricted mount. */
            extern void reverse_acceptance_weekly_step(enum reverse_retention_mode);
            if (management.mode == REVERSE_RETENTION_WEEK ||
                management.desired == REVERSE_RETENTION_WEEK) {
                reverse_acceptance_weekly_step(management.desired);
            }
#endif
            management_refresh();
        }
    } else if ((request == MANAGEMENT_RESTORE && management_can_restore()) ||
               (request == MANAGEMENT_RECOVER_AS && management_can_recover())) {
        const enum po64_status result = request == MANAGEMENT_RECOVER_AS
            ? s133_reverse_management_recover_as(&management.review, management.entry.id,
                management.entry.recovery_name, management.entry.recovery_length)
            : s133_reverse_management_restore(&management.review, management.entry.id);
        management.valid = management.has_entry = false;
        management.restore_presented = false;
        management.offset = 0;
        if (result != PO64_UNCERTAIN && result != PO64_CORRUPT) {
            management_refresh();
        } else {
            management.status = result;
        }
        management.restore_status = result;
        management.restore_reported = true;
    } else if (request == MANAGEMENT_CLEAR && management.valid) {
        uint64_t id;
        management.status = s133_reverse_management_clear(&management.review, true, &id);
        management.valid = management.has_entry = false;
        if (management.status == PO64_OK) {
            management.cleanup_id = id;
            management.cleaning = true;
            management.offset = 0;
            management_refresh();
        }
    } else if (request == MANAGEMENT_RESUME && management.valid &&
               management.usage.cleanup_records && management.review.clear_id) {
        management.cleanup_id = management.review.clear_id;
        management.cleaning = true;
    } else if (management.cleaning) {
        if (!management.valid || management.review.clear_id != management.cleanup_id ||
            !management.usage.cleanup_records) {
            management.cleaning = false;
        } else {
            uint64_t released;
            management.status = s133_reverse_management_clear_step(&management.review, &released);
            management.valid = management.has_entry = false;
            if (management.status == PO64_OK) {
                management_refresh();
                if (!management.valid || !management.usage.cleanup_records)
                    management.cleaning = false;
            } else {
                management.cleaning = false;
            }
        }
    } else {
        return;
    }
    shell_refreshed = true;
}

static struct desk_box management_button(struct desk_box b, unsigned index)
{
    if (index == 3)
        return (struct desk_box){b.x + 16, b.y + b.h - 49, b.w - 32, 34};
    const int w = (b.w - 48) / 3;
    return (struct desk_box){b.x + 16 + (int)index * (w + 8),
                             b.y + b.h - 90, w, 34};
}

static struct desk_box management_restore_button(struct desk_box b)
{
    return (struct desk_box){b.x + b.w - 176, b.y + 272, 160, 30};
}

static struct desk_box management_policy_button(struct desk_box b, unsigned index)
{
    const int left = b.x + 150, available = b.w - 166;
    const int w = (available - 12) / 3;
    return (struct desk_box){left + (int)index * (w + 6), b.y + 48, w, 26};
}

static const char *management_phase(enum rev169_phase phase)
{
    switch (phase) {
    case REV169_COMMITTED: return "Выполнено";
    case REV169_UNDONE: return "Отменено";
    case REV169_CANCELLED: return "Не выполнено";
    case REV169_BARRIER: case REV169_CLEAR: case REV169_EXPIRE: return "Без отмены";
    default: return "Требуется проверка";
    }
}

/* One decimal representation for rendered totals and numeric evidence.
 * Management depends on the shell's string output, not the task panel. */
static void management_decimal(char buf[24], uint64_t value)
{
    unsigned n = 0;
    do { buf[n++] = (char)('0' + value % 10); value /= 10; } while (value);
    for (unsigned i = 0; i < n / 2; ++i) {
        const char a = buf[i]; buf[i] = buf[n - i - 1]; buf[n - i - 1] = a;
    }
    buf[n] = 0;
}

static void management_number(int x, int y, int right, const char *label, uint64_t value)
{
    char buf[24];
    management_decimal(buf, value);
    const int pos = desk_text(x, y, right, label, MUTED);
    desk_text(pos, y, right, buf, LIGHT);
}

static void management_name(int x, int y, int right, const uint8_t *name, uint16_t count)
{
    char text[SD64_NAME + 1];
    if (count > SD64_NAME) return;
    for (uint16_t i = 0; i < count; ++i) text[i] = (char)name[i];
    text[count] = 0;
    desk_text(x, y, right, text, LIGHT);
}

static void management_draw(struct desk_box b)
{
    const int x = b.x + 16, r = b.x + b.w - 16;
    desk_text(x, b.y + 53, b.x + 146, "Style Reverse", GOLD);
    const char *modes[] = {"Без срока", "7 дней", "Выключено"};
    for (unsigned i = 0; i < 3; ++i) {
        const enum reverse_retention_mode mode = (enum reverse_retention_mode)(i + 1);
        const struct desk_box button = management_policy_button(b, i);
        desk_round(button, PANEL);
        if (management.valid && (mode == management.mode ||
            (management.policy_confirm && mode == management.desired))) desk_outline(button, GOLD);
        desk_text(button.x + 5, button.y + 5, button.x + button.w - 5,
                  modes[i], management.valid && !management.cleaning ? LIGHT : MUTED);
    }
    if (management.valid) {
        management_number(x, b.y + 79, r, "Записей в истории: ", management.usage.history_entries);
        management_number(x, b.y + 103, r, "Сохранённые данные, байт: ", management.usage.retained_bytes);
        management_number(x, b.y + 127, r, "Свободные сектора: ", management.usage.free_sectors);
        management_number(x, b.y + 151, r, "Осталось очистить записей: ", management.usage.cleanup_records);
        if (management.has_entry) {
            const struct reverse_history_display *e = &management.entry;
            const char *kind = e->kind == REVERSE_DISPLAY_DELETE ? "Удаление файла" :
                e->kind == REVERSE_DISPLAY_MOVE ? "Перемещение / переименование" :
                e->kind == REVERSE_DISPLAY_BOUNDARY ? "Действие без отмены" : "Файловая операция";
            management_number(x, b.y + 180, r, "Запись: ", management.offset + 1);
            desk_text(x, b.y + 204, r, kind, GOLD);
            management_name(x, b.y + 228, r, e->before_name, e->before_length);
            if (management.recovery_confirm && management_can_recover())
                management_name(x, b.y + 252, r, e->recovery_name, e->recovery_length);
            else
                management_name(x, b.y + 252, r, e->after_name, e->after_length);
            const char *state = management_phase(e->phase);
            if (e->kind == REVERSE_DISPLAY_DELETE && e->phase == REV169_COMMITTED) {
                switch (e->retained_state) {
                case REVERSE_RETAINED_AVAILABLE: state = "Данные сохранены"; break;
                case REVERSE_RETAINED_NAME_CONFLICT: state = "Имя занято"; break;
                case REVERSE_RETAINED_MISSING: state = "Данных больше нет"; break;
                default: state = "Восстановление недоступно"; break;
                }
            }
            desk_text(x, b.y + 276, b.x + b.w - 184, state, MUTED);
        } else {
            desk_text(x, b.y + 204, r, "История пуста", MUTED);
        }
    } else {
        desk_text(x, b.y + 92, r, management.status == PO64_BUSY ?
            "Завершите текущие файловые операции" :
            management.status == PO64_STALE ? "Данные изменились. Обновите историю." :
            management.status == PO64_UNCERTAIN ? "Состояние не подтверждено" :
            "Обновите историю", MUTED);
    }
    const struct desk_box restore = management_restore_button(b);
    const bool can_recover = management_can_recover();
    const bool can_restore = management_can_restore() || can_recover;
    const char *action = can_recover ? (management.recovery_confirm ? "Подтвердить" : "Другое имя") :
        management.has_entry && management.entry.kind == REVERSE_DISPLAY_MOVE
            ? "Отменить" : "Восстановить";
    desk_round(restore, PANEL);
    if (can_restore) desk_outline(restore, GOLD);
    desk_text(restore.x + 8, restore.y + 6, restore.x + restore.w - 8,
              action, can_restore ? LIGHT : MUTED);
    if (management.recovery_confirm)
        desk_text(x, b.y + b.h - 118, r, "Восстановить под указанным именем?", GOLD);
    else if (management.policy_confirm)
        desk_text(x, b.y + b.h - 118, r,
            management.desired == REVERSE_RETENTION_WEEK ? "Хранить 7 дней? Подтвердить очистку старых данных." :
            management.desired == REVERSE_RETENTION_DISABLED ? "Выключить Reverse? История сохранится." :
            "Хранить историю без ограничения? Подтвердить?", GOLD);
    else if (management.confirm)
        desk_text(x, b.y + b.h - 118, r, "Восстановление очищенных данных невозможно", GOLD);
    else if (management.cleaning)
        desk_text(x, b.y + b.h - 118, r, "Очистка подтверждённых данных...", GOLD);
    else if (management.restore_reported)
        desk_text(x, b.y + b.h - 118, r,
            management.restore_status == PO64_OK ? "Операция выполнена" :
            management.restore_status == PO64_STALE ? "Имя занято или история изменилась. Отказ." :
            management.restore_status == PO64_UNCERTAIN ? "Состояние не подтверждено" :
            "Отмена недоступна", GOLD);
    const char *labels[] = {"Обновить", "Новее", "Старее",
        management.confirm ? "Подтвердить очистку" :
        management.cleaning ? "Остановить очистку" :
        management.usage.cleanup_records ? "Продолжить очистку" : "Очистить историю и данные"};
    for (unsigned i = 0; i < 4; ++i) {
        struct desk_box button = management_button(b, i);
        const bool enabled = i == 0 ? !management.cleaning :
            i == 1 ? management.valid && management.offset && !management.cleaning :
            i == 2 ? management.valid && management.offset + 1 < management.usage.history_entries && !management.cleaning :
            management.cleaning || (management.valid &&
                (management.usage.history_entries || management.usage.cleanup_records));
        desk_round(button, PANEL);
        if (enabled && i == 3) desk_outline(button, GOLD);
        desk_text(button.x + 8, button.y + 8, button.x + button.w - 8,
                  labels[i], enabled ? LIGHT : MUTED);
    }
}

static void management_click(int x, int y)
{
    const struct desk_box b = win[MANAGEMENT].box;
    if (contains(management_restore_button(b), x, y)) {
        if (management.request != MANAGEMENT_IDLE) return;
        if (management.restore_presented && management_can_recover()) {
            if (management.recovery_confirm && management.recovery_presented)
                management_queue(MANAGEMENT_RECOVER_AS);
            else if (!management.recovery_confirm) {
                management.recovery_confirm = true;
                management.recovery_presented = false;
                management.restore_reported = false;
                shell_refreshed = true;
            }
        } else if (management.restore_presented && management_can_restore())
            management_queue(MANAGEMENT_RESTORE);
        return;
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (!contains(management_policy_button(b, i), x, y)) continue;
        if (!management.valid || management.cleaning || management.request != MANAGEMENT_IDLE) return;
        management.restore_presented = management.restore_reported = false;
        management_cancel_recovery();
        const enum reverse_retention_mode desired = (enum reverse_retention_mode)(i + 1);
        if (desired == management.mode) {
            management.policy_confirm = management.presented = false;
        } else if (management.policy_confirm && management.presented &&
                   management.desired == desired) {
            management_queue(MANAGEMENT_POLICY);
        } else {
            management.desired = desired;
            management.confirm = management.presented = false;
            management.policy_confirm = true;
        }
        shell_refreshed = true;
        return;
    }
    for (unsigned i = 0; i < 4; ++i) {
        if (!contains(management_button(b, i), x, y)) continue;
        management.restore_presented = management.restore_reported = false;
        management_cancel_recovery();
        if (i == 0) management_queue(MANAGEMENT_REFRESH);
        else if (i == 1 && management.valid && management.offset && !management.cleaning) {
            --management.offset; management_queue(MANAGEMENT_ENTRY);
        } else if (i == 2 && management.valid && !management.cleaning &&
                   management.offset + 1 < management.usage.history_entries) {
            ++management.offset; management_queue(MANAGEMENT_ENTRY);
        } else if (i == 3) {
            if (management.cleaning) {
                management.cleaning = false;
            } else if (management.valid && management.usage.cleanup_records) {
                management_queue(MANAGEMENT_RESUME);
            } else if (management.valid && management.usage.history_entries) {
                if (management.confirm && management.presented)
                    management_queue(MANAGEMENT_CLEAR);
                else { management.confirm = true; management.policy_confirm = management.presented = false; }
            }
        }
        shell_refreshed = true;
        return;
    }
}

static bool management_key(unsigned key, unsigned mods)
{
    if (mods) return false;
    if (key == 1) {
        management_cancel_recovery();
        management.restore_presented = management.restore_reported = false;
        management.confirm = management.presented = management.cleaning = management.policy_confirm = false;
        management.request = MANAGEMENT_IDLE;
        shell_refreshed = true;
        return true;
    }
    if (key == 0x3f) { management_queue(MANAGEMENT_REFRESH); return true; }
    if (key == 0x1c && management.recovery_confirm && management.recovery_presented &&
        management_can_recover()) {
        management_queue(MANAGEMENT_RECOVER_AS); return true;
    }
    if (key == 0x1c && management.policy_confirm && management.presented) {
        management_queue(MANAGEMENT_POLICY); return true;
    }
    if (key == 0x1c && management.confirm && management.presented) {
        management_queue(MANAGEMENT_CLEAR); return true;
    }
    return false;
}

static void management_field(const char *key, uint64_t value)
{
    char buf[24];
    management_decimal(buf, value);
    arch_puts(key);
    arch_puts(buf);
}

static void management_presented(size_t writes, bool full)
{
    if (!management_foreground() || !full ||
        writes != (size_t)width * (size_t)height) return;
    if (management.confirm || management.policy_confirm) management.presented = true;
    management.restore_presented = management_can_restore() || management_can_recover();
    management.recovery_presented = management.recovery_confirm && management_can_recover();
    if (management.recovery_presented)
        arch_puts("STYLEOS MANAGEMENT256 RECOVERY READY\n");
    /* Numeric evidence from an actual completed frame in either build.
     * No file names, protected paths or account identifiers. */
    arch_puts("STYLEOS MANAGEMENT221 FRAME");
    management_field(" valid=", management.valid);
    management_field(" status=", management.status);
    management_field(" history=", management.valid ? management.usage.history_entries : 0);
    management_field(" retained=", management.valid ? management.usage.retained_bytes : 0);
    management_field(" remaining=", management.valid ? management.usage.cleanup_records : 0);
    management_field(" clear=", management.valid ? management.review.clear_id : 0);
    management_field(" confirm=", management.confirm);
    management_field(" cleaning=", management.cleaning);
    management_field(" entry=", management.has_entry);
    management_field(" kind=", management.has_entry ? management.entry.kind : 0);
    arch_puts("\n");
    /* Keep the established frame schema intact. The policy evidence is
     * independent and emitted only after actual foreground presentation. */
    arch_puts("STYLEOS MANAGEMENT239 STORAGE");
    management_field(" valid=", management.valid);
    management_field(" free=", management.valid ? management.usage.free_sectors : 0);
    arch_puts("\n");
    arch_puts("STYLEOS MANAGEMENT231 POLICY");
    management_field(" valid=", management.valid);
    management_field(" mode=", management.valid ? management.mode : 0);
    management_field(" confirm=", management.policy_confirm);
    management_field(" desired=", management.policy_confirm ? management.desired : 0);
    arch_puts("\n");
    if (management.restore_reported) {
        arch_puts("STYLEOS MANAGEMENT242 RESTORE");
        management_field(" status=", management.restore_status);
        management_field(" retained=", management.valid ? management.usage.retained_bytes : 0);
        arch_puts("\n");
    }
}
