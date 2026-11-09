# ============================================================================
#  Grapher — сборка (MinGW-w64 GCC + GNU Make: mingw32-make)
#
#  Цели:
#    all    — программа build/grapher.exe (по умолчанию)
#    test   — модульные тесты ядра (expr, numeric, scene) и их запуск
#    bench  — замер скорости построения сцены
#    clean  — удалить каталог build
#
#  Слои исходного кода (зависимости только сверху вниз, см. README.md):
#    ui → output → scene → numeric → expr;  platform — служебный слой.
#  Ядро (expr, numeric, scene) и часть output — переносимый C11 без windows.h.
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
LDLIBS  = -lcomctl32 -lcomdlg32 -lgdi32 -luser32 -lshell32 -ldwmapi

# Модули по слоям
CORE_SRC = $(wildcard $(SRC)/expr/*.c) $(wildcard $(SRC)/numeric/*.c) $(wildcard $(SRC)/scene/*.c) \
           $(SRC)/platform/par_win32.c
APP_SRC  = $(CORE_SRC) $(wildcard $(SRC)/output/*.c) $(SRC)/platform/log_win32.c $(wildcard $(SRC)/ui/*.c)

obj = $(patsubst $(SRC)/%.c,$(OBJDIR)/%.o,$(1))
CORE_OBJ = $(call obj,$(CORE_SRC))
APP_OBJ  = $(call obj,$(APP_SRC)) build/app.res.o

all: build/grapher.exe

$(OBJDIR)/%.o: $(SRC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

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

clean:
	rm -rf build

-include $(patsubst %.o,%.d,$(APP_OBJ))

.PHONY: all test bench clean
