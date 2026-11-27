# ============================================================================
#  Grapher — сборка (MinGW-w64 GCC + GNU Make: mingw32-make)
#
#  Цели:
#    all    — программа build/grapher.exe (по умолчанию)
#    test   — модульные тесты ядра (expr, numeric, scene) и их запуск
#    bench  — замер скорости построения сцены
#    check-examples — SVG всех examples/*.txt сравниваются с эталонами tests/golden/
#    golden — пересоздать эталоны (после осознанного изменения вывода)
#    clean  — удалить каталог build
#
#  Слои исходного кода (зависимости только сверху вниз, см. README.md):
#    ui → output → scene → numeric → expr;  platform — служебный слой.
#  Ядро (expr, numeric, scene) и часть output — переносимый C11 без windows.h.
#  Ассемблер x86-64 (*.S, GNU as): векторные ядра VM (expr/vm_x64.S) и
#  управляющее слово x87 (platform/fpu_x64.S).
# ============================================================================

CC      = gcc
WINDRES = windres
SRC     = src
OBJDIR  = build/obj

# Строгий IEEE 754: без -ffast-math (он ломает NaN-проверки и точность);
# -fno-math-errno лишь разрешает встраивать sqrt и т.п., на результат не влияет.
CFLAGS  = -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -fno-math-errno \
          -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 \
          -I$(SRC) -MMD -MP
# 8 МБ стека главного потока: рекурсивный спуск и обход дерева выражения.
# -B build/nomanifest/: пустой default-manifest.o вместо стандартного манифеста
# MinGW, иначе он конфликтует с res/app.manifest (Common Controls v6 + DPI).
LDFLAGS = -static -municode -mwindows -Wl,--stack,8388608 -B build/nomanifest/
LDLIBS  = -lcomctl32 -lcomdlg32 -lgdi32 -luser32 -lshell32 -ldwmapi -luxtheme -lole32 -ladvapi32

# Модули по слоям
CORE_SRC = $(wildcard $(SRC)/expr/*.c) $(wildcard $(SRC)/expr/*.S) $(wildcard $(SRC)/numeric/*.c) \
           $(wildcard $(SRC)/scene/*.c) $(SRC)/platform/par_win32.c $(SRC)/platform/fpu_x64.S
APP_SRC  = $(CORE_SRC) $(wildcard $(SRC)/output/*.c) $(SRC)/platform/log_win32.c $(wildcard $(SRC)/ui/*.c)

obj = $(patsubst $(SRC)/%.S,$(OBJDIR)/%.o,$(patsubst $(SRC)/%.c,$(OBJDIR)/%.o,$(1)))
CORE_OBJ = $(call obj,$(CORE_SRC))
APP_OBJ  = $(call obj,$(APP_SRC)) build/app.res.o

all: build/grapher.exe

$(OBJDIR)/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# .S (заглавная) — ассемблер через препроцессор C: #if _WIN32 выбирает соглашение о вызовах
$(OBJDIR)/%.o: $(SRC)/%.S
	@mkdir -p $(dir $@)
	$(CC) -c $< -o $@

build/app.res.o: res/app.rc res/app.manifest res/app.ico
	@mkdir -p build
	$(WINDRES) -I res -O coff res/app.rc -o $@

build/nomanifest/default-manifest.o:
	@mkdir -p build/nomanifest
	echo "" | $(CC) -x c -c - -o $@

build/grapher.exe: $(APP_OBJ) build/nomanifest/default-manifest.o
	$(CC) $(LDFLAGS) $(APP_OBJ) -o $@ $(LDLIBS)

build/test_core.exe: tests/test_core.c $(CORE_OBJ)
	$(CC) $(CFLAGS) -Itests -static -Wl,--stack,8388608 $< $(CORE_OBJ) -o $@

build/bench.exe: tests/bench.c $(CORE_OBJ)
	$(CC) $(CFLAGS) -static -Wl,--stack,8388608 $< $(CORE_OBJ) -o $@

test: build/test_core.exe
	build/test_core.exe

bench: build/bench.exe
	build/bench.exe

EXAMPLES = $(wildcard examples/*.txt)
GOLDEN_ARGS = --view -6 6 -4.5 4.5 --size 1200 800 --no-ini

check-examples: build/grapher.exe
	@mkdir -p build/examples
	@fail=0; for f in $(EXAMPLES); do n=$$(basename $$f .txt); \
	  build/grapher.exe --input $$f $(GOLDEN_ARGS) --svg build/examples/$$n.svg; \
	  if cmp -s build/examples/$$n.svg tests/golden/$$n.svg; then echo "OK   $$n"; \
	  else echo "DIFF $$n"; fail=1; fi; done; exit $$fail

golden: build/grapher.exe
	@mkdir -p tests/golden
	@for f in $(EXAMPLES); do n=$$(basename $$f .txt); \
	  build/grapher.exe --input $$f $(GOLDEN_ARGS) --svg tests/golden/$$n.svg; echo "golden $$n"; done

clean:
	rm -rf build

-include $(patsubst %.o,%.d,$(APP_OBJ))

.PHONY: all test bench check-examples golden clean
