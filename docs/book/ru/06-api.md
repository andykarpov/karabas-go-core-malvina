# Справочник API

Здесь — все функции библиотек ОС, по библиотекам и группам. Подписи взяты из файлов `sdk/os/lib/<имя>.def`, по
которым собирается сама ОС; проверка книги следит, чтобы ни одна функция не пропала и ни одна подпись не
разошлась. Структуры и константы описаны в заголовках `sdk/os/include/os/<имя>_types.h`; программа подключает
заголовок библиотеки — `exec.h`, `dos.h`, `gfx.h`, `wm.h`, `ui.h`, `snd.h`, `locale.h`, `net.h`, `tls.h` — их
делает SDK.

## Общие правила

- **Результат.** `>= 0` — успех (значение или 0), `< 0` — ошибка `MV_E*`. Коды ошибок — минус `errno` picolibc, так
  что `MV_ENOENT` = `-ENOENT`. Функции, которые отдают указатель, при ошибке отдают NULL; где в описании сказано «NULL и `errno`», причина — в `errno`.
- **Время ожидания** — `timeout_us` в микросекундах; `MV_FOREVER` — без предела. Ожидание, прерванное Ctrl+C,
  кончается `MV_EINTR`.
- **Время.** От запуска машины — микросекунды (`uint64_t`); по часам — секунды с 1970-01-01 UTC (`int64_t`).
- **Строки** — UTF-8 с нулём в конце; размеры — в байтах, если в имени не сказано иное.
- **Структуры.** Расширяемая структура начинается с `uint32_t size` — его ставит программа: `s.size = sizeof s`.
  Структуры передаются только указателем.
- **Владелец.** Всё, что выдала функция (память, окно, поток, порт, сокет), принадлежит задаче или процессу и
  освобождается, когда тот кончается.

| ошибка | значит |
|---|---|
| `MV_EPERM`, `MV_EACCES` | нельзя: не владелец, системный объект, только для чтения |
| `MV_ENOENT`, `MV_ESRCH` | нет такого файла или имени; нет такой задачи |
| `MV_EINVAL`, `MV_EBADF`, `MV_EFAULT` | неверный аргумент, дескриптор или указатель |
| `MV_ENOMEM`, `MV_ENOSPC` | нет памяти; нет места на томе |
| `MV_EBUSY`, `MV_EAGAIN` | занято (слой, спрайт, том); ничего не готово (`MV_O_NONBLOCK`) |
| `MV_EINTR`, `MV_ETIMEDOUT` | ожидание прервано; время вышло |
| `MV_EIO`, `MV_ENOMEDIUM`, `MV_ESTALE` | ошибка устройства; нет карты; носитель сменили под открытым файлом |
| `MV_ENOSYS`, `MV_ENODEV` | нет в этой версии ОС или служба не запущена; нет такого модуля на плате |
| `MV_ENOEXEC`, `MV_ELIBBAD` | не программа MVX2; нужной библиотеки нет или она слишком старая |
| `MV_ENETDOWN`, `MV_EHOSTUNREACH`, `MV_ECONNREFUSED`, `MV_ECONNRESET` | нет сети; адрес недостижим; отказ; связь оборвалась |
| `MV_EPROTO` | TLS не удался: почему — в `mv_tls_info` |

## exec — задачи, память, сигналы

Библиотека 1: всё, что связано с задачами, ожиданием и памятью. Слоты, которым нужно ядро, входят в него сами;
программа `TRAP` не использует. Сигналы 0–15 — системные (`MV_SIG_BREAK` — Ctrl+C, `MV_SIG_CHILD`,
`MV_SIG_TIMER`, `MV_SIG_WINDOW`, `MV_SIG_IO`), 16–31 — свои у задачи.

<!-- api: exec -->

**Система**

`void mv_os_info(struct mv_os_info *info)`
:   Сведения о системе: имя, версия и сборка, частота процессора, флаги загрузки; заполняет `info->size` байт.

**Задачи**

`mv_tid_t mv_task_spawn(const struct mv_spawn *sp)`
:   Новая задача (поток) этого процесса: вход, аргумент, стек, приоритет. Ответ — номер задачи или `MV_ENOMEM`.

`mv_tid_t mv_task_self(void)`
:   Номер вызывающей задачи.

`void mv_task_exit(int32_t code)`
:   Кончает вызывающую задачу с кодом; не возвращается. Первая задача процесса кончает весь процесс.

`mv_err_t mv_task_wait(mv_tid_t t, int32_t *code, uint32_t timeout_us)`
:   Ждёт конца задачи своего процесса и отдаёт её код; `MV_ETIMEDOUT`.

`mv_err_t mv_task_kill(mv_tid_t id)`
:   Снимает задачу, а у процесса — всё целиком; системные задачи снять нельзя (`MV_EPERM`).

`mv_err_t mv_task_info(mv_tid_t id, struct mv_task_info *info)`
:   Сведения о задаче: имя, процесс, состояние, приоритет, размер стека и сколько занято, время процессора, её SRAM и видеопамять, код выхода и место сбоя; `id` 0 — о себе.

`int32_t mv_task_list(uint32_t *ids, uint32_t max)`
:   Номера всех задач в `ids` (до `max`); ответ — сколько их всего.

`mv_err_t mv_task_priority(mv_tid_t t, int32_t priority)`
:   Новый приоритет задачи.

**Планирование и время**

`void mv_yield(void)`
:   Отдаёт процессор задачам того же приоритета.

`mv_err_t mv_sleep_us(uint32_t us)`
:   Спит `us` микросекунд; `MV_EINTR`, если пришёл `MV_SIG_BREAK` (Ctrl+C).

`uint64_t mv_time_us(void)`
:   Микросекунды с запуска машины.

`void mv_forbid(void)`
:   Запрещает переключение задач до `mv_permit` (вложенно); прерывания идут. Только для коротких мест.

`void mv_permit(void)`
:   Снимает один `mv_forbid`.

**Сигналы**

`int32_t mv_signal_alloc(void)`
:   Свободный бит сигнала 16–31 вызывающей задачи или `MV_EBUSY`.

`void mv_signal_free(int32_t bit)`
:   Возвращает бит сигнала.

`mv_err_t mv_signal(mv_tid_t t, uint32_t mask)`
:   Посылает задаче сигналы `mask`; можно и из обработчика прерывания драйвера. `MV_ESRCH` — нет такой задачи.

`uint32_t mv_wait(uint32_t mask, uint32_t timeout_us)`
:   Ждёт любой из сигналов `mask` не дольше `timeout_us` (`MV_FOREVER` — без предела). Ответ — пришедшие биты (они сбрасываются), 0 — время вышло.

`uint32_t mv_signal_check(uint32_t mask)`
:   То же без ожидания: какие из сигналов `mask` уже пришли (сбрасывает их).

**Порты сообщений**

`mv_port_t *mv_port_create(const char *name)`
:   Порт: очередь сообщений и бит сигнала её владельца. `name` NULL — личный, иначе уникальное публичное имя.

`void mv_port_delete(mv_port_t *p)`
:   Удаляет порт; сообщения в нём уходят в их порты ответа.

`mv_port_t *mv_port_find(const char *name)`
:   Публичный порт по имени или NULL; если порт может исчезнуть, звать внутри `mv_forbid` / `mv_permit`.

`uint32_t mv_port_signal(mv_port_t *p)`
:   Маска сигнала порта — её ждут `mv_wait` вместе с другими.

`void mv_msg_put(mv_port_t *p, struct mv_msg *m)`
:   Кладёт сообщение в порт и будит его владельца; не ждёт. Память сообщения остаётся у отправителя.

`struct mv_msg *mv_msg_get(mv_port_t *p)`
:   Берёт сообщение из порта, NULL — пусто.

`void mv_msg_reply(struct mv_msg *m)`
:   Возвращает сообщение в его порт ответа.

`struct mv_msg *mv_msg_wait(mv_port_t *p, uint32_t timeout_us)`
:   Ждёт сообщение в порту; NULL — время вышло или пришёл Ctrl+C.

**Семафоры**

`mv_sem_t *mv_sem_create(void)`
:   Семафор: рекурсивный замок с владельцем; ждущие встают в очередь по приоритету.

`void mv_sem_delete(mv_sem_t *s)`
:   Удаляет семафор.

`mv_err_t mv_sem_obtain(mv_sem_t *s, uint32_t timeout_us)`
:   Берёт семафор, ожидая не дольше `timeout_us`; `MV_ETIMEDOUT`.

`mv_err_t mv_sem_try(mv_sem_t *s)`
:   Берёт семафор без ожидания; `MV_EBUSY`, если он у другой задачи.

`void mv_sem_release(mv_sem_t *s)`
:   Отпускает семафор.

