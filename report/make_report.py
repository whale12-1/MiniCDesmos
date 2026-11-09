"""Сборка отчёта report/Отчёт_графики_функций.docx (python-docx).

Оформление: A4, поля 30/15/20/20 мм, Times New Roman 14 pt, межстрочный 1.5,
абзацный отступ 1.25 см, нумерация страниц внизу по центру (кроме титульного),
автоматическое оглавление (обновляется Word при открытии).
Изображения: report/figures/fig_*.png (блок-схемы, python report/flowcharts.py),
report/data/shots/*.png (скриншоты). Результаты тестов: report/data/test_results.txt,
report/data/bench.txt (вывод mingw32-make test / bench).
"""
import io
import re
import sys
from pathlib import Path

from docx import Document
from docx.enum.section import WD_SECTION
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_BREAK
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Mm, Pt, RGBColor
from PIL import Image

REPORT = Path(__file__).resolve().parent
FIGURES = REPORT / "figures"
DOCS = REPORT / "data"
SHOTS = DOCS / "shots"
FONT = "Times New Roman"

fig_no = 0
tab_no = 0


# ---------------------------------------------------------------- оформление
def set_font(run, size=None, bold=None, italic=None, name=FONT, color=None):
    run.font.name = name
    rpr = run._element.get_or_add_rPr()
    rfonts = rpr.find(qn("w:rFonts"))
    if rfonts is None:
        rfonts = OxmlElement("w:rFonts")
        rpr.append(rfonts)
    for a in ("w:ascii", "w:hAnsi", "w:cs", "w:eastAsia"):
        rfonts.set(qn(a), name)
    if size:
        run.font.size = Pt(size)
    if bold is not None:
        run.font.bold = bold
    if italic is not None:
        run.font.italic = italic
    if color:
        run.font.color.rgb = RGBColor.from_string(color)


def style_setup(doc):
    st = doc.styles["Normal"]
    st.font.name = FONT
    st.font.size = Pt(14)
    rpr = st.element.get_or_add_rPr()
    rf = rpr.find(qn("w:rFonts"))
    if rf is None:
        rf = OxmlElement("w:rFonts")
        rpr.append(rf)
    for a in ("w:ascii", "w:hAnsi", "w:cs", "w:eastAsia"):
        rf.set(qn(a), FONT)
    pf = st.paragraph_format
    pf.line_spacing = 1.5
    pf.space_before = Pt(0)
    pf.space_after = Pt(0)
    pf.first_line_indent = Cm(1.25)
    pf.alignment = WD_ALIGN_PARAGRAPH.JUSTIFY
    for lvl, size in ((1, 16), (2, 14), (3, 14)):
        h = doc.styles[f"Heading {lvl}"]
        h.font.name = FONT
        h.font.size = Pt(size)
        h.font.bold = True
        h.font.italic = False
        h.font.color.rgb = RGBColor(0, 0, 0)
        hr = h.element.get_or_add_rPr()
        f = hr.find(qn("w:rFonts"))
        if f is None:
            f = OxmlElement("w:rFonts")
            hr.append(f)
        for a in ("w:ascii", "w:hAnsi", "w:cs", "w:eastAsia"):
            f.set(qn(a), FONT)
        hp = h.paragraph_format
        hp.space_before = Pt(18 if lvl == 1 else 12)
        hp.space_after = Pt(12 if lvl == 1 else 6)
        hp.keep_with_next = True
        hp.first_line_indent = Cm(1.25) if lvl > 1 else Cm(0)
        hp.alignment = WD_ALIGN_PARAGRAPH.CENTER if lvl == 1 else WD_ALIGN_PARAGRAPH.LEFT
        hp.line_spacing = 1.15


def add_field(par, instr):
    r = par.add_run()
    b = OxmlElement("w:fldChar")
    b.set(qn("w:fldCharType"), "begin")
    t = OxmlElement("w:instrText")
    t.set(qn("xml:space"), "preserve")
    t.text = instr
    s = OxmlElement("w:fldChar")
    s.set(qn("w:fldCharType"), "separate")
    txt = OxmlElement("w:t")
    txt.text = "1"
    e = OxmlElement("w:fldChar")
    e.set(qn("w:fldCharType"), "end")
    r._element.append(b)
    r2 = par.add_run()
    r2._element.append(t)
    r3 = par.add_run()
    r3._element.append(s)
    r4 = par.add_run()
    r4._element.append(txt)
    r5 = par.add_run()
    r5._element.append(e)
    for rr in (r, r2, r3, r4, r5):
        set_font(rr, 12)


