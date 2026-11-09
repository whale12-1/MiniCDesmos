"""Блок-схемы для отчёта (ГОСТ 19.701-90) в SVG: report/figures/fig_*.svg.

Фигуры: терминатор, процесс, решение, ввод-вывод, предопределённый процесс,
границы цикла. Координаты заданы явно, линии — ортогональные со стрелками.
"""
from pathlib import Path

FONT = "Arial"
FS = 13


class Chart:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.items = []

    # ---------- примитивы ----------
    def text(self, cx, cy, s, size=FS, anchor="middle"):
        lines = s.split("\n")
        y0 = cy - (len(lines) - 1) * (size + 3) / 2 + size * 0.36
        for i, ln in enumerate(lines):
            ln = ln.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
            self.items.append(f'<text x="{cx:.1f}" y="{y0 + i * (size + 3):.1f}" font-size="{size}" '
                              f'text-anchor="{anchor}">{ln}</text>')

    def shape(self, kind, cx, cy, w, h, s):
        x, y = cx - w / 2, cy - h / 2
        st = 'fill="#ffffff" stroke="#000" stroke-width="1.4"'
        if kind == "term":
            self.items.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{h/2}" {st}/>')
        elif kind == "proc":
            self.items.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" {st}/>')
        elif kind == "pre":
            self.items.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" {st}/>')
            self.items.append(f'<path d="M{x+10} {y}V{y+h}M{x+w-10} {y}V{y+h}" {st}/>')
        elif kind == "io":
            k = 14
            self.items.append(f'<path d="M{x+k} {y}H{x+w}L{x+w-k} {y+h}H{x}Z" {st}/>')
        elif kind == "dec":
            self.items.append(f'<path d="M{cx} {y}L{x+w} {cy}L{cx} {y+h}L{x} {cy}Z" {st}/>')
        elif kind == "loop0":  # начало цикла: срезаны верхние углы
            k = 12
            self.items.append(f'<path d="M{x+k} {y}H{x+w-k}L{x+w} {y+k}V{y+h}H{x}V{y+k}Z" {st}/>')
        elif kind == "loop1":  # конец цикла: срезаны нижние углы
            k = 12
            self.items.append(f'<path d="M{x} {y}H{x+w}V{y+h-k}L{x+w-k} {y+h}H{x+k}L{x} {y+h-k}Z" {st}/>')
        self.text(cx, cy, s)

    def line(self, pts, arrow=True, label=None, lpos=None):
        d = "M" + " L".join(f"{x:.1f} {y:.1f}" for x, y in pts)
        mk = ' marker-end="url(#ar)"' if arrow else ""
        self.items.append(f'<path d="{d}" fill="none" stroke="#000" stroke-width="1.3"{mk}/>')
        if label:
            lx, ly = lpos if lpos else (pts[0][0] + 6, pts[0][1] + 14)
            self.text(lx, ly, label, size=12, anchor="start")

    def svg(self, title):
        head = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
                f'viewBox="0 0 {self.w} {self.h}" font-family="{FONT}">\n<title>{title}</title>\n'
                '<defs><marker id="ar" viewBox="0 0 10 10" refX="10" refY="5" markerWidth="9" markerHeight="9" '
                'orient="auto-start-reverse"><path d="M0 1L10 5L0 9z" fill="#000"/></marker></defs>\n'
                f'<rect width="{self.w}" height="{self.h}" fill="#fff"/>\n')
        return head + "\n".join(self.items) + "\n</svg>\n"