**Память**

`void *mv_alloc(uint32_t size, uint32_t flags)`
:   Блок SRAM; флаги `MV_MEM_*`: обнулить, системный, выровнять по 16, принадлежит процессу. Владелец — вызывающая задача. NULL — памяти нет.

`void mv_free(void *p)`
:   Освобождает блок; NULL можно.

`void *mv_realloc(void *p, uint32_t size)`
:   Меняет размер блока, сохраняя содержимое.

`mv_err_t mv_mem_give(void *p, mv_tid_t to)`
:   Передаёт блок другой задаче (например, данные сообщения); `to` 0 — системе.

`void mv_mem_info(struct mv_mem_info *info)`
:   Сведения о памяти: всего, свободно, наибольший кусок — SRAM и видеопамять.

`uint32_t mv_vram_alloc(uint32_t size, uint32_t flags)`
:   Кусок видеопамяти (байтовый адрес 0…1FFFFFF): `MV_VRAM_SURFACE`, `MV_VRAM_SHARED` (системный, навсегда), `MV_VRAM_PROCESS`. `0xFFFFFFFF` — памяти нет.

`void mv_vram_free(uint32_t addr)`
:   Освобождает кусок видеопамяти.

**Библиотеки по требованию**

`mv_lib_t *mv_lib_open(const char *name, uint32_t slots)`
:   Открывает библиотеку `<name>.lib` (грузит, если нужно), в которой не меньше `slots` слотов; NULL — нет или слишком старая.

`void *mv_lib_slot(mv_lib_t *l, uint32_t slot)`
:   Адрес функции в слоте открытой библиотеки.

`void mv_lib_close(mv_lib_t *l)`
:   Закрывает библиотеку; ненужная выгружается.

**Таймеры**

`int32_t mv_timer_start(uint32_t us, uint32_t repeat_us, uint32_t mask)`
:   Таймер: через `us` пошлёт задаче сигнал `MV_SIG_TIMER` (или `mask`), а с `repeat_us` — повторяет. Ответ — номер таймера.

`void mv_timer_stop(int32_t id)`
:   Останавливает таймер.

**Поддержка libc**

`int32_t *__mv_errno(void)`
:   Адрес `errno` вызывающей задачи (его использует libc; программы пишут просто `errno`).

**Часы**

`int64_t mv_clock(void)`
:   Время по часам машины: секунды с 1970 года, UTC.

`mv_err_t mv_clock_set(int64_t t)`
:   Ставит часы машины, а с ними часы платы; годы 2000–2099, иначе `MV_EINVAL`.

**Процессы**

`void mv_proc_exit(int32_t code)`
:   Кончает весь процесс с этим кодом (так работает `exit()` libc); не возвращается.

`void **__mv_proc_libc(void)`
:   Адрес указателя на состояние libc процесса (для libc; NULL, пока libc его не поставила).

`int32_t mv_proc_path(mv_tid_t p, char *buf, uint32_t n)`
:   Полный путь файла запущенной программы и его длина; `MV_ESRCH` — не процесс, `MV_EINVAL` — не влезает.

`uint32_t mv_entropy(void *buf, uint32_t n)`
:   До 32 байт сырой энтропии (времена прерываний) для зерна генератора; ответ — сколько прерываний в неё вошло. Неравномерна: хэшировать.

`mv_err_t mv_proc_cpu(mv_tid_t p, uint64_t *us)`
:   Время процессора процесса со всеми его задачами, и кончившимися тоже, в микросекундах; `p` 0 — свой.

`mv_err_t mv_hw_info(struct mv_hw_info *i)`
:   Плата и её ядро: `features` — что есть (`MV_HW_JOY`, `MV_HW_MIDI`, `MV_HW_SER`, `MV_HW_MATRIX`, `MV_HW_BTN`, `MV_HW_RELOAD`, `MV_HW_PC`; на старом ядре 0), `board` — 1 Karabas Go, 2 Mini, 3 Mini G, 0 — неизвестно, `build` — номер сборки ядра.

Пример — команда `ps`: список задач, их память и время процессора (`mv_task_list`, `mv_task_info`). `outs`, `outf`
и `cmd_opts` — из `cmd.h`, общих помощников команд оболочки, а не из API.

<!-- file: sdk/apps/cmd/ps.c -->
```c
/* ps [-t]: the processes - id, memory (SRAM of all its tasks), time on the CPU, the number of tasks, the
 * name (correction 58); -t: every task - its id, its process, state, priority, stack used / size, name */
#include <string.h>
#include "cmd.h"
#include "exec.h"

#define MAXT 128
static struct mv_task_info inf[MAXT];

static const char *state(int s)
{
	return s == MV_TASK_RUNNING ? "run" : s == MV_TASK_READY ? "ready" : s == MV_TASK_WAITING ? "wait" : "done";
}

int main(int argc, char **argv)
{
	cmd_name = "ps";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "t", "ps [-t]", on, val);
	if (i != argc) cmd_usage("ps [-t]");
	uint32_t ids[MAXT];
	int32_t n = mv_task_list(ids, MAXT), k = 0;
	if (n > MAXT) n = MAXT;
	for (int32_t j = 0; j < n; j++) {
		memset(&inf[k], 0, sizeof inf[k]);
		inf[k].size = sizeof inf[k];
		if (mv_task_info((mv_tid_t)ids[j], &inf[k]) == 0 && inf[k].state != MV_TASK_DONE) k++;
	}
	if (on['t']) {
		outs("  TID   PID STATE PRI  STACK USED / SIZE  NAME\n");
		for (int j = 0; j < k; j++)
			outf("%5ld %5ld %-5s %3d %10lu / %-6lu %s\n", (long)inf[j].id, (long)inf[j].process, state(inf[j].state),
				inf[j].priority, (unsigned long)inf[j].stack_used, (unsigned long)inf[j].stack_size, inf[j].name);
	} else {
		outs("  PID  MEM KB    CPU s  TASKS  NAME\n");
		for (int j = 0; j < k; j++) {
			if (inf[j].id != inf[j].process) continue;
			uint64_t mem = 0, cpu = 0;
			int tasks = 0;
			for (int m = 0; m < k; m++)
				if (inf[m].process == inf[j].id) { mem += inf[m].mem_bytes; cpu += inf[m].cpu_us; tasks++; }
			uint32_t ms = (uint32_t)(cpu / 1000);
			outf("%5ld %7lu %5lu.%02lu %6d  %s\n", (long)inf[j].id, (unsigned long)((mem + 1023) / 1024),
				(unsigned long)(ms / 1000), (unsigned long)(ms % 1000 / 10), tasks, inf[j].name);
		}
	}
	out_flush();
	return 0;
}
```

## dos — файлы, тома, процессы

Библиотека 2. Дескрипторы принадлежат процессу; 0, 1, 2 — `stdin`, `stdout`, `stderr`. Обычно программа зовёт
libc (`open`, `read`, `printf`), а та — эти функции; напрямую они нужны для томов, слежения за папками, запуска
программ и терминалов.

<!-- api: dos -->

**Файлы**

`int32_t mv_open(const char *path, uint32_t flags, uint32_t mode)`
:   Открывает файл; флаги `MV_O_*` как у POSIX (`MV_O_RDONLY`, `MV_O_CREAT`…). Ответ — дескриптор или `MV_E*`.

`mv_err_t mv_close(int32_t fd)`
:   Закрывает дескриптор.

`int32_t mv_read(int32_t fd, void *buf, uint32_t n)`
:   Читает до `n` байт; ответ — сколько прочитано, 0 — конец файла.

`int32_t mv_write(int32_t fd, const void *buf, uint32_t n)`
:   Пишет `n` байт; ответ — сколько записано.

`mv_err_t mv_seek(int32_t fd, int64_t offset, int32_t whence, int64_t *pos)`
:   Новая позиция (`MV_SEEK_SET`, `_CUR`, `_END`); итог — в `pos`, если не NULL. У канала и терминала — `MV_ESPIPE`.

`mv_err_t mv_fstat(int32_t fd, struct mv_stat *st)`
:   Сведения об открытом файле: размер, время, атрибуты, тип.

`mv_err_t mv_ftruncate(int32_t fd, uint64_t bytes)`
:   Меняет длину открытого файла.

`mv_err_t mv_fsync(int32_t fd)`
:   Дописывает данные файла на носитель.

`int32_t mv_dup(int32_t fd)`
:   Копия дескриптора — наименьший свободный номер.

`int32_t mv_dup2(int32_t fd, int32_t to)`
:   Копия дескриптора с номером `to` (прежний `to` закрывается).

`int32_t mv_fcntl(int32_t fd, int32_t cmd, int32_t arg)`
:   Флаги дескриптора: `F_GETFL` / `F_SETFL` (`MV_O_NONBLOCK`), `F_GETFD` / `F_SETFD`.