def p(doc, text="", bold=False, italic=False, align=None, indent=True, size=None, after=0, keep=False):
    par = doc.add_paragraph()
    if not indent:
        par.paragraph_format.first_line_indent = Cm(0)
    if align == "center":
        par.alignment = WD_ALIGN_PARAGRAPH.CENTER
    elif align == "right":
        par.alignment = WD_ALIGN_PARAGRAPH.RIGHT
    elif align == "left":
        par.alignment = WD_ALIGN_PARAGRAPH.LEFT
    if after:
        par.paragraph_format.space_after = Pt(after)
    if keep:
        par.paragraph_format.keep_with_next = True
    # простая разметка: **жирный**, `код`
    for part in re.split(r"(\*\*[^*]+\*\*|`[^`]+`)", text):
        if not part:
            continue
        if part.startswith("**"):
            r = par.add_run(part[2:-2])
            set_font(r, size, bold=True, italic=italic)
        elif part.startswith("`"):
            r = par.add_run(part[1:-1])
            set_font(r, (size or 14) - 2, name="Consolas")
        else:
            r = par.add_run(part)
            set_font(r, size, bold=bold, italic=italic)
    return par


def bullets(doc, items, numbered=False):
    for i, it in enumerate(items, 1):
        par = p(doc, (f"{i}) " if numbered else "– ") + it, indent=False)
        par.paragraph_format.left_indent = Cm(1.25)
        par.paragraph_format.first_line_indent = Cm(-0.6)


def code(doc, text, size=10):
    for ln in text.strip("\n").split("\n"):
        par = doc.add_paragraph()
        pf = par.paragraph_format
        pf.first_line_indent = Cm(0)
        pf.left_indent = Cm(1.0)
        pf.line_spacing = 1.0
        pf.alignment = WD_ALIGN_PARAGRAPH.LEFT
        r = par.add_run(ln if ln else " ")
        set_font(r, size, name="Consolas")


def png_for_doc(path, max_w=1600):
    """Сжатие скриншота (программа пишет PNG без сжатия) и ограничение ширины."""
    im = Image.open(path).convert("RGB")
    if im.width > max_w:
        im = im.resize((max_w, round(im.height * max_w / im.width)), Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, "PNG", optimize=True)
    buf.seek(0)
    return buf


def figure(doc, path, caption, width_cm=16.0):
    global fig_no
    fig_no += 1
    par = doc.add_paragraph()
    par.alignment = WD_ALIGN_PARAGRAPH.CENTER
    par.paragraph_format.first_line_indent = Cm(0)
    par.paragraph_format.keep_with_next = True
    par.paragraph_format.space_before = Pt(6)
    par.add_run().add_picture(png_for_doc(path), width=Cm(width_cm))
    cap = p(doc, f"Рисунок {fig_no} — {caption}", align="center", indent=False, size=12, after=8)
    return fig_no


def table(doc, header, rows, widths_cm, caption, size=11):
    global tab_no
    tab_no += 1
    cp = p(doc, f"Таблица {tab_no} — {caption}", indent=False, align="left", size=12, keep=True)
    cp.paragraph_format.space_before = Pt(6)
    t = doc.add_table(rows=1 + len(rows), cols=len(header))
    t.style = "Table Grid"
    t.alignment = WD_TABLE_ALIGNMENT.CENTER
    for ci, h in enumerate(header):
        cell = t.rows[0].cells[ci]
        cell.text = ""
        r = cell.paragraphs[0].add_run(h)
        set_font(r, size, bold=True)
        cell.paragraphs[0].alignment = WD_ALIGN_PARAGRAPH.CENTER
        shd = OxmlElement("w:shd")
        shd.set(qn("w:val"), "clear")
        shd.set(qn("w:color"), "auto")
        shd.set(qn("w:fill"), "E7ECF3")
        cell._tc.get_or_add_tcPr().append(shd)
    for ri, row in enumerate(rows, 1):
        for ci, val in enumerate(row):
            cell = t.rows[ri].cells[ci]
            cell.text = ""
            par = cell.paragraphs[0]
            par.paragraph_format.first_line_indent = Cm(0)
            par.paragraph_format.line_spacing = 1.0
            par.alignment = WD_ALIGN_PARAGRAPH.LEFT
            mono = isinstance(val, str) and val.startswith("`") and val.endswith("`")
            r = par.add_run(val[1:-1] if mono else str(val))
            set_font(r, size - (1 if mono else 0), name="Consolas" if mono else FONT)
    for row in t.rows:
        for ci, w in enumerate(widths_cm):
            row.cells[ci].width = Cm(w)
            for par in row.cells[ci].paragraphs:
                par.paragraph_format.first_line_indent = Cm(0)
                par.paragraph_format.line_spacing = 1.0
    doc.add_paragraph().paragraph_format.first_line_indent = Cm(0)
    return tab_no