def main_algorithm():
    c = Chart(760, 1060)
    X = 250
    W, H = 300, 52
    ys = {}

    def node(key, kind, y, s, w=W, h=H, x=X):
        ys[key] = (x, y, w, h)
        c.shape(kind, x, y, w, h, s)

    node("start", "term", 40, "Начало", 160, 40)
    node("init", "proc", 120, "Открыть журнал grapher.log,\nсоздать окно и элементы управления")
    node("ini", "proc", 205, "Загрузить настройки grapher.ini\n(выражения, цвета, толщины, вид)")
    node("plotA", "pre", 290, "Построение графиков\n(подпрограмма A)")
    node("wait", "io", 375, "Ожидание события\nпользователя")
    node("d1", "dec", 475, "Нажата\n«Построить»?", 200, 84)
    node("d2", "dec", 590, "Колесо мыши,\nперетаскивание?", 200, 84)
    node("d3", "dec", 705, "Сохранить\nв SVG?", 200, 84)
    node("d4", "dec", 820, "Закрытие\nокна?", 200, 84)
    node("save", "proc", 920, "Сохранить настройки\nв grapher.ini")
    node("end", "term", 1005, "Конец", 160, 40)

    def bottom(k): x, y, w, h = ys[k]; return (x, y + h / 2)
    def top(k): x, y, w, h = ys[k]; return (x, y - h / 2)
    def right(k): x, y, w, h = ys[k]; return (x + w / 2, y)
    def left(k): x, y, w, h = ys[k]; return (x - w / 2, y)

    for a, b in [("start", "init"), ("init", "ini"), ("ini", "plotA"), ("plotA", "wait"), ("wait", "d1")]:
        c.line([bottom(a), top(b)])
    c.line([bottom("d1"), top("d2")], label="нет", lpos=(X + 6, 530))
    c.line([bottom("d2"), top("d3")], label="нет", lpos=(X + 6, 645))
    c.line([bottom("d3"), top("d4")], label="нет", lpos=(X + 6, 760))
    c.line([bottom("d4"), top("save")], label="да", lpos=(X + 6, 875))
    c.line([bottom("save"), top("end")])

    # правые ветви
    RX = 560
    c.shape("pre", RX, 475, 260, 52, "Построение графиков\n(подпрограмма A)")
    c.line([right("d1"), (RX - 130, 475)], label="да", lpos=(right("d1")[0] + 6, 468))
    c.shape("proc", RX, 590, 260, 52, "Изменить центр и масштаб;\nрасчёт сцены и отрисовка")
    c.line([right("d2"), (RX - 130, 590)], label="да", lpos=(right("d2")[0] + 6, 583))
    c.shape("pre", RX, 705, 260, 52, "Экспорт SVG: все графики\nили выбранный (цвет, толщина)")
    c.line([right("d3"), (RX - 130, 705)], label="да", lpos=(right("d3")[0] + 6, 698))
    # возвраты к ожиданию
    BX = 715
    for y in (475, 590, 705):
        c.line([(RX + 130, y), (BX, y)], arrow=False)
    c.line([(BX, 705), (BX, 375), (X + 150 - 7, 375)])
    # нет на закрытии -> к ожиданию слева
    LX = 40
    c.line([left("d4"), (LX, 820), (LX, 375), (X - 150, 375)], label="нет", lpos=(left("d4")[0] - 34, 812))
    return c.svg("Общий алгоритм работы программы")


def plot_algorithm():
    c = Chart(760, 1180)
    X, W, H = 300, 340, 52
    ys = {}

    def node(key, kind, y, s, w=W, h=H, x=X):
        ys[key] = (x, y, w, h)
        c.shape(kind, x, y, w, h, s)

    node("start", "term", 40, "Начало A", 160, 40)
    node("read", "io", 115, "Прочитать текст из поля ввода\n(UTF-16 → UTF-8)")
    node("lex", "proc", 200, "Разбить на строки, отбросить комментарии;\nлексический анализ")
    node("parse", "proc", 285, "Синтаксический анализ (рекурсивный\nспуск) → дерево выражения (AST)")
    node("subst", "proc", 370, "Подстановка констант и функций\nпользователя, проверка циклов")
    node("err", "dec", 470, "Ошибки\nввода?", 200, 84)
    node("cls", "proc", 570, "Классификация строки:\ny = f(x), x = g(y) или F(x, y) = 0")
    node("comp", "proc", 655, "Символьная производная; компиляция\nв байткод (свёртка, CSE, регистры)")
    node("loop0", "loop0", 740, "Для каждого графика\n(параллельно в пуле потоков)")
    node("curve", "proc", 825, "Кривая: адаптивная выборка или\nmarching squares (неявные)")
    node("roots", "pre", 910, "Пересечения с осями\n(подпрограмма B)")
    node("loop1", "loop1", 995, "Конец цикла")
    node("draw", "proc", 1075, "Сетка и деления; отрисовка осей, кривых,\nточек; обновление таблиц")
    node("end", "term", 1150, "Конец A", 160, 40)

    def bottom(k): x, y, w, h = ys[k]; return (x, y + h / 2)
    def top(k): x, y, w, h = ys[k]; return (x, y - h / 2)

    seq = ["start", "read", "lex", "parse", "subst", "err", "cls", "comp", "loop0", "curve", "roots", "loop1",
           "draw", "end"]
    for a, b in zip(seq, seq[1:]):
        if a == "err":
            c.line([bottom(a), top(b)], label="нет", lpos=(X + 6, 525))
        else:
            c.line([bottom(a), top(b)])
    RX = 610
    c.shape("io", RX, 470, 250, 70, "Сообщение: строка, символ,\nтекст ошибки; выделить\nфрагмент; запись в журнал")
    c.line([(X + 100, 470), (RX - 125, 470)], label="да", lpos=(X + 106, 463))
    c.line([(RX, 505), (RX, 535), (X + 170 + 30, 535), (X + 170 + 30, 570), (X + 170, 570)])
    c.text(RX - 10, 525 + 26, "остальные строки строятся", size=11)
    return c.svg("Подпрограмма A: построение графиков")