`mv_err_t mv_ioctl(int32_t fd, uint32_t cmd, void *arg)`
:   Команда устройству; терминалы — через `mv_tty_*`.

`int32_t mv_poll(struct mv_pollfd *fds, uint32_t n, uint32_t timeout_us)`
:   Ждёт готовности нескольких дескрипторов (файлы, каналы, терминалы, сокеты); ответ — число готовых, 0 — время вышло.

**Имена**

`mv_err_t mv_stat(const char *path, struct mv_stat *st)`
:   Сведения о файле или папке по пути.

`mv_err_t mv_unlink(const char *path)`
:   Удаляет файл.

`mv_err_t mv_rename(const char *from, const char *to)`
:   Переименовывает или переносит в пределах тома; существующий файл заменяется. Между томами — `MV_EXDEV`.

`mv_err_t mv_mkdir(const char *path, uint32_t mode)`
:   Создаёт папку.

`mv_err_t mv_rmdir(const char *path)`
:   Удаляет пустую папку (`MV_ENOTEMPTY`).

`mv_err_t mv_chdir(const char *path)`
:   Текущая папка процесса.

`int32_t mv_getcwd(char *buf, uint32_t size)`
:   Текущая папка в `buf`; ответ — длина, `MV_ERANGE` — не влезает.

`mv_err_t mv_utime(const char *path, int64_t mtime)`
:   Время изменения файла (секунды с 1970 года).

`mv_err_t mv_chattr(const char *path, uint32_t set, uint32_t clear)`
:   Атрибуты FAT: включить `set`, выключить `clear`.

**Папки**

`int32_t mv_opendir(const char *path)`
:   Открывает папку для чтения; ответ — дескриптор.

`mv_err_t mv_readdir(int32_t dd, struct mv_dirent *e)`
:   Следующая запись папки; `MV_ENOENT` — конец.

`mv_err_t mv_rewinddir(int32_t dd)`
:   Снова к первой записи.

**Тома**

`int32_t mv_volumes(uint32_t *ids, uint32_t max)`
:   Номера томов (1 `/disk`, 2 `/sd2`, 3 `/ram`) — с носителем или без; ответ — сколько их.

`mv_err_t mv_volume_info(uint32_t id, struct mv_volume *v)`
:   Сведения о томе: точка монтирования, метка, файловая система, размер и свободное место, флаги, счётчик смен носителя.

`mv_err_t mv_volume_watch(mv_port_t *p, uint32_t type)`
:   Подписка: сообщение типа `type` в порт `p` при каждой смене носителя; `p` NULL — отписаться.

**Процессы**

`int32_t mv_exec(const struct mv_exec *e)`
:   Запускает программу: путь, аргументы, окружение, папка, дескрипторы 0–2, флаги (`MV_EXEC_DETACH`…), приоритет. Ответ — номер нового процесса или ошибка его загрузки.

`mv_err_t mv_proc_wait(mv_tid_t id, int32_t *code, uint32_t timeout_us)`
:   Ждёт конца дочернего процесса (`id` −1 — любого) и отдаёт его код; ответ — номер процесса.

`const char *mv_getenv(const char *name)`
:   Значение переменной окружения процесса или NULL.

`mv_err_t mv_setenv(const char *name, const char *value)`
:   Ставит переменную окружения; `value` NULL — убирает.

`int32_t mv_proc_args(const char *const **argv)`
:   Аргументы процесса (`argv`); ответ — `argc`. Нужна стартовому коду программы.

**Каналы и терминалы**

`mv_err_t mv_pipe(int32_t fd[2])`
:   Канал: `fd[0]` — чтение, `fd[1]` — запись; буфер 4 КБ.

`mv_err_t mv_pty_open(int32_t *master, int32_t *slave)`
:   Псевдотерминал: `master` держит программа-терминал, `slave` отдаётся оболочке.

`mv_err_t mv_tty_get(int32_t fd, struct mv_tty *t)`
:   Настройки терминала: режим `MV_TTY_*` (строка, эхо), размер в знаках, процесс на переднем плане.

`mv_err_t mv_tty_set(int32_t fd, const struct mv_tty *t)`
:   Меняет настройки терминала.

`int32_t mv_isatty(int32_t fd)`
:   1 — дескриптор это терминал, 0 — нет.

**Окружение и слежение за папкой**

`const char *const *mv_environ(void)`
:   Всё окружение процесса — список `"ИМЯ=значение"` с NULL в конце, только для чтения; годен до следующего `mv_setenv`.

`mv_err_t mv_dir_watch(mv_port_t *p, uint32_t type, const char *dir)`
:   Подписка на изменения в папке `dir` (создан, записан, удалён, переименован файл): сообщение типа `type` в порт `p`. Одна папка на порт, не больше 16 подписок (`MV_EBUSY`); свои изменения процесс не получает. `dir` NULL — отписаться.

**Программа вместо системы**

`mv_err_t mv_boot(const char *path)`
:   Запускает программу для голого железа (MVX1) вместо Malvina — так же, как её запустило бы загрузочное ПЗУ. Открытые на запись файлы всех программ сохраняются на диск, система останавливается, вызов не возвращается. Ошибка (`MV_ENOEXEC` — не MVX1 или неверный заголовок, `MV_ENOMEM`, `MV_EIO` и другие) — ничего не изменилось. То, что программы ещё не записали в файлы, пропадает.

`mv_err_t mv_core_reload(void)`
:   Загружает ядро Malvina с карты заново: открытые на запись файлы всех программ сохраняются, машина начинает с нуля. Не возвращается; `MV_ENOSYS` — ядро этого не умеет.

`mv_err_t mv_shutdown(uint32_t how)`
:   Конец работы: файлы, открытые на запись у всех программ, дописываются на диски, и система останавливается. `MV_DOWN_OFF` — экран «Питание можно выключить», любая клавиша запускает Malvina снова; `MV_DOWN_RESTART` — перезагрузка; `MV_DOWN_SAFE` — перезагрузка в безопасный режим. Вызов не возвращается. Файл не удалось дописать — возвращается ошибка, и система работает дальше; с флагом `MV_DOWN_FORCE` она останавливается всё равно. Программы вызов не предупреждает: сначала `mv_close_all` (`wm`).

Порт USB — это файл `/dev/usb`. `mv_open("/dev/usb", MV_O_RDWR, 0)` открывает последовательный порт платы: `mv_read`, `mv_write`, `mv_poll` и `MV_O_NONBLOCK` работают как с каналом. Порт у одного открывшего, второму — `MV_EBUSY`; на старом ядре `MV_ENODEV`. Пока он открыт, отладочная консоль, которая пишет туда же, молчит, и её текст за это время пропадает.

Пример — команда `df`: тома, их размер и свободное место (`mv_volumes`, `mv_volume_info`).

<!-- file: sdk/apps/cmd/df.c -->
```c
/* df: the volumes - where, file system, size, used, free, use in per cent, label. Sizes: K, M, G (1024). */
#include <string.h>
#include "cmd.h"
#include "dos.h"

static void size(uint64_t b)
{
	static const char u[] = "KMGT";
	uint64_t k = (b + 1023) / 1024;
	int i = 0;
	while (k >= 10240 && i < 3) { k = (k + 512) / 1024; i++; }
	if (k >= 1024 && i < 3) {               /* 1.0 to 9.9 of the next unit */
		uint64_t t = (k * 10 + 512) / 1024;
		outf(" %5lu.%lu%c", (unsigned long)(t / 10), (unsigned long)(t % 10), u[i + 1]);
	} else outf(" %7lu%c", (unsigned long)k, u[i]);
}

int main(int argc, char **argv)
{
	cmd_name = "df";
	(void)argv;
	if (argc > 1) cmd_usage("df");
	uint32_t ids[16];
	int32_t n = mv_volumes(ids, 16);
	if (n > 16) n = 16;
	outs("VOLUME FS         SIZE     USED     FREE USE%  LABEL\n");
	for (int32_t i = 0; i < n; i++) {
		struct mv_volume v;
		memset(&v, 0, sizeof v);
		v.size = sizeof v;
		mv_err_t r = mv_volume_info(ids[i], &v);
		if (r < 0 || !v.total_bytes) {
			outf("%-6s %-6s        -        -        -    -  %s\n", v.mount[0] ? v.mount : "?", "-", r < 0 ? cmd_strerror((int)-r) : "no medium");
			continue;
		}
		uint64_t used = v.total_bytes - v.free_bytes;
		outf("%-6s %-6s", v.mount, v.fs[0] ? v.fs : "-");   /* /ram before its first use: no file system yet */
		size(v.total_bytes);
		size(used);
		size(v.free_bytes);
		outf(" %3lu%%  %s\n", (unsigned long)((used * 100 + v.total_bytes - 1) / v.total_bytes), v.label);
	}
	out_flush();
	return 0;
}
```