def page_break(doc):
    doc.add_paragraph().add_run().add_break(WD_BREAK.PAGE)


# ---------------------------------------------------------------- содержимое
def title_page(doc):
    c = lambda t, size=14, bold=False, after=0: p(doc, t, align="center", indent=False, size=size, bold=bold, after=after)
    c("МИНИСТЕРСТВО НАУКИ И ВЫСШЕГО ОБРАЗОВАНИЯ РОССИЙСКОЙ ФЕДЕРАЦИИ", 12)
    c("Федеральное государственное бюджетное образовательное учреждение высшего образования", 12)
    c("«Московский авиационный институт", 12, True)
    c("(национальный исследовательский университет)»", 12, True, after=6)
    c("Институт № 3 «Системы управления, информатика и электроэнергетика»", 12)
    c("Кафедра ______________________________________", 12)
    for _ in range(5):
        c("")
    c("ОТЧЁТ", 16, True, after=6)
    c("по проектной деятельности", 14)
    c("на тему", 14)
    c("«Разработка программы на языке C для построения", 14, True)
    c("графиков заданных математических выражений»", 14, True, after=6)
    c("Вариант: сохранение графиков в формате SVG; сохранение отдельного графика "
      "с его настройками; масштабирование и перемещение", 12)
    for _ in range(5):
        c("")
    rows = [("Выполнили студенты группы М3О-211БВ-25:", ""),
            ("", "______________________  /  ________________"),
            ("", "______________________  /  ________________"),
            ("", "______________________  /  ________________"),
            ("", "______________________  /  ________________"),
            ("Руководитель:", "______________________  /  ________________"),
            ("Оценка: ____________", "Дата: «____» ______________ 2026 г.")]
    for left, right in rows:
        par = p(doc, "", indent=False, align="left", size=13)
        par.paragraph_format.left_indent = Cm(6.5)
        r = par.add_run(left if left else right)
        set_font(r, 13)
    for _ in range(4):
        c("")
    c("Москва 2026", 14)
    page_break(doc)


def toc(doc):
    p(doc, "СОДЕРЖАНИЕ", bold=True, align="center", indent=False, after=12)
    par = doc.add_paragraph()
    par.paragraph_format.first_line_indent = Cm(0)
    add_field(par, 'TOC \\o "1-2" \\h \\z \\u')
    r = par.add_run("  (если оглавление не отобразилось — нажмите F9 или «Обновить поле»)")
    set_font(r, 10, italic=True, color="808080")
    page_break(doc)


def read_text(name, default=""):
    f = DOCS / name
    return f.read_text(encoding="utf-8") if f.exists() else default


def build():
    doc = Document()
    sec = doc.sections[0]
    sec.page_width, sec.page_height = Mm(210), Mm(297)
    sec.left_margin, sec.right_margin = Mm(30), Mm(15)
    sec.top_margin, sec.bottom_margin = Mm(20), Mm(20)
    sec.different_first_page_header_footer = True
    style_setup(doc)
    fp = sec.footer.paragraphs[0]
    fp.alignment = WD_ALIGN_PARAGRAPH.CENTER
    fp.paragraph_format.first_line_indent = Cm(0)
    add_field(fp, "PAGE")
    # обновить поля (оглавление) при открытии
    upd = OxmlElement("w:updateFields")
    upd.set(qn("w:val"), "true")
    doc.settings.element.append(upd)

    title_page(doc)
    toc(doc)
    import report_content as rc  # текст разделов
    rc.write(doc, sys.modules[__name__])
    out = REPORT / "Отчёт_графики_функций.docx"
    doc.save(out)
    print("saved", out)


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    build()