def roots_algorithm():
    c = Chart(830, 1240)
    X, W, H = 335, 330, 52
    ys = {}

    def node(key, kind, y, s, w=W, h=H, x=X):
        ys[key] = (x, y, w, h)
        c.shape(kind, x, y, w, h, s)

    node("start", "term", 40, "Начало B", 160, 40)
    node("grid", "proc", 120, "Вычислить f и f′ в N + 1 узлах\nотрезка [a, b] (пакетно, N = 4·ширина)")
    node("zero", "proc", 205, "Точные нули в узлах; отрезки f ≡ 0\n(границы уточнить бисекцией)")
    node("loop0", "loop0", 290, "Для каждого интервала\n[tᵢ, tᵢ₊₁] сетки")
    node("dedge", "dec", 385, "f конечна\nлишь на одном\nконце?", 200, 90)
    node("dcrit", "dec", 505, "f′ меняет\nзнак?", 200, 84)
    node("dsign", "dec", 625, "f меняет знак\nна подотрезке?", 210, 88)
    node("refine", "pre", 735, "Уточнение: регула фальси (Иллинойс)\n+ бисекция в порядковом пространстве\nдо двух соседних double", 330, 70)
    node("djump", "dec", 850, "Перепад f на\nсоседях много\nменьше исходного?", 220, 100)
    node("cross", "proc", 960, "Корень: выбрать из соседей ближайший\n(|f| в 80-битной точности)")
    node("loop1", "loop1", 1045, "Конец цикла")
    node("sort", "proc", 1125, "Сортировка, удаление дублей")
    node("end", "term", 1200, "Конец B", 160, 40)

    def bottom(k): x, y, w, h = ys[k]; return (x, y + h / 2)
    def top(k): x, y, w, h = ys[k]; return (x, y - h / 2)

    for a, b in [("start", "grid"), ("grid", "zero"), ("zero", "loop0"), ("loop0", "dedge"), ("refine", "djump"),
                 ("cross", "loop1"), ("loop1", "sort"), ("sort", "end")]:
        c.line([bottom(a), top(b)])
    c.line([bottom("dedge"), top("dcrit")], label="нет", lpos=(X + 6, 446))
    c.line([bottom("dcrit"), top("dsign")], label="нет", lpos=(X + 6, 563))
    c.line([bottom("dsign"), top("refine")], label="да", lpos=(X + 6, 685))
    c.line([bottom("djump"), top("cross")], label="да", lpos=(X + 6, 916))

    RX = 665
    c.shape("proc", RX, 385, 250, 52, "Граница области определения\n(бисекция по конечности f)")
    c.line([(X + 100, 385), (RX - 125, 385)], label="да", lpos=(X + 106, 378))
    c.line([(RX, 411), (RX, 455), (X, 455)], arrow=False)
    c.shape("proc", RX, 505, 250, 52, "Критическая точка c: f′(c) = 0\n(тот же метод уточнения)")
    c.line([(X + 100, 505), (RX - 125, 505)], label="да", lpos=(X + 106, 498))
    c.shape("dec", RX, 620, 230, 96, "|f(c)| ≤ оценки\nпогрешности\nвычисления f?")
    c.line([(RX, 531), (RX, 572)])
    c.shape("proc", RX, 735, 230, 52, "Корень касания\n(чётной кратности)")
    c.line([(RX, 668), (RX, 709)], label="да", lpos=(RX + 6, 690))
    c.line([(RX + 115, 620), (805, 620), (805, 1055), (X + 165, 1055)], label="нет", lpos=(RX + 120, 612))
    c.line([(RX, 761), (RX, 1032), (X + 165, 1032)])
    # f не меняет знак -> конец цикла (слева)
    LX = 30
    c.line([(X - 105, 625), (LX, 625), (LX, 1045), (X - 165, 1045)], label="нет", lpos=(X - 140, 617))
    c.shape("proc", 112, 850, 120, 52, "Разрыв\n(полюс, скачок)")
    c.line([(X - 110, 850), (172, 850)], label="нет", lpos=(182, 842))
    c.line([(112, 876), (112, 1045)], arrow=False)
    return c.svg("Подпрограмма B: поиск пересечений с осью")