## gfx — поверхности, блиттер, шрифты

Библиотека 3. Координаты — в точках, со знаком; всё обрезается по поверхности и её прямоугольнику отсечения. Цвет
`mv_color_t` — `0xAARRGGBB`. Операции блиттера идут без процессора: `mv_sync` дожидается их, прежде чем
показать результат.

<!-- api: gfx -->

**Поверхности**

`mv_surface_t *mv_surface_new(uint32_t w, uint32_t h, uint32_t format, uint32_t flags)`
:   Поверхность в видеопамяти `w`×`h` в формате `MV_FMT_*` (RGB565, CLUT8, ARGB4444, A4). NULL — нет видеопамяти.

`void mv_surface_free(mv_surface_t *s)`
:   Освобождает поверхность, созданную этим процессом (поверхность окна принадлежит серверу).

`mv_err_t mv_surface_info(mv_surface_t *s, struct mv_surface_info *info)`
:   Размеры, формат, шаг строки, адрес в видеопамяти.

`void *mv_surface_lock(mv_surface_t *s)`
:   Указатель процессора на левую верхнюю точку для рисования вручную; дожидается блиттера. Держать недолго.

`void mv_surface_unlock(mv_surface_t *s)`
:   Отпускает указатель `mv_surface_lock`.

`void mv_clip(mv_surface_t *s, const mv_rect_t *r)`
:   Прямоугольник отсечения поверхности; NULL — вся.

**Блиттер**

`void mv_fill(mv_surface_t *s, const mv_rect_t *r, mv_color_t c)`
:   Заливает прямоугольник цветом; при альфе меньше 255 — смешивает.

`void mv_gradient(mv_surface_t *s, const mv_rect_t *r, mv_color_t top, mv_color_t bottom)`
:   Вертикальный градиент от `top` к `bottom` с дизерингом.

`void mv_copy(mv_surface_t *dst, int32_t x, int32_t y, mv_surface_t *src, const mv_rect_t *from)`
:   Копирует часть RGB565-поверхности в точку `x`, `y` другой (или той же: перекрытие можно).

`void mv_copy_key(mv_surface_t *dst, int32_t x, int32_t y, mv_surface_t *src, const mv_rect_t *from, uint32_t key)`
:   То же, пропуская точки цвета `key`.

`void mv_blend(mv_surface_t *dst, int32_t x, int32_t y, mv_surface_t *src, const mv_rect_t *from)`
:   Накладывает ARGB4444-источник по его прозрачности.

`void mv_mask(mv_surface_t *dst, int32_t x, int32_t y, mv_surface_t *src, const mv_rect_t *from, mv_color_t c)`
:   Красит цветом `c` через маску A4 (так рисуется сглаженный текст).

`void mv_sync(void)`
:   Ждёт, пока блиттер закончит всё, что начала эта задача.

**Рисование процессором**

`void mv_line(mv_surface_t *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, mv_color_t c)`
:   Линия в 1 точку.

`void mv_frame(mv_surface_t *s, const mv_rect_t *r, mv_color_t c)`
:   Рамка в 1 точку по краю прямоугольника.

`void mv_plot(mv_surface_t *s, int32_t x, int32_t y, mv_color_t c)`
:   Одна точка.

`mv_err_t mv_put(mv_surface_t *dst, int32_t x, int32_t y, const void *pixels, uint32_t w, uint32_t h, uint32_t stride, uint32_t format)`
:   Кладёт картинку из SRAM в поверхность (с переводом формата).

`mv_err_t mv_get(mv_surface_t *src, const mv_rect_t *r, void *pixels, uint32_t stride)`
:   Копирует часть поверхности в SRAM, в её формате.

**Шрифты**

`mv_font_t *mv_font_open(const char *name, uint32_t px, uint32_t flags)`
:   Шрифт из `/System/Fonts` по имени, размеру и флагам (`MV_FONT_BOLD`); NULL вместо имени — системный. Берётся ближайший размер.

`void mv_font_close(mv_font_t *f)`
:   Закрывает шрифт (глифы остаются в общем кэше).

`void mv_font_metrics(mv_font_t *f, struct mv_font_metrics *m)`
:   Подъём и спуск, высота строки, ширина самого широкого знака, открытый размер и начертание.

`int32_t mv_text(mv_surface_t *s, mv_font_t *f, int32_t x, int32_t y, const char *utf8, int32_t bytes, mv_color_t c)`
:   Пишет строку UTF-8 (`bytes` −1 — до нуля), `y` — базовая линия; ответ — ширина написанного.

`int32_t mv_text_width(mv_font_t *f, const char *utf8, int32_t bytes)`
:   Ширина строки в точках.

`int32_t mv_text_fit(mv_font_t *f, const char *utf8, int32_t bytes, int32_t width)`
:   Сколько байт целых символов влезает в ширину `width`.

**Картинки**

`mv_surface_t *mv_image_load(const char *path, uint32_t format)`
:   Читает BMP, PNG или JPEG в новую поверхность формата `format`; больше 2047 точек — уменьшает. NULL и `errno`.

`mv_err_t mv_image_save(mv_surface_t *s, const char *path)`
:   Пишет поверхность в PNG (RGB565 → RGB, ARGB4444 → RGBA); при ошибке файла не остаётся.

`mv_err_t mv_image_info(const char *path, struct mv_image_info *info)`
:   Вид и размер картинки по заголовку, не читая её.

`mv_surface_t *mv_image_load_ex(const struct mv_image_load *how)`
:   Чтение с уменьшением до `max_w`×`max_h` и обратным вызовом после каждой полосы строк (для полосы хода).

## wm — окна и события

Библиотека 4. Окно принадлежит процессу, который его открыл. Программа рисует в поверхность окна и зовёт
`mv_win_update`; события всех её окон приходят в одну очередь задачи, а сигнал `MV_SIG_WINDOW` говорит, что там
что-то есть (для `mv_wait` вместе с другими битами).

<!-- api: wm -->

**Окна**

`mv_win_t *mv_win_open(const struct mv_win_new *n)`
:   Открывает окно: заголовок, место (`MV_WIN_CENTER` — по центру), размер содержимого, флаги `MV_WIN_*`, формат, прозрачность, наименьший размер. NULL и `errno`; `MV_EBUSY` — нет свободного слоя, когда он нужен. С флагом `MV_WIN_VISIBILITY` окну приходит `MV_EV_VISIBLE`: `key` 0 — его не видно (свёрнуто или целиком закрыто), рисовать незачем; 1 — снова видно, пора дорисовать. Старая система таких событий не шлёт: считайте окно видимым, пока не пришёл 0.

`void mv_win_close(mv_win_t *w)`
:   Закрывает окно.

`mv_surface_t *mv_win_surface(mv_win_t *w)`
:   Поверхность содержимого окна: рисовать в неё, затем `mv_win_update`.

`void mv_win_update(mv_win_t *w, const mv_rect_t *r)`
:   Показывает изменённую часть окна (NULL — всё).

`mv_err_t mv_win_move(mv_win_t *w, int32_t x, int32_t y)`
:   Двигает окно.

`mv_err_t mv_win_resize(mv_win_t *w, int32_t width, int32_t height)`
:   Меняет размер содержимого; придёт `MV_EV_RESIZE`.

`mv_err_t mv_win_show(mv_win_t *w, int32_t show)`
:   0 — скрыть, 1 — показать, 2 — показать и дать фокус.

`mv_err_t mv_win_title(mv_win_t *w, const char *title)`
:   Новый заголовок.

`mv_err_t mv_win_rect(mv_win_t *w, mv_rect_t *content, mv_rect_t *outer)`
:   Прямоугольники содержимого и всего окна в координатах экрана; любой может быть NULL.

`mv_err_t mv_win_alpha(mv_win_t *w, uint32_t alpha)`
:   Прозрачность окна 0–255.

`mv_err_t mv_win_palette(mv_win_t *w, uint32_t first, uint32_t n, const mv_color_t *colors)`
:   Палитра окна CLUT8; железо показывает палитру окна в фокусе.

**События**

`int32_t mv_event(struct mv_event *e, uint32_t timeout_us)`
:   Следующее событие задачи (клавиша, мышь, меню, размер, закрытие…) с ожиданием; 1 — есть, 0 — время вышло, `MV_EINTR`.

`int32_t mv_event_peek(struct mv_event *e)`
:   Подсмотреть следующее событие, не забирая; 1 / 0.

`uint32_t mv_key_down(uint32_t key)`
:   1, если клавиша HID зажата сейчас.

