# Справочник по `jstretch.h`

[English](reference.en.md) · [Главная страница](../README.ru.md) · [Как встроить](embedding.ru.md) · [Ноты голоса, `jpitch.h`](pitch.ru.md)

[Функции](#функции) · [Настройки](#jstretch_options) · [Отрезки](#jstretch_passage) · [Режимы](#режимы) · [Коды состояния](#коды-состояния) · [Пределы](#пределы) · [Потоки](#потоки) · [Совместимость](#совместимость) · [Обёртки](#обёртки) · [Программа `jstretch`](#программа-jstretch)

Звук — 32 бита float. **Кадр** (frame) — по одному отсчёту каждого канала. **Шаг** (stride) — расстояние от одного отсчёта канала до следующего отсчёта того же канала, в числах float: 1, если у каждого канала свой буфер, число каналов, если они чередуются.

## Функции

### jstretch_version

```c
const char* jstretch_version(void);
```

`"2.0.0"`. Строка принадлежит библиотеке.

### jstretch_status_text

```c
const char* jstretch_status_text(jstretch_status status);
```

Короткая фраза на английском для кода состояния. Никогда не null, даже для неизвестных чисел.

### jstretch_output_frames

```c
int64_t jstretch_output_frames(int64_t frames, double ratio);
```

Сколько кадров в результате: `frames × ratio`, округлённо. 0, если аргументы за пределами или если остаётся меньше половины кадра. Выходной буфер должен быть точно такой длины.

### jstretch_render_with

```c
jstretch_status jstretch_render_with(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                     double sample_rate, double ratio, const jstretch_options* options,
                                     float* const* output, int64_t output_frames, int32_t output_stride,
                                     jstretch_mode* used, jstretch_passage* passages, int64_t* count);
```

Берёт весь звук и делает весь результат. Возвращается, когда всё готово.

| Аргумент | Значение |
|---|---|
| `input` | По указателю на канал, на его первый отсчёт. Чередующийся стереозвук в `x`: `{x, x + 1}` и шаг 2 |
| `channels` | 1 или 2 |
| `frames` | Длина исходника |
| `input_stride` | См. выше, не меньше 1 |
| `sample_rate` | Гц |
| `ratio` | Новая длина / старая длина. Для скорости воспроизведения `1 / скорость`. Если меняется только высота, 1 |
| `options` | Null: обычные настройки |
| `output` | По указателю на канал. Буферы не должны пересекаться с исходником |
| `output_frames` | Ровно `jstretch_output_frames(frames, ratio)` |
| `output_stride` | Как `input_stride`; они могут быть разными |
| `used` | Может быть null. Какой режим взят; при `auto` тот, который занимает больше всего звука |
| `passages`, `count` | Оба могут быть null. До вызова `*count` говорит, на сколько отрезков есть место, после вызова — сколько их есть. Что не помещается, пропускается. Места на один отрезок в секунду исходника и ещё один хватает всегда |

При отношении 1, когда высота и форманты на месте, исходник копируется. Результат может быть громче 1.0.

### jstretch_render

```c
jstretch_status jstretch_render(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                double sample_rate, double ratio, jstretch_mode mode,
                                float* const* output, int64_t output_frames, int32_t output_stride, jstretch_mode* used);
```

То же с обычными настройками и режимом: меняется только длина.

### jstretch_detect_with

```c
jstretch_status jstretch_detect_with(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                     double sample_rate, double ratio, const jstretch_options* options,
                                     jstretch_mode* mode, float* share);
```

Только слушает: какой из разрешённых режимов взял бы `auto` при таком отношении и высоте. На `options->mode` функция не смотрит, `options->progress` не вызывает. `share`, если это не null, вмещает четыре числа от 0 до 1: насколько звук похож на `universal`, `solo`, `drums`, `tonal`, в том числе для запрещённых режимов. `mode` может быть null.

### jstretch_detect

```c
jstretch_status jstretch_detect(const float* const* input, int32_t channels, int64_t frames, int32_t input_stride,
                                double sample_rate, jstretch_mode* mode, float* share);
```

То же, когда разрешены все режимы, и без отношения.

### jstretch_options_init

```c
void jstretch_options_init(jstretch_options* options, uint32_t size);
```

Записывает обычные настройки. `size` — это `sizeof(jstretch_options)` вашей программы. Всегда начинайте с этого вызова, потом меняйте то, что нужно.

### jstretch_cancel_new, jstretch_cancel_now, jstretch_cancel_free

```c
jstretch_cancel* jstretch_cancel_new(void);
void jstretch_cancel_now(jstretch_cancel* cancel);
void jstretch_cancel_free(jstretch_cancel* cancel);
```

Кнопка «Отмена». Создайте её, передайте в `options.cancel` и нажимайте через `jstretch_cancel_now` из любого потока, сколько угодно раз. Вызов закончится за долю секунды с кодом `JSTRETCH_CANCELLED`.

- Нажатая кнопка остаётся нажатой. Для следующего звука возьмите новую.
- Одна кнопка может служить нескольким вызовам, в том числе `jpitch_analyse_with`.
- Освобождайте её, когда вернулись все вызовы, которые её получили.
- `jstretch_cancel_new` отдаёт null, если нет памяти. Две другие функции с null ничего не делают.

## jstretch_options

| Поле | Смещение | Тип | Обычно | Значение |
|---|---|---|---|---|
| `size` | 0 | `uint32_t` | 64 | Байты, пишет `jstretch_options_init` |
| `mode` | 4 | `int32_t` | `JSTRETCH_AUTO` | Режим |
| `allow` | 8 | `uint32_t` | `JSTRETCH_ALLOW_ALL` | Какие режимы может брать `auto`. Не учитывается, если `mode` называет режим |
| `drum_ring` | 12 | `float` | 1 | От 0 до 1, как затухают удары, в любом режиме |
| `cancel` | 16 | указатель | null | Кнопка «Отмена» |
| `cents` | 24 | `double` | 0 | На сколько сдвинуть высоту, от -1200 до 1200; 100 = полутон |
| `formant_cents` | 32 | `double` | 0 | От -1200 до 1200, действует только с `JSTRETCH_FORMANTS_CENTS` |
| `formants` | 40 | `int32_t` | `JSTRETCH_FORMANTS_AUTO` | Куда идут форманты |
| `threads` | 44 | `int32_t` | 0 | Не больше стольких потоков вместе с вызывающим; 0 = по одному на ядро, не больше 64 |
| `progress` | 48 | функция | null | Узнаёт, сколько уже сделано |
| `user` | 56 | указатель | null | Передаётся в `progress` |

В структуре 64 байта. Поля начиная с `cents` появились в 2.0.0.

**`allow`.** `JSTRETCH_ALLOW_UNIVERSAL` 1, `JSTRETCH_ALLOW_SOLO` 2, `JSTRETCH_ALLOW_DRUMS` 4, `JSTRETCH_ALLOW_TONAL` 8, складываются. `JSTRETCH_ALLOW_ALL` включает и режимы, которые появятся в следующих версиях. Всё, кроме ударных: `JSTRETCH_ALLOW_ALL & ~JSTRETCH_ALLOW_DRUMS`. Запрещённый режим не применяется нигде, даже на несколько секунд; `auto` берёт лучший из остальных.

**`drum_ring`.** При 1 удар затухает так же быстро, как записан, поэтому в замедленной музыке между ударами больше воздуха. При 0 звон растягивается или сжимается вместе с музыкой. Между ними — смесь. Сами удары остаются такими же чёткими.

**`formants`.** Форманты — это окраска голоса или инструмента.

| Константа | | Что происходит |
|---|---|---|
| `JSTRETCH_FORMANTS_AUTO` | 0 | Остаются на месте; только ударные без другой музыки идут вместе с высотой, как в сэмплере |
| `JSTRETCH_FORMANTS_KEEP` | 1 | Остаются на месте |
| `JSTRETCH_FORMANTS_MOVE` | 2 | Идут вместе с высотой, как на плёнке |
| `JSTRETCH_FORMANTS_CENTS` | 3 | Сдвигаются на `formant_cents`, даже если высота не меняется. Вверх — горло меньше, вниз — больше |

**`progress`**, `void (*)(void* user, double done)`: время от времени вызывается потоком, который сделал вызов, с числом от 0 до 1, которое никогда не уменьшается. Последний вызов после законченной обработки говорит 1. Функция должна быстро возвращаться и не должна бросать исключений. Шаги неравномерны во времени: число годится для полоски, но не для часов.

## jstretch_passage

Что где сыграно. Отрезки идут друг за другом и покрывают весь исходник.

| Поле | Смещение | Тип | Значение |
|---|---|---|---|
| `from`, `to` | 0, 8 | `int64_t` | Кадры исходника |
| `mode` | 16 | `int32_t` | Режим, никогда не `auto` |
| `zero` | 20 | `int32_t` | Свободно, про запас |

## Режимы

| Константа | | Для чего |
|---|---|---|
| `JSTRETCH_AUTO` | 0 | Слушает и решает сам; в длинной записи выбор может меняться по ходу |
| `JSTRETCH_UNIVERSAL` | 1 | Целые песни и любые миксы |
| `JSTRETCH_SOLO` | 2 | Один голос или один мелодический инструмент, без ударных |
| `JSTRETCH_DRUMS` | 3 | Ударные и перкуссия |
| `JSTRETCH_TONAL` | 4 | Пэды, аккорды, бас |

## Коды состояния

| Код | | Причины |
|---|---|---|
| `JSTRETCH_OK` | 0 | |
| `JSTRETCH_BAD_ARGUMENT` | 1 | Нулевой указатель; шаг меньше 1; неизвестный режим; `output_frames` не равно `jstretch_output_frames(frames, ratio)`; не вызвана `jstretch_options_init`; `drum_ring`, `cents`, `formant_cents`, `formants` или `threads` за пределами; `passages` без `count` |
| `JSTRETCH_BAD_FORMAT` | 2 | Каналы, частота дискретизации или длина за пределами |
| `JSTRETCH_BAD_RATIO` | 3 | Отношение не от 0.05 до 20, или результат вышел бы слишком длинным |
| `JSTRETCH_BAD_SAMPLE` | 4 | В исходнике есть NaN или бесконечность |
| `JSTRETCH_NO_MEMORY` | 5 | Не хватило памяти |
| `JSTRETCH_FAILED` | 6 | Ошибка внутри движка. Пожалуйста, сообщите о ней вместе со звуком и настройками |
| `JSTRETCH_NOTHING_ALLOWED` | 7 | `auto` не из чего выбирать: `allow` пуст |
| `JSTRETCH_CANCELLED` | 8 | Нажата кнопка |

При любом коде, кроме `JSTRETCH_OK`, выход недействителен.

## Пределы

| Константа | Значение | |
|---|---|---|
| `JSTRETCH_MIN_RATIO`, `JSTRETCH_MAX_RATIO` | 0.05, 20 | Новая длина / старая длина |
| `JSTRETCH_MIN_RATE`, `JSTRETCH_MAX_RATE` | 8000, 192000 | Гц |
| `JSTRETCH_MAX_CHANNELS` | 2 | |
| `JSTRETCH_MAX_FRAMES` | 200000000 | Исходника: 75 минут при 44,1 кГц |
| `JSTRETCH_MAX_CENTS` | 1200 | Высота и форманты, вверх и вниз |

В результате может быть 400 миллионов кадров. Более высокий звук делается из более длинного, поэтому при `cents` больше 0 предел относится к `frames × ratio × 2^(cents / 1200)`.

## Потоки

- Любую функцию можно вызывать из любого потока, кроме аудиоколбэка.
- Несколько вызовов могут идти одновременно.
- Вызов создаёт свои потоки и завершает их до возврата. Они берут приоритет вызывающего потока: на macOS его класс обслуживания, на Windows приоритет потока, на Linux его niceness.
- Результат одинаков бит в бит при любом числе потоков, на любой системе и процессоре.
- Во время вызова исходник не должен меняться, а буферы — перемещаться.

## Совместимость

Следующие версии сохраняют функции, константы и поля такими, какие они есть; новые поля добавляются в конец структуры.

- **Старая программа с новой библиотекой** передаёт свой, меньший `size`. Поля, которых она не знает, получают обычное значение.
- **Новая программа со старой библиотекой**: библиотека смотрит, равны ли нулю байты, которых она не знает. Если да, вызов работает; если нет, она отвечает `JSTRETCH_BAD_ARGUMENT`, а не пропускает желание молча.
- У всех полей, которые появились начиная с 2.0.0, обычное значение — ноль.
- Звук может измениться с каждой версией. Внутри одной версии он не меняется.

## Обёртки

| | C++ `jstretch.hpp` | C# `JStretch.cs` | Python `jstretch.py` | Swift `JStretchKit` |
|---|---|---|---|---|
| Обработать | `jstretch::stretch` | `Engine.Stretch` | `stretch` | `JStretch.render`, `stretched` (async), `stretch(fileAt:…)` |
| Только послушать | `jstretch::detect` | `Engine.Detect` | `detect` | `JStretch.detect` |
| Звук | `std::vector<float>`, каналы чередуются | `float[]`, каналы чередуются | массив (кадры,) или (кадры, каналы) | `JStretch.Sound`, массив на канал |
| Ошибки | `jstretch::Error` с полем `status` | `JStretchException` с полем `Status` | `JStretchError` с полем `status` | `JStretch.Failure` |
| Отмена | `jstretch::Cancel` в `Options::cancel` | `CancellationToken` | `Cancel` в `cancel=`, Ctrl+C | отменить задачу |
| После отмены | `Error` с `JSTRETCH_CANCELLED` | `OperationCanceledException` | `Cancelled` | `CancellationError` |
| Прогресс | `Options::progress`, это `std::function` | `Options.Progress`, это `IProgress<double>` | `progress=`, любая функция | `progress:`, замыкание |

Исключение внутри `progress` останавливает работу и выходит из вызова, во всех четырёх. В C++ и Python при этом нажимается та кнопка, которую вы передали в вызов.

## Программа `jstretch`

```
jstretch input output.wav ratio [--pitch semitones] [--formant auto|keep|move|cents] [--threads n]
         [--mode auto|universal|solo|drums|tonal] [--only mode,...] [--without mode,...] [--ring 0-1]
         [--layers] [--tone dB] [--voice dB] [--hits dB] [--tails dB] [--air dB]
```

Читает WAV (целые от 8 до 32 бит, float 32 и 64), на macOS ещё любой звуковой файл, который открывает система. Пишет новый WAV, 32 бита float, не больше 4 ГБ, и не перезаписывает существующий файл.

| Настройка | Значение |
|---|---|
| `--pitch` | От -12 до 12 полутонов; 0.01 — это цент |
| `--formant` | `auto`, `keep`, `move` или число центов |
| `--threads` | От 1 до 64 |
| `--only`, `--without` | Какие режимы может брать `auto`: `--without drums`, `--only universal,solo` |
| `--ring` | Как `drum_ring` |
| `--layers` | Дополнительно пишет слои результата: ровные тоны, ведущий голос, атаки, их хвосты, остальное. Вместе они и есть результат |
| `--tone` … `--air` | Меняет громкость слоя |

Коды выхода: 0 готово, 1 ошибка с текстом в stderr, 2 не хватает аргументов.
