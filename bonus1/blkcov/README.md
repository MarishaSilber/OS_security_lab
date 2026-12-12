![](docs/lolkeklol.png)

# Basic Block Coverage для genhtml

В genhtml из LCOV 2.0 добавлена метрика покрытия базовых блоков.
Она показывается рядом с Lines / Functions / Branches на страницах
проекта, каталогов и файлов.

## Как устроено

Программа собирается clang'ом сразу с двумя видами инструментации:

- `-fprofile-instr-generate -fcoverage-mapping` — обычное покрытие
- `-fsanitize-coverage=bb,no-prune,inline-bool-flag,pc-table` — флаг
  в каждом базовом блоке и таблица адресов

К программе линкуется `runtime/blkcov_rt.o`. Он пишет при выходе
`blk-<pid>.json` со смещениями блоков и тем, какие из них выполнились.

`tools/blkcov-merge` объединяет эти файлы. Через llvm-symbolizer каждый
блок привязывается к файлу и строке. Ключ блока:
`файл|функция|номер блока в функции`. Блок считается покрытым, если
выполнился хотя бы в одном запуске. На выходе — `blocks.json`.

Обычное покрытие собирается как обычно:
`llvm-profdata merge` + `llvm-cov export -format=lcov` → `coverage.info`.

Потом:

    genhtml coverage.info --block-cov blocks.json -o html

Без `--block-cov` отчёт такой же, как у обычного genhtml.

## Сборка и запуск

Нужен Ubuntu 24.04/26.04 (проверялось и на arm64). Путь к проекту
не должен содержать пробелов.

    ./scripts/prepare.sh    # пакеты, lcov 2.0 + патч, runtime
    ./scripts/example.sh    # маленький пример
    ./scripts/mergetest.sh  # проверки правил объединения
    ./scripts/cjson.sh      # cJSON
    ./scripts/jsmn.sh       # jsmn

Отчёты лежат в `out/<проект>/html/index.html`.
В `work/` - скачанный lcov и тестовые проекты.

Для своего кода примерно так:

    source scripts/common.sh
    $CC $COV_FLAGS *.c $RT -o prog
    LLVM_PROFILE_FILE=raw/%p.profraw BLKCOV_FILE=raw/blk-%p.json ./prog ...
    lcov_info coverage.info raw ./prog
    $MERGE -o blocks.json raw
    $GENHTML coverage.info --block-cov blocks.json -o html

## Что получилось

На примере (5 запусков): lines 87%, functions 83%, branches 84%,
blocks 85% (41/48).

На cJSON (22 теста): lines 79%, functions 53%, branches 27%,
blocks 72% (3090/4324).

На jsmn/tinyxml2 цифры тоже сходятся, см. вывод скриптов.

`compat.sh` сравнивает оригинальный и пропатченный genhtml без
`--block-cov` — в восьми режимах отчёты совпадают побайтно.
`mergetest.sh` проверяет, что повторный запуск не увеличивает
покрытие и что объединение ведёт себя предсказуемо.

## Файлы

- `runtime/blkcov_rt.c` - runtime. Сам находит секции `__sancov_bools`
  и `__sancov_pcs` по ELF каждого модуля. Пишет данные и при падении
  (SIGSEGV и т.п.). `BLKCOV_LIST_ONLY=1` — только список блоков,
  без выполнения main.
- `tools/blkcov-merge` — объединение и привязка к исходникам.
- `patch/genhtml-block-cov.patch` — изменения в genhtml.
- `scripts/` — сборка и прогоны, `common.sh` — общие флаги и пути.
- `tests/example/` — маленький пример на C.

## Замечания

Нужен `-g`, иначе блоки не привязать к строкам.
Покрытие блоков не разбито по отдельным тестам, поэтому в
`--show-details` у строк тестов эта колонка пустая.