def architecture():
    c = Chart(820, 560)
    st = 'fill="#f3f6fb" stroke="#000" stroke-width="1.3"'

    def box(x, y, w, h, title, body):
        c.items.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" {st}/>')
        c.text(x + w / 2, y + 18, title, size=14)
        c.text(x + w / 2, y + h / 2 + 12, body, size=12)

    box(20, 20, 780, 90, "Графический интерфейс — ui/ (Win32 API, Common Controls v6)",
        "поле ввода · кнопки · список графиков (цвет, толщина, видимость) · таблица пересечений\n"
        "сообщения об ошибках · холст: масштаб колесом, перемещение мышью · меню · пакетный режим")
    box(20, 150, 250, 110, "Выражения — expr/", "лексер, рекурсивный спуск, AST,\nопределения пользователя,\n"
        "производная, компилятор, VM")
    box(285, 150, 250, 110, "Сцена — scene/", "графики, пересечения с осями,\nсетка и деления, вид\n"
        "(центр и масштаб), формат чисел")
    box(550, 150, 250, 110, "Вывод — output/", "render.c + raster.c — холст\n(сглаживание, текст GDI)\n"
        "svg.c — SVG, png.c — PNG")
    box(20, 300, 515, 100, "Численные методы — numeric/",
        "адаптивная выборка y(x), x(y) · разрывы и границы ООФ · marching squares\n"
        "корни: регула фальси + порядковая бисекция, касания, оценка погрешности")
    box(550, 300, 250, 100, "Журнал — platform/log_win32.c", "grapher.log, UTF-8:\nвремя, уровень, категория\n"
        "(ввод, вычисление, отрисовка)")
    box(20, 440, 515, 90, "Параллельность — platform/par_win32.c", "пул потоков Windows (TP_WORK),\nатомарная раздача задач")
    box(550, 440, 250, 90, "Стандартная библиотека C", "math.h (double, long double),\nstdio, stdlib, string")

    def arr(x1, y1, x2, y2):
        c.line([(x1, y1), (x2, y2)])

    arr(145, 110, 145, 150)
    arr(410, 110, 410, 150)
    arr(675, 110, 675, 150)
    arr(270, 205, 285, 205)
    arr(535, 205, 550, 205)
    arr(410, 260, 410, 300)
    arr(145, 260, 145, 300)
    arr(675, 110 + 0, 675, 150)
    arr(275, 400, 275, 440)
    arr(675, 260, 675, 300)
    return c.svg("Структура программы")


if __name__ == "__main__":
    out = Path(__file__).resolve().parent / "figures"
    out.mkdir(exist_ok=True)
    for name, fn in [("fig_main", main_algorithm), ("fig_plot", plot_algorithm), ("fig_roots", roots_algorithm),
                     ("fig_arch", architecture)]:
        (out / f"{name}.svg").write_text(fn(), encoding="utf-8")
        print("written", name)