`uint32_t mv_mods(void)`
:   Нажатые Shift, Ctrl, Alt (`MV_MOD_*`).

**Курсор**

`mv_err_t mv_win_cursor(mv_win_t *w, uint32_t shape)`
:   Вид курсора над окном: `MV_CURSOR_*` (стрелка, текст, ожидание, рука, размеры…).

`mv_err_t mv_win_cursor_image(mv_win_t *w, mv_surface_t *argb4444_32x32, int32_t hot_x, int32_t hot_y)`
:   Свой курсор: картинка ARGB4444 32×32 и горячая точка.

**Экран**

`void mv_screen_info(struct mv_screen_info *i)`
:   Размер и частота экрана, аппаратные слои и спрайты (всего и свободных), рабочая область — экран без панели.

`mv_err_t mv_screen_mode(uint32_t w, uint32_t h)`
:   Режим экрана (системная настройка); всем окнам придёт `MV_EV_SCREEN`.

**Спрайты**

`int32_t mv_sprite_get(void)`
:   Свободный спрайт 1–3 (0 — курсор) или `MV_EBUSY`.

`void mv_sprite_free(int32_t id)`
:   Возвращает спрайт.

`mv_err_t mv_sprite_set(int32_t id, mv_surface_t *argb4444_32x32, int32_t x, int32_t y, int32_t show)`
:   Картинка ARGB4444 32×32, место и видимость спрайта.

**Буфер обмена**

`mv_err_t mv_clip_put(const char *type, const void *data, uint32_t bytes)`
:   Кладёт в буфер одну запись типа `type` (`"text/plain;charset=utf-8"`, `"image/png"`), до 64 КБ; прежняя заменяется.

`int32_t mv_clip_get(const char *type, void *buf, uint32_t size)`
:   Читает запись типа `type`; ответ — её длина (может быть больше `size`), `MV_ENOENT` — нет или другой тип.

**Меню**

`mv_err_t mv_win_menu(mv_win_t *w, const struct mv_menu_item *items, uint32_t n)`
:   Меню окна в верхней строке (копируется); выбор приходит событием `MV_EV_MENU` с номером пункта. NULL — без меню.

`mv_err_t mv_win_menu_state(mv_win_t *w, uint32_t id, uint32_t flags)`
:   Пункт меню выключен (`MV_MENU_OFF`) или отмечен (`MV_MENU_CHECKED`).

`mv_err_t mv_menu_popup(mv_win_t *w, const struct mv_menu_item *items, uint32_t n, int32_t x, int32_t y)`
:   Контекстное меню в точке содержимого окна; `MV_EBUSY` — одно уже открыто.

**Открыть в работающей программе**

`mv_err_t mv_win_opens(mv_win_t *w, int32_t on)`
:   Окно принимает `MV_EV_OPEN` за свою программу (у программы одно такое окно — последнее включённое).

`int32_t mv_app_open(const char *path, const char *arg)`
:   Передать аргумент программе `path`: если она запущена, её окну придёт `MV_EV_OPEN`, оно поднимется и получит фокус; иначе программа запустится с этим аргументом. Ответ — номер процесса.

**Снимок экрана**

`mv_err_t mv_screen_grab(mv_surface_t *dst, int32_t x, int32_t y, const mv_rect_t *r, uint32_t flags)`
:   Экран в прямоугольнике `r` (NULL — весь) в RGB565-поверхность: стол, окна с тенями, меню; окна вызывающего — нет; `MV_GRAB_CURSOR` — с курсором.

`mv_err_t mv_win_at(int32_t x, int32_t y, mv_rect_t *outer, char *name, uint32_t size)`
:   Верхнее чужое окно в точке экрана: его прямоугольник и имя программы; `MV_ENOENT` — нет.

**Во весь экран**

`mv_err_t mv_win_fullscreen(mv_win_t *w, int32_t on)`
:   1 — окно на весь экран без рамки, 0 — обратно; придёт `MV_EV_RESIZE`. Диалогу — `MV_EINVAL`.

**Имя программы**

`mv_err_t mv_app_name(const char *name)`
:   Имя программы в верхней строке, Dock и Alt+Tab вместо имени файла (до 63 байт); NULL или `""` — снова имя файла. `MV_EBUSY` — уже 8 программ с именами.

**Геймпады и LED-матрица**

`uint32_t mv_joy(uint32_t port)`
:   Что нажато сейчас: биты `MV_JOY_ON` (подключён), `MV_JOY_UP`, `DOWN`, `LEFT`, `RIGHT`, `START`, `A`, `B`, `C`, `X`, `Y`, `Z`, `MODE`. Порты 0 и 1 — геймпады, `MV_JOY_PANEL` — кнопки: биты 0, 1 на плате, 2–5 на матрице. Нет геймпада или ядро старое — 0. Об изменении окно в фокусе узнаёт из события `MV_EV_JOY`: `key` — порт, `buttons` — новое состояние. Клавиш геймпад не нажимает.

`mv_err_t mv_matrix(const uint8_t *px, uint32_t bright)`
:   Картинка на LED-матрицу: 16×8 байт строками, `MV_LED_OFF`, `RED`, `YELLOW`, `GREEN`; яркость 1–16, 0 — не менять. NULL — вернуть индикатор громкости. Матрица у одной программы (`MV_EBUSY`), с её концом возвращается сама; `MV_ENOSYS` — ядро старое.

**Вид системы**

`mv_err_t mv_look(struct mv_look *l)`
:   Что выбрал пользователь: `dark` — тёмная тема, `small` — мелкий шрифт, `dock` — `MV_DOCK_BOTTOM`, `LEFT` или `RIGHT`, `hide` — Dock прячется. Первый вызов говорит системе, что программа знает о теме: с этого места `ui` рисует её элементы в выбранном виде, а о смене окна узнают из события `MV_EV_LOOK`. Программа без этого вызова остаётся светлой. Готовое — `theme.h` (глава «SDK»).

`mv_err_t mv_look_set(const struct mv_look *l)`
:   Меняет вид сразу для всей системы и записывает его. `MV_EINVAL` — неверное значение, `MV_ENOMEM` — не хватило памяти, всё по-прежнему.

`int32_t mv_close_all(uint32_t op, struct mv_closing *c)`
:   Просит закрыться все программы, кроме вызвавшей. `MV_CLOSE_START` посылает их окнам `MV_EV_CLOSE` — то же, что кнопка закрытия; `MV_CLOSE_POLL` — как идёт дело; `MV_CLOSE_STOP` — больше не следить. Возвращает число программ, у которых ещё есть окна; в `c` (можно `NULL`) — первая из них: `proc`, `name` и `state`. `MV_CLOSING_WAIT` — ещё закрывается, `MV_CLOSING_ASKS` — задала вопрос своим окном, `MV_CLOSING_REFUSED` — вопрос закрыт, а программа осталась. `MV_EINVAL` — неверный `op` или `MV_CLOSE_POLL` без `MV_CLOSE_START`.

Пример — тестовая программа `winprog`: окно без рамки, заливка, линии и рамка процессором, ожидание клавиши.
Ответ программы — код шага, на котором что-то пошло не так.

<!-- file: sdk/tests/o4wm/winprog.c -->
```c
/* О4.2 o4wm: a real program (MVX2, from the pack via mv_exec) with a window: gfx and wm through their
 * slot tables. argv: x y colour (hex) end|stay|key. end: returns with its window open; stay: keeps it
 * until killed; key (О4.3, from /disk): waits for a key, its HID code is the exit code. Else the exit
 * code: 0, or what went wrong. */
#include <stdlib.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"

int main(int argc, char **argv)
{
	if (argc < 5) return 1;
	int32_t x = atoi(argv[1]), y = atoi(argv[2]);
	uint32_t c = (uint32_t)strtoul(argv[3], 0, 16);
	struct mv_win_new n = { sizeof n, "winprog", x, y, 180, 120, MV_WIN_SHADOW | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 2;
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return 3;
	mv_fill(s, 0, 0xFF000000u | c);
	for (int i = 0; i < 120; i += 8) mv_line(s, 0, i, 179, 119 - i, 0xFFFFFFFFu);
	mv_frame(s, &(mv_rect_t){ 0, 0, 180, 120 }, 0xFF000000u);
	mv_sync();
	mv_win_update(w, 0);
	if (mv_win_show(w, 2)) return 7;     /* shown once drawn: its layer means "drawn" */
	mv_rect_t r;
	if (mv_win_rect(w, &r, 0) || r.x != x || r.y != y || r.w != 180) return 4;
	if (argv[4][0] == 's') for (;;) mv_sleep_us(1000000);
	if (argv[4][0] == 'k') {
		struct mv_event e = { .size = sizeof e };
		while (mv_event(&e, MV_FOREVER) == 1)
			if (e.type == MV_EV_KEY_DOWN) return e.win == w ? (int)e.key : 5;
		return 6;
	}
	return 0;
}
```

## ui — элементы окна

Библиотека 8. Набор элементов живёт в памяти программы и рисует в её окне. Программа отдаёт ему каждое событие
окна (`mv_ui_event`) и получает в ответ действия: нажата кнопка, выбрана строка, изменён текст. Сообщения и диалог
файла открываются в своих окнах, а окно программы тем временем работает.

<!-- api: ui -->

**Набор элементов окна**

`mv_ui_t *mv_ui_new(mv_win_t *w)`
:   Набор элементов для окна (в памяти вызывающего); NULL и `errno`.

`void mv_ui_free(mv_ui_t *u)`
:   Освобождает набор и закрывает его сообщения.

`int32_t mv_ui_add(mv_ui_t *u, const struct mv_ui_item *it)`
:   Добавляет элемент по описанию `mv_ui_item` (вид, место, текст, флаги); ответ — номер элемента (1…).

`mv_err_t mv_ui_set(mv_ui_t *u, int32_t id, int32_t value)`
:   Значение элемента: флажок, выбранная строка, вкладка, положение прокрутки.

`int32_t mv_ui_get(mv_ui_t *u, int32_t id)`
:   Значение элемента.

`mv_err_t mv_ui_text(mv_ui_t *u, int32_t id, const char *s)`
:   Новый текст элемента (копируется).

`int32_t mv_ui_text_get(mv_ui_t *u, int32_t id, char *buf, uint32_t size)`
:   Текст элемента в `buf`; ответ — его длина (может быть больше `size`: обрезан).

`mv_err_t mv_ui_enable(mv_ui_t *u, int32_t id, int32_t on)`
:   Включает или выключает элемент.

`mv_err_t mv_ui_show(mv_ui_t *u, int32_t id, int32_t on)`
:   Показывает или скрывает элемент.

`mv_err_t mv_ui_focus(mv_ui_t *u, int32_t id)`
:   Фокус элементу; 0 — никому.

`mv_err_t mv_ui_items(mv_ui_t *u, int32_t id, const char *const *rows, uint32_t n)`
:   Строки списка, вкладки, выпадающего списка (копируются).

**Ввод и рисование**

`int32_t mv_ui_event(mv_ui_t *u, const struct mv_event *e, struct mv_ui_act *a)`
:   Отдаёт событие окна набору. 1 — в `a` действие элемента (нажата кнопка, выбрана строка…), 0 — событие взято или не про элементы.

`mv_err_t mv_ui_edit(mv_ui_t *u, uint32_t op)`
:   Вырезать, копировать, вставить, выделить всё — в элементе с фокусом (`MV_UI_CUT`…; для меню «Правка»).

`void mv_ui_draw(mv_ui_t *u)`
:   Рисует все элементы заново (после `mv_ui_new` и своего рисования).

**Сообщения**

`int32_t mv_ui_alert(mv_ui_t *u, const char *title, const char *text, const char *const *buttons, uint32_t n)`
:   Сообщение в своём окне с кнопками; ответ приходит действием `MV_UI_ANSWER`, окно-родитель остаётся рабочим. Ответ функции — номер сообщения или `MV_EBUSY`.

**Время**

`uint32_t mv_ui_timeout(mv_ui_t *u)`
:   Через сколько микросекунд набору нужен тик (зажатая стрелка прокрутки повторяется): таймаут для `mv_event`; `MV_FOREVER` — не нужен. Тик — `mv_ui_event(u, NULL, a)`.

**Строки со значками**

`mv_err_t mv_ui_rows(mv_ui_t *u, int32_t id, const struct mv_ui_row *rows, uint32_t n)`
:   Строки списка или сетки со значками (копируются).

`mv_err_t mv_ui_icons(mv_ui_t *u, int32_t id, mv_surface_t *icons)`
:   Значки сетки: ARGB4444-поверхность программы, 16 значков в ряд.

`mv_err_t mv_ui_columns(mv_ui_t *u, int32_t id, const struct mv_ui_col *cols, uint32_t n)`
:   Колонки таблицы: заголовки, ширины, выравнивание (до 8).

**Сообщение с флажком**

`int32_t mv_ui_alert_check(mv_ui_t *u, const char *title, const char *text, const char *check, const char *const *buttons, uint32_t n)`
:   Как `mv_ui_alert`, но с флажком под текстом; к ответу прибавляется `MV_UI_CHECKED`, если он отмечен.

**Выбор нескольких строк**

`int32_t mv_ui_marked(mv_ui_t *u, int32_t id, int32_t *rows, uint32_t max)`
:   Отмеченные строки списка, таблицы или сетки по возрастанию; ответ — их число.

`mv_err_t mv_ui_mark(mv_ui_t *u, int32_t id, int32_t row, int32_t on)`
:   Отметить строку или снять отметку (−1 — все).

**Диалог файла**

`int32_t mv_ui_file(mv_ui_t *u, const struct mv_ui_file *f)`
:   Диалог «Открыть» или «Сохранить» в своём окне; ответ приходит действием `MV_UI_ANSWER` (0 — выбран, 1 — отмена). `MV_EBUSY` — один уже открыт.

`int32_t mv_ui_file_path(mv_ui_t *u, char *buf, uint32_t size)`
:   Путь последнего ответа диалога; `MV_ENOENT` — отменён.

**Поле пароля**

`mv_err_t mv_ui_secret(mv_ui_t *u, int32_t id, int32_t on)`
:   Поле пароля (`MV_UI_SECRET`): скрыть точками или показать текст.

Пример — тестовая программа `uiprog`: окно с рамкой, кнопка и поле, значение и текст обратно.

<!-- file: sdk/tests/o4ui/uiprog.c -->
```c
/* О4.7 o4ui: a real program (MVX2, from the pack via mv_exec) that reaches ui only through its slot table
 * (library 8): a window, a set, a button and a field, values and text back, freed. Exit code 0, or the step
 * that went wrong. */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"

int main(void)
{
	struct mv_win_new n = { sizeof n, "uiprog", 500, 300, 200, 100, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 2;
	mv_ui_t *u = mv_ui_new(w);
	if (!u) return 3;
	struct mv_ui_item b = { sizeof b, MV_UI_BUTTON, MV_UI_DEFAULT, 10, 60, 80, 0 };
	b.text = "OK";
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, 0, 10, 10, 180, 0 };
	f.text = "текст";
	if (mv_ui_add(u, &b) != 1 || mv_ui_add(u, &f) != 2) return 4;
	mv_ui_draw(u);
	char t[32];
	if (mv_ui_text_get(u, 2, t, sizeof t) != 10 || strcmp(t, "текст")) return 5;
	if (mv_ui_set(u, 1, 5) || mv_ui_get(u, 1) != 5) return 6;
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
```

## snd — звук и MIDI

Библиотека 5. Поток — это аппаратный голос: программа пишет кадры, голос играет их сам. Кадр — отсчёт на канал,
16 бит со знаком (старший байт первым) или 8 бит без знака.

<!-- api: snd -->

`mv_stream_t *mv_snd_open(const struct mv_stream_new *n)`
:   Звуковой поток: частота 8000–48000 (не 48000 — пересчитывается), каналы, формат `MV_SND_S16` / `MV_SND_U8`, размер буфера, сигнал при нехватке кадров. Поток играет аппаратный голос. NULL и `errno`.

`void mv_snd_close(mv_stream_t *s)`
:   Закрывает поток; что уже в очереди — доигрывает (`mv_snd_drop`, чтобы оборвать).

`int32_t mv_snd_write(mv_stream_t *s, const void *frames, uint32_t n, uint32_t timeout_us)`
:   Ставит кадры в очередь, ожидая место не дольше `timeout_us`; ответ — сколько кадров взято.

`int32_t mv_snd_space(mv_stream_t *s)`
:   Сколько кадров влезет сейчас.

`void mv_snd_drop(mv_stream_t *s)`
:   Забывает очередь потока.

`mv_err_t mv_snd_volume(mv_stream_t *s, uint32_t left, uint32_t right)`
:   Громкость потока, левый и правый канал 0–256.

`mv_err_t mv_snd_pause(mv_stream_t *s, int32_t pause)`
:   Пауза потока (1) и продолжение (0).

`uint64_t mv_snd_played(mv_stream_t *s)`
:   Сколько кадров сыграно — для согласования звука и картинки.

`void mv_snd_info(struct mv_snd_info *i)`
:   Сведения о звуке: частота выхода, задержка от записи до выхода, общая громкость.

`mv_err_t mv_snd_master(uint32_t volume)`
:   Общая громкость (системная настройка).

`mv_err_t mv_midi_write(const void *bytes, uint32_t n)`
:   Шлёт байты MIDI синтезатору; целые сообщения задачи не перемешиваются с чужими.

`void mv_beep(uint32_t kind)`
:   Системный звук: `MV_BEEP_INFO`, `MV_BEEP_WARNING`, `MV_BEEP_ERROR`.

`mv_err_t mv_snd_get(struct mv_snd_cfg *c)`
:   Настройки звука; `MV_ENOSYS` — задача `snd` не запущена.

`mv_err_t mv_snd_set(const struct mv_snd_cfg *c)`
:   Меняет настройки звука сразу и пишет их в `sound.cfg` (`MV_EIO` — применены, но не записаны).

`int32_t mv_midi_read(void *buf, uint32_t n, uint32_t timeout_us)`
:   Принятые сообщения MIDI — от USB-клавиатуры и от компьютера: только целые, каждое со статусом, сколько влезло в `n` (не меньше 3); ответ — байтов, 0 — время вышло. SysEx длиннее `n` или 1024 байт приходит кусками, Active Sensing не передаётся. Первый вызов занимает вход за программой, другим — `MV_EBUSY`; `n` 0 отпускает. Пока вход свободен, клавиатура играет на синтезаторе платы (поле `thru` в `mv_snd_set`).

`mv_err_t mv_midi_send(uint32_t to, const void *bytes, uint32_t n)`
:   Как `mv_midi_write`, но с адресом: `MV_MIDI_SYNTH` — синтезатор, `MV_MIDI_PC` — компьютер на порту USB (его вход «Karabas MIDI»), можно оба. `MV_ETIMEDOUT` — компьютер не принимает.

## locale — язык и раскладки

Библиотека 6. Каталог текстов программы — файл `/System/Locale/<язык>/<имя>.cat`: строки по номерам. Программа
держит английские строки у себя и спрашивает каталог: `mv_str(cat, 12, "Open")`.

<!-- api: locale -->

`const char *mv_lang(void)`
:   Язык интерфейса: `"en"`, `"ru"`.

`mv_catalog_t *mv_cat_open(const char *name)`
:   Каталог текстов программы на текущем языке; NULL — нет (тогда строки по умолчанию).

`void mv_cat_close(mv_catalog_t *c)`
:   Закрывает каталог.

`const char *mv_str(mv_catalog_t *c, uint32_t id, const char *def)`
:   Строка `id` каталога или `def`, если её нет (и если `c` NULL).

`int32_t mv_keymap_count(void)`
:   Сколько раскладок загружено (какие включены — в `mv_locale_get`).

`mv_err_t mv_keymap_name(uint32_t i, char *buf, uint32_t size)`
:   Короткое имя раскладки `i`: `"EN"`, `"RU"`.

`int32_t mv_keymap_current(void)`
:   Номер текущей раскладки.

`mv_err_t mv_keymap_select(uint32_t i)`
:   Переключает раскладку.

`uint32_t mv_key_char(uint32_t key, uint32_t mods)`
:   Символ Юникода клавиши HID с модификаторами в текущей раскладке; 0 — нет.

`int32_t mv_fmt_time(char *buf, uint32_t size, int64_t t, uint32_t style)`
:   Дата и время `t` по стилю `MV_TIME_*` и языку; ответ — длина.

`int32_t mv_fmt_number(char *buf, uint32_t size, int64_t value, uint32_t decimals)`
:   Число с разрядами и `decimals` знаками после запятой по языку (`1 234,56` / `1,234.56`).

`int32_t mv_tz_offset(int64_t t)`
:   Смещение часового пояса в секундах к востоку от UTC в момент `t`.

`mv_err_t mv_locale_get(struct mv_locale_cfg *c)`
:   Настройки языка, раскладок и пояса.

`mv_err_t mv_locale_set(const struct mv_locale_cfg *c)`
:   Меняет их сразу (язык — для программ, запущенных после) и пишет `locale.cfg`.

`mv_err_t mv_keymap_title(uint32_t i, char *buf, uint32_t size)`
:   Полное имя раскладки: `"русская (ЙЦУКЕН)"`.

Пример — команда `date`: часы (`mv_clock`, `mv_clock_set`), пояс из настроек (`mv_locale_get`) и время из сети
(`mv_net_time`).

<!-- file: sdk/apps/cmd/date.c -->
```c
/* date [+FORMAT] | date -s "YYYY-MM-DD HH:MM[:SS]" | date -n: the clock's time (as the top bar shows it: no time zones
 * yet), by default "YYYY-MM-DD HH:MM:SS", or as FORMAT says (strftime: %Y %m %d %H %M %S %a %b ...);
 * -s sets the clock; -n (Н1.6) sets it from the network (the ESP8266's SNTP, UTC): the board's clock in UTC takes it as
 * it is, a local one with the zone of locale.cfg ("tz", +00:00 when none: said). */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cmd.h"
#include "exec.h"
#include "locale.h"
#include "net.h"

#define USAGE "date [+FORMAT] | date -s \"YYYY-MM-DD HH:MM[:SS]\" | date -n"

static int64_t days(int y, int m, int d)        /* since 1970-01-01, the Gregorian calendar */
{
	y -= m <= 2;
	int64_t era = (y >= 0 ? y : y - 399) / 400;
	int64_t yoe = y - era * 400;
	int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

int main(int argc, char **argv)
{
	cmd_name = "date";
	if (argc == 3 && !strcmp(argv[1], "-s")) {
		int y, mo, d, h, mi, s = 0;
		char extra;
		int k = sscanf(argv[2], "%d-%d-%d %d:%d:%d%c", &y, &mo, &d, &h, &mi, &s, &extra);
		static const int mdays[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
		if ((k != 5 && k != 6) || y < 1980 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > mdays[mo - 1]
		    || (mo == 2 && d == 29 && !leap) || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) {
			errs(argv[2], "not a time");
			cmd_usage(USAGE);
		}
		mv_err_t r = mv_clock_set(days(y, mo, d) * 86400 + h * 3600 + mi * 60 + s);
		return r < 0 ? err("the clock", (int)-r) : 0;
	}
	if (argc == 2 && !strcmp(argv[1], "-n")) {
		int64_t t;
		int32_t r = mv_net_time(&t);
		if (r == MV_EINTR || cmd_break()) cmd_stop();
		if (r < 0) return err("the network's time", (int)-r);
		struct mv_locale_cfg c = { .size = sizeof c };
		mv_locale_get(&c);
		int local = c.rtc != MV_RTC_UTC;
		r = mv_clock_set(t + (local ? c.tz : 0));
		if (r < 0) return err("the clock", (int)-r);
		int32_t a = c.tz < 0 ? -c.tz : c.tz;
		if (local) outf("the board's clock is local: the zone %c%02ld:%02ld of locale.cfg taken\n", c.tz < 0 ? '-' : '+', (long)(a / 3600), (long)(a / 60 % 60));
	}
	const char *fmt = "%Y-%m-%d %H:%M:%S";
	if (argc == 2 && argv[1][0] == '+') fmt = argv[1] + 1;
	else if (argc == 2 && !strcmp(argv[1], "-n")) { }
	else if (argc != 1) cmd_usage(USAGE);
	time_t t = (time_t)mv_clock();
	struct tm tm;
	char b[256];
	if (!gmtime_r(&t, &tm)) return errs("the clock", "out of range");
	size_t n = strftime(b, sizeof b, fmt, &tm);
	out(b, n);
	outc('\n');
	out_flush();
	return 0;
}
```

## net — сеть

Библиотека 10. С модулем Wi-Fi говорит задача `net`; функции работают в задаче программы и ждут её ответа. Сокет —
обычный дескриптор: `mv_read`, `mv_write`, `mv_poll`, `mv_close` работают и с ним, а libc даёт к нему `socket`,
`connect`, `send`, `recv`. Модули — `MV_NET_ESP8266` и `MV_NET_ESP32` (ZiFi32).

<!-- api: net -->

`int32_t mv_net_socket(uint32_t type)`
:   Сокет `MV_NET_TCP` или `MV_NET_UDP` — дескриптор; `MV_ENOSYS` — задача `net` не запущена.

`mv_err_t mv_net_connect(int32_t fd, uint32_t ip, uint32_t port)`
:   Соединяется с адресом и портом, ожидая; с `MV_O_NONBLOCK` — сразу `MV_EINPROGRESS`. Ошибки: `MV_ECONNREFUSED`, `MV_ENETDOWN`, `MV_ETIMEDOUT`, `MV_EINTR`.

`mv_err_t mv_net_error(int32_t fd)`
:   Итог соединения, которое шло без ожидания: 0 — есть, `MV_EINPROGRESS` — ещё идёт, `MV_E*`.

`mv_err_t mv_net_resolve(const char *name, uint32_t *ip)`
:   Адрес по имени (DNS модуля) или по записи `"a.b.c.d"`; `MV_EHOSTUNREACH`.

`mv_err_t mv_net_status(struct mv_net_status *s)`
:   Что задача `net` знает сейчас: какие модули отвечают и подключены к сети, их адреса, открытые соединения,
    скорость UART; не ждёт.

`int32_t mv_net_scan(uint32_t module, struct mv_net_ap *ap, uint32_t n)`
:   Ищет сети Wi-Fi модулем `module`; ответ — сколько найдено (записано до `n`). `MV_ENODEV`.

`mv_err_t mv_net_join(uint32_t module, const char *ssid, const char *pwd)`
:   Подключает модуль к сети (ESP8266 помнит её сам); `ssid` NULL — отключиться. `MV_EACCES` — неверный
    пароль, `MV_ENOENT` — нет такой сети.

`int32_t mv_net_ping(uint32_t ip)`
:   Время ответа адреса в миллисекундах; `MV_ETIMEDOUT`.

`mv_err_t mv_net_peer(int32_t fd, uint32_t *ip, uint32_t *port)`
:   Адрес и порт, с которыми соединён сокет.

`mv_err_t mv_net_time(int64_t *t)`
:   Время по SNTP модуля (ждёт первой сверки до 6 с); `MV_ENETDOWN`, `MV_ETIMEDOUT`.

`int32_t mv_net_fetch(const char *url, struct mv_net_fetch *f)`
:   Загрузка `https://`, `http://`, `gopher://` через ZiFi32 (TLS и запрос делает модуль, только GET):
    дескриптор для чтения. `MV_ENODEV` — нет ZiFi32, `MV_EBUSY` — одна уже идёт, `MV_ENOENT` — ответ не 2xx.

`int32_t mv_net_play(uint32_t how, const char *url, uint32_t size)`
:   Проигрыватель ZiFi32, один на систему: поток (программа пишет файл), модуль трекера, радио или URL; ответ — дескриптор.

`mv_err_t mv_net_play_ctl(int32_t fd, uint32_t op, int32_t arg)`
:   Команда проигрывателю: конец, пауза, громкость, перемотка (`MV_ESPIPE` — нельзя).

`mv_err_t mv_net_play_state(int32_t fd, struct mv_net_play *s)`
:   Состояние проигрывателя (обновляется раз в 100 мс); не ждёт.

`int32_t mv_net_play_meta(int32_t fd, uint32_t which, char *buf, uint32_t n)`
:   У радио — название станции (0) или песни (1) в UTF-8; ответ — длина.

`mv_err_t mv_net_play_vis(int32_t fd, uint8_t *lv)`
:   20 байт для индикатора: 16 полос, пики левого и правого каналов, флаги, счётчик.

`int32_t mv_net_module(const void *elf, uint32_t size, const char *arg)`
:   Программа для самого ESP32 (ELF по ABI модулей ZiFi32) загружена и запущена со словом `arg` (1–32 байта):
    дескриптор, один на систему, `mv_close` останавливает и выгружает её. Занимает секунды: Wi-Fi подключается
    заново. `MV_ENODEV` — нет ZiFi32, `MV_EBUSY` — открыт другой модуль, загрузка или звук, `MV_ENOEXEC` —
    прошивка модуль не приняла.

`int32_t mv_net_module_next(int32_t fd, void *buf, uint32_t cap, uint32_t ms)`
:   Следующий запрос модуля, его длина (до 15 872 байт, первый байт — номер запроса); 0 — модуль закончил,
    `MV_ETIMEDOUT` — за `ms` запроса не было.

`mv_err_t mv_net_module_reply(int32_t fd, uint32_t status, const void *buf, uint32_t n)`
:   Ответ на взятый запрос: состояние 0–255 и до 16 384 байт; не ждёт.

Пример — команда `host`: адрес по имени (`mv_net_resolve`).

<!-- file: sdk/apps/cmd/host.c -->
```c
/* host NAME... (Н1.6): the module's DNS (AT+CIPDOMAIN of the ESP8266: one IPv4 address a name). nslookup NAME...
 * (nslookup.c) is the same in nslookup's look. Exit 1: some name not found. */
#include <string.h>
#include "cmd.h"
#include "exec.h"
#include "net.h"

#ifndef NSLOOKUP
#define NSLOOKUP 0
#endif
#define USAGE (NSLOOKUP ? "nslookup NAME..." : "host NAME...")

int main(int argc, char **argv)
{
	cmd_name = NSLOOKUP ? "nslookup" : "host";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, "", USAGE, on, val), bad = 0;
	if (i >= argc) cmd_usage(USAGE);
	for (; i < argc; i++) {
		uint32_t ip;
		int32_t r = mv_net_resolve(argv[i], &ip);
		if (r == MV_EINTR || cmd_break()) cmd_stop();
		if (r < 0) {
			bad = 1;
			if (r == MV_EHOSTUNREACH) errs(argv[i], "not found");
			else if (r == MV_ETIMEDOUT) errs(argv[i], "not found (no answer from the DNS)");   /* the real module: a name unknown */
			else err(argv[i], (int)-r);
			continue;
		}
		unsigned a = (unsigned)(ip >> 24), b = (unsigned)(ip >> 16 & 255), c = (unsigned)(ip >> 8 & 255), d = (unsigned)(ip & 255);
		if (NSLOOKUP) outf("Name:    %s\nAddress: %u.%u.%u.%u\n", argv[i], a, b, c, d);
		else outf("%s has address %u.%u.%u.%u\n", argv[i], a, b, c, d);
		out_flush();
	}
	return bad;
}
```

## tls — TLS 1.2

Библиотека 15 (BearSSL): шифрованное соединение поверх соединённого сокета TCP. Корневые сертификаты — в
`/System/Certs`. Пример целиком — команда `wget` (`sdk/apps/cmd/wget.c`): HTTPS через `tls` на ESP8266 или через
`mv_net_fetch` на ZiFi32.

<!-- api: tls -->

`mv_err_t mv_tls_open(mv_tls_t **t, int32_t fd, const char *host, uint32_t flags, struct mv_tls_session *sess)`
:   Рукопожатие TLS 1.2 на соединённом TCP-сокете (ждёт; Ctrl+C — `MV_EINTR`); `host` — для SNI и проверки сертификата; `sess` — возобновление сессии. При `MV_EPROTO` причина — в `mv_tls_info`.

`int32_t mv_tls_read(mv_tls_t *t, void *buf, uint32_t n)`
:   Читает расшифрованные байты; 0 — сервер закрыл соединение. `MV_EAGAIN` у неблокирующего сокета, `MV_EPROTO`.

`int32_t mv_tls_write(mv_tls_t *t, const void *buf, uint32_t n)`
:   Шифрует и отправляет; ответ — сколько байт взято.

`int32_t mv_tls_pending(mv_tls_t *t)`
:   Сколько расшифрованных байт ещё не прочитано.

`mv_err_t mv_tls_close(mv_tls_t *t)`
:   Шлёт `close_notify` и освобождает соединение TLS; сокет остаётся открытым.

`mv_err_t mv_tls_info(mv_tls_t *t, struct mv_tls_info *i)`
:   Почему не удалось, версия, набор шифров, время рукопожатия.

## c, lua, script

**`c`** (библиотека 7) — libc picolibc: `stdio.h`, `stdlib.h`, `string.h`, `math.h`, `time.h`, `ctype.h`,
`unistd.h`, `dirent.h` и другие, всего около 850 функций, и вспомогательные функции компиляторов (деление,
плавающая точка). Чем она отличается от обычной:

- куча, открытые `FILE` и `atexit` — у процесса; `exit()` из любой задачи кончает весь процесс;
- `fork`, `exec*` и сигналов POSIX нет: программы запускает `mv_exec`, а Ctrl+C приходит сигналом `MV_SIG_BREAK`;
- `long double` и комплексных чисел нет (у gcc и vbcc они разные);
- `setlocale` оставляет локаль C: язык и форматы — у библиотеки `locale`;
- `getopt` и `lldiv` линкуются в программу, а не зовутся по слоту.

Что вошло в таблицу `c` и почему что-то не вошло, записано в `sdk/os/libc/table.txt`.

**`lua`** (библиотека 9) — Lua 5.4 как общая библиотека: её C API (`lua_*`, `luaL_*`, `luaopen_*`) для программ,
которые встраивают Lua. Грузится по первому требованию.

**`script`** (библиотека 16) — один слот, `luaopen_mv`: модуль `mv` для Lua (`require "mv"`), на котором работают
и окна Бейсика. Что он даёт — в главе «Скрипты».
