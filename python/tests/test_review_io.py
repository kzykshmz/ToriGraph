"""Regression tests for project I/O and script export (review round 1)."""

from __future__ import annotations

import ast
import base64
import os
import re
import stat
import time
import zipfile
import zlib
from pathlib import Path
from typing import Any, Dict, Iterator

import pytest

import torigraph as tg


@pytest.fixture()
def fresh_app(torigraph_exe: Path) -> Iterator[tg.Session]:
    """A session of its own: the tests replace the project."""
    with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
        app.new_project(force=True)
        yield app


def _right_colors(app: tg.Session, graph: str) -> Dict[str, Any]:
    right = app.call("graph.inspect", graph=graph)["layers"][0]["axes"]["right"]
    return {k: v for k, v in right.items() if "color" in k}


def test_right_axis_and_titles_survive_undo_and_reopen(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    c = app.create_table({"x": [1.0, 2, 3, 4], "y": [1.0, 4, 9, 16], "z": [3.0, 1, 4, 1]}, name="C")
    h = app.plot_xy(c, "x", ["y", "z"], graph_name="H")
    h.set_curve_style(1, y_axis="right", color="#ff0000")
    before_h = _right_colors(app, "H")
    title = "T <-- 5\nz"
    h.set_axis("x", title=title)
    h.set_title("Al<5%\nZn")
    h.set_axis("y", max=50)
    app.undo(graph="H")

    def titles() -> tuple:
        layer = app.call("graph.inspect", graph="H")["layers"][0]
        return layer["axes"]["x"]["title"], layer["title"]

    assert titles() == (title, "Al<5%\nZn")
    assert _right_colors(app, "H") == before_h
    # Building other graphs adds worksheets; that must not recolour H either.
    app.plot_histogram_cumulative(c, "y", graph_name="K")
    app.plot_pareto(c, "x", "y", graph_name="P")
    assert _right_colors(app, "H") == before_h
    before = {n: _right_colors(app, n) for n in ("H", "K", "P")}
    prj = tmp_path / "axes.sciprj"
    app.save_project(prj)
    app.open_project(prj, force=True)
    assert {n: _right_colors(app, n) for n in ("H", "K", "P")} == before
    assert titles() == (title, "Al<5%\nZn")


def test_to_python_keeps_percent_digits_in_user_text(fresh_app: tg.Session) -> None:
    app = fresh_app
    title, text, column = "wt%2 A%1", "95%1 text %L1 50%\uff11", "e%3%2"
    t = app.create_table({"x": [1.0, 2, 3], "y": [1.0, 4, 9], column: [0.1, 0.2, 0.3]}, name="T")
    g = app.plot_xy(t, "x", "y", graph_name="G", y_err=column)
    g.set_title(title)
    g.add_text(text, 2, 3)
    script = g.to_python_script()
    literals = {
        n.value
        for n in ast.walk(ast.parse(script))
        if isinstance(n, ast.Constant) and isinstance(n.value, str)
    }
    assert {title, text, column} <= literals, script


def test_append_into_untitled_project_does_not_adopt_the_file(
    fresh_app: tg.Session, tmp_path: Path
) -> None:
    app = fresh_app
    app.create_table({"x": [1.0, 2.0]}, name="Library")
    library = tmp_path / "library.sciprj"
    app.save_project(library)
    app.new_project(force=True)
    content = library.read_bytes()
    app.create_table({"x": [7.0]}, name="Mine")
    app.open_project(library, append=True)
    with pytest.raises(tg.ToriGraphError):
        app.save_project()  # still untitled: a path is required
    assert library.read_bytes() == content


# --- review round 2 ---------------------------------------------------------------------------


@pytest.mark.parametrize(
    "ref", ['cell("D",i-1)', 'col("D",i-1)', "D[i-1]", 'cell(i-1,"D")', "col(4)[i-1]"]
)
def test_formula_reads_the_rows_above_it(fresh_app: tg.Session, ref: str) -> None:
    n = [1.0, 2, 3, 4]
    t = fresh_app.create_table({"A": n, "B": n, "C": n, "D": [0.0] * 4}, name="T")
    result = t.set_formula("D", f"if(i==1,A,{ref}+A)")
    assert result["formula_error"] == ""
    assert t.get_column("D") == [1, 3, 6, 10]
    fresh_app.call("table.recalculate", table="T")
    assert t.get_column("D") == [1, 3, 6, 10]
    t.set_column("A", [2.0, 2, 2, 2])
    assert t.get_column("D") == [2, 4, 6, 8]


def test_formula_reading_rows_not_calculated_yet_is_circular(fresh_app: tg.Session) -> None:
    t = fresh_app.create_table({"A": [1.0, 2, 3, 4], "D": [5.0, 6, 7, 8]}, name="T")
    for formula in ("D[i]*2", "if(i==4,A,D[i+1]+A)"):
        for _ in range(2):
            assert "Circular reference" in t.set_formula("D", formula)["formula_error"]
            assert t.get_column("D") == [5, 6, 7, 8]
    # a start value typed into the column itself stays as it is
    assert t.set_formula("D", "if(i==1,D[1],D[i-1]*2)")["formula_error"] == ""
    assert t.get_column("D") == [5, 10, 20, 40]


def test_formula_may_continue_on_the_next_line(fresh_app: tg.Session) -> None:
    t = fresh_app.create_table({"A": [1.0, 2], "B": [10.0, 20], "C": [0.0, 0]}, name="T")
    for formula, expected in (
        ("if(A>1,\n A,\n B)", [10, 2]),
        ("if(\n  A>1, # condition\n  A,\n  B\n)", [10, 2]),
        ("A +\n B", [11, 22]),
        ("(A\n + B)", [11, 22]),
        ("max(B\n -A, 1)", [9, 18]),
        ("x=A*2\nx+B", [12, 24]),
        ("x=A*2;\n-x", [-2, -4]),
    ):
        assert t.set_formula("C", formula)["formula_error"] == "", formula
        assert t.get_column("C") == expected, formula


def test_scattered_empty_cells_take_linear_time(fresh_app: tg.Session, tmp_path: Path) -> None:
    n = 40000  # took 20 to 30 s for each of the steps
    y = [float(i) if i % 2 else None for i in range(n)]
    csv = tmp_path / "gaps.csv"
    rows = "".join(f"{i},{'' if v is None else v}\n" for i, v in enumerate(y))
    csv.write_text("x,y\n" + rows, encoding="utf-8")
    start = time.monotonic()
    t = fresh_app.import_csv(csv)
    assert t.get_column("y") == y
    u = fresh_app.create_table({"x": list(range(n)), "y": y, "z": y}, name="U")
    u.set_formula("z", "y*2")
    assert u.get_column("z") == [None if v is None else 2 * v for v in y]
    elapsed = time.monotonic() - start
    assert elapsed < 15, f"{elapsed:.1f} s"


TEST_DATA = Path(__file__).resolve().parents[2] / "test"


def test_opj_columns_with_a_few_texts_stay_numeric(
    fresh_app: tg.Session, tmp_path: Path
) -> None:
    app = fresh_app
    app.import_opj(TEST_DATA / "USstates.opj")
    t = app.table("USstates")
    assert [c["mode"] for c in t.info()["columns"]] == ["numeric", "numeric"]
    assert sum(v is not None for v in t.get_column("A")) == 8827
    t.export_csv(tmp_path / "us.csv")  # the texts are kept in the empty cells
    lines = (tmp_path / "us.csv").read_text(encoding="utf-8-sig").splitlines()
    assert lines.count("--,--") == 484
    curve = app.call("graph.get_info", graph="Graph1")["layers"][0]["curves"][0]
    assert -180 < curve["x_min"] < curve["x_max"] < -60
    assert 15 < curve["y_min"] < curve["y_max"] < 75


def _write_opju(path: Path, xml: str, encoding: str = "utf-8") -> Path:
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("Project.xml", xml.encode(encoding))
    return path


def test_missing_cells_of_origin_matrices_are_empty(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    app.import_opj(TEST_DATA / "Histo.opj")
    cells = app.matrix("Sdp900001a").get_data()
    flat = [v for row in cells for v in row]
    assert sum(v is None or v != v for v in flat) == 34 and 0.0 not in flat
    app.new_project(force=True)
    app.import_opj(
        _write_opju(
            tmp_path / "m.opju",
            '<OriginProject><Matrix name="M1" rows="2" cols="3">'
            "<Data>1 -- 3\n-1.23456789e-300 5 0</Data></Matrix></OriginProject>",
        )
    )
    rows = app.matrix("M1").get_data()
    assert [[None if v is None or v != v else v for v in r] for r in rows] == [
        [1, None, 3],
        [None, 5, 0],
    ]


def test_codec_of_import_opj(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    xml = (
        '<OriginProject><Spreadsheet name="Zb"><Column name="A" type="X"><Data>1,2</Data></Column>'
        '<Column name="Größe" type="Y"><Data>3,4</Data></Column></Spreadsheet></OriginProject>'
    )
    old = _write_opju(tmp_path / "cp1252.opju", xml, "cp1252")
    utf8 = _write_opju(tmp_path / "utf8.opju", xml)
    for path, codec in ((old, "windows-1252"), (old, "ISO-8859-1"), (utf8, "Shift-JIS")):
        app.new_project(force=True)
        app.import_opj(path, codec=codec)
        assert app.table("Zb").info()["columns"][1]["name"] == "Größe"
    for path in (old, TEST_DATA / "Histo.opj"):
        with pytest.raises(tg.ToriGraphError, match="no-such-codec"):
            app.import_opj(path, codec="no-such-codec")


def test_note_text_is_saved_unchanged(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    app.create_table({"x": [1.0]}, name="A")
    prj = tmp_path / "note.sciprj"
    app.save_project(prj)
    text = prj.read_text(encoding="utf-8")
    geometry = next(line for line in text.splitlines() if line.startswith("geometry\t"))
    body = "\n    Al 5.5\tZn 2.5\n    Al 6.0\tZn 2.0  \n\n"
    note = (
        f"<note>\nNotes1\t2026-01-01 00:00:00\n{geometry}\nWindowLabel\t\t2\nAutoExec\t0\n"
        f"<content>\n{body}\n</content>\n</note>\n"
    )
    at = text.rindex("</folder>") if "</folder>" in text else text.index("<log>")
    prj.write_text(
        text[:at].replace("<windows>\t1", "<windows>\t2") + note + text[at:], encoding="utf-8"
    )
    for _ in range(2):
        app.open_project(prj, force=True)
        app.save_project(prj)
        saved = prj.read_text(encoding="utf-8")
        assert saved.split("<content>\n")[1].split("\n</content>")[0] == body


def _write_xlsx(path: Path, cells: str, style_format: str) -> Path:
    main = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
    rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
    pkg = "http://schemas.openxmlformats.org/package/2006"
    ct = "application/vnd.openxmlformats-officedocument.spreadsheetml"
    parts = {
        "[Content_Types].xml": f'<Types xmlns="{pkg}/content-types">'
        '<Default Extension="xml" ContentType="application/xml"/><Default Extension="rels" '
        'ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        f'<Override PartName="/xl/workbook.xml" ContentType="{ct}.sheet.main+xml"/>'
        f'<Override PartName="/xl/worksheets/sheet1.xml" ContentType="{ct}.worksheet+xml"/>'
        f'<Override PartName="/xl/styles.xml" ContentType="{ct}.styles+xml"/></Types>',
        "_rels/.rels": f'<Relationships xmlns="{pkg}/relationships"><Relationship Id="r1" '
        f'Type="{rel}/officeDocument" Target="xl/workbook.xml"/></Relationships>',
        "xl/workbook.xml": f'<workbook xmlns="{main}" xmlns:r="{rel}"><sheets>'
        '<sheet name="S" sheetId="1" r:id="r1"/></sheets></workbook>',
        "xl/_rels/workbook.xml.rels": f'<Relationships xmlns="{pkg}/relationships">'
        f'<Relationship Id="r1" Type="{rel}/worksheet" Target="worksheets/sheet1.xml"/>'
        f'<Relationship Id="r2" Type="{rel}/styles" Target="styles.xml"/></Relationships>',
        "xl/styles.xml": f'<styleSheet xmlns="{main}"><numFmts count="1"><numFmt numFmtId="164" '
        f'formatCode="{style_format}"/></numFmts><cellXfs count="2"><xf numFmtId="0"/>'
        '<xf numFmtId="164" applyNumberFormat="1"/></cellXfs></styleSheet>',
        "xl/worksheets/sheet1.xml": f'<worksheet xmlns="{main}"><sheetData>{cells}</sheetData>'
        "</worksheet>",
    }
    with zipfile.ZipFile(path, "w") as z:
        for name, text in parts.items():
            z.writestr(name, text)
    return path


def test_excel_times_keep_their_milliseconds(fresh_app: tg.Session, tmp_path: Path) -> None:
    def rows(values: list, extra: str = "") -> str:
        out = '<row r="1"><c r="A1" t="inlineStr"><is><t>t</t></is></c></row>'
        for i, v in enumerate(values, 2):
            out += f'<row r="{i}"><c r="A{i}" s="1"><v>{v!r}</v></c></row>'
        return out + extra

    day = 45296.5  # 2024-01-05 12:00
    ms = [day + k * 0.125 / 86400 for k in range(4)]
    expected = [f"2024-01-05 12:00:00.{k * 125:03d}" for k in range(4)]
    book = _write_xlsx(tmp_path / "ms.xlsx", rows(ms), "yyyy/mm/dd hh:mm:ss.000")
    t = fresh_app.import_xlsx(book)[0]
    assert t.get_column("t") == expected
    t.export_csv(tmp_path / "ms.csv")
    assert (tmp_path / "ms.csv").read_text(encoding="utf-8-sig").split("\n")[1:5] == expected
    # in a column of texts, too
    words = "".join(
        f'<row r="{r}"><c r="A{r}" t="inlineStr"><is><t>start</t></is></c></row>' for r in (6, 7, 8)
    )
    book = _write_xlsx(tmp_path / "mixed.xlsx", rows(ms, words), "yyyy/mm/dd hh:mm:ss.000")
    values = fresh_app.import_xlsx(book)[0].get_column("t")
    assert values == ["2024-01-05 12:00:00"] + expected[1:] + ["start"] * 3
    # whole seconds are shown as before
    book = _write_xlsx(tmp_path / "s.xlsx", rows([day, day + 1 / 86400]), "yyyy/mm/dd hh:mm:ss")
    values = fresh_app.import_xlsx(book)[0].get_column("t")
    assert values == ["2024-01-05 12:00:00", "2024-01-05 12:00:01"]


@pytest.mark.skipif(os.name != "nt", reason="':' is an ordinary character elsewhere")
def test_colon_in_an_output_name_is_refused(fresh_app: tg.Session, tmp_path: Path) -> None:
    # Windows writes "12:30.csv" to a hidden stream of the empty file "12".
    app = fresh_app
    t = app.create_table({"x": [1.0, 2, 3], "y": [1.0, 4, 9]}, name="T")
    g = app.plot_xy(t, "x", "y", graph_name="G")
    calls = {
        "csv": lambda p: t.export_csv(p),
        "png": lambda p: g.export(p, dpi=100),
        "pdf": lambda p: g.export(p),
        "sciprj": lambda p: app.save_project(p),
        "sciprj.gz": lambda p: app.save_project(p),
        "py": lambda p: g.to_python(p),
        "emf": lambda p: app.call("graph.export_ole", graph="G", emf_path=str(p)),
        "ole": lambda p: app.call("graph.export_ole", graph="G", ole_path=str(p)),
        "diag.png": lambda p: app.call("app.grab_gui_diagnostic", path=str(p)),
        "shot.png": lambda p: app.call("gui.screenshot", path=str(p)),
    }
    for ext, call in calls.items():
        for name in (f"Ti 12:30.{ext}", f"Ti 12:30/Ti.{ext}"):
            with pytest.raises((tg.ToriGraphError, OSError)):
                call(f"{tmp_path}/{name}")
            assert list(tmp_path.iterdir()) == [], (ext, name)
    # The drive letter, also behind the prefix for long paths, is no problem.
    t.export_csv(tmp_path / "Ti 12.30.csv")
    app.call("table.export_csv", table="T", path="\\\\?\\" + str(tmp_path / "long.csv"))
    assert (tmp_path / "Ti 12.30.csv").read_bytes() == (tmp_path / "long.csv").read_bytes() != b""


@pytest.mark.parametrize("name", ["ro.sciprj", "ro.sciprj.gz"])
def test_read_only_project_is_not_replaced(fresh_app: tg.Session, tmp_path: Path, name: str) -> None:
    app = fresh_app
    t = app.create_table({"x": [1.0, 2, 3]}, name="T")
    prj = tmp_path / name
    app.save_project(prj)
    content = prj.read_bytes()
    prj.chmod(stat.S_IREAD)
    t.set_column("x", [7.0, 8, 9])
    with pytest.raises(tg.ToriGraphError, match="read-only"):
        app.save_project(prj)
    assert prj.read_bytes() == content
    assert not os.access(prj, os.W_OK)
    assert [p.name for p in tmp_path.iterdir()] == [name]
    prj.chmod(stat.S_IREAD | stat.S_IWRITE)
    app.save_project(prj)
    app.open_project(prj, force=True)
    assert app.table("T").get_column("x") == [7.0, 8.0, 9.0]


def test_uxd_with_counts_only_gets_its_angles(fresh_app: tg.Session, tmp_path: Path) -> None:
    counts = [100 + i * i for i in range(20)]
    lines = [" ".join(str(c) for c in counts[i : i + 8]) for i in range(0, 20, 8)]
    f = tmp_path / "c8.uxd"
    f.write_text("_STEPSIZE=0.500000\n_START=10.000000\n_COUNTS\n" + "\n".join(lines) + "\n")
    t = fresh_app.import_csv(f)
    assert t.get_column(0) == pytest.approx([10 + 0.5 * i for i in range(20)])
    assert t.get_column(1) == counts
    f.write_text("_START=10.000000\n_COUNTS\n" + "\n".join(lines) + "\n")
    with pytest.raises(tg.ToriGraphError, match="_STEPSIZE"):
        fresh_app.import_csv(f)


def _set_formula(t: tg.Table, column: str, formula: str) -> None:
    t.add_column(name=column)
    t.set_formula(column, formula)


@pytest.mark.parametrize("name", ["p.sciprj", "p.sciprj.gz"])
@pytest.mark.parametrize("ref", ['col("T2/A")', 'tablecol("T2","A")', 'cell("T2/A",i)'])
def test_formula_on_a_sheet_stored_later_survives_reopening(
    fresh_app: tg.Session, tmp_path: Path, name: str, ref: str
) -> None:
    app = fresh_app
    t1 = app.create_table({"A": [1.0, 2, 3]}, name="T1")
    t2 = app.create_table({"A": [10.0, 20, 30]}, name="T2")
    _set_formula(t1, "F", f"{ref}*2")
    _set_formula(t1, "G", 'col("F")+1')
    _set_formula(t2, "B", 'col("T1/A")+100')
    prj = tmp_path / name
    app.save_project(prj)

    def check(first: str, second: str) -> None:
        t1, t2 = app.table(first), app.table(second)
        assert t1.get_column("F") == [20.0, 40.0, 60.0]
        assert t1.get_column("G") == [21.0, 41.0, 61.0]
        assert t2.get_column("B") == [101.0, 102.0, 103.0]
        for t, c in ((t1, "F"), (t1, "G"), (t2, "B")):
            assert not t.get_meta(c).get("formula_error")
        # ... and the formulas still follow their source
        t2.set_cell(0, "A", 50.0)
        assert t1.get_column("F") == [100.0, 40.0, 60.0]
        assert t1.get_column("G") == [101.0, 41.0, 61.0]

    app.open_project(prj, force=True)
    check("T1", "T2")
    app.open_project(prj, append=True)
    names = [w["name"] for w in app.list_windows("Table")]
    assert len(names) == 4
    check(*sorted(n for n in names if n not in ("T1", "T2")))


def test_formula_on_a_missing_sheet_is_still_marked_after_reopening(
    fresh_app: tg.Session, tmp_path: Path
) -> None:
    app = fresh_app
    t1 = app.create_table({"A": [1.0, 2, 3]}, name="T1")
    app.create_table({"A": [10.0, 20, 30]}, name="T2")
    _set_formula(t1, "F", 'col("T2/A")*2')
    app.close_window("T2")
    prj = tmp_path / "p.sciprj"
    app.save_project(prj)
    app.open_project(prj, force=True)
    assert app.table("T1").get_meta("F").get("formula_error")


_ODD_TEXTS = {
    **{f"control {c:02x}": f"a{chr(c)}b" for c in range(0x20)},
    "delete": "a\x7f\x85b",
    "no character": "a\ufffe\uffffb",
    "byte order mark": "\ufeffab",
    "supplementary": "\U0001f600\U00020bb7",
    "line separators": "a\u2028b\u2029c",
    "cdata end": "a]]>b]]&gt;",
    "entities": "&amp;<b>&#9;\"'",
    "end marks": "</comment></table></folder></note></log><open>1</open>",
    "long": "x" * 200000,
}


@pytest.mark.parametrize("field", ["cell", "name", "units", "comment", "long_name"])
def test_any_text_of_a_sheet_can_be_opened_again(
    fresh_app: tg.Session, tmp_path: Path, field: str
) -> None:
    app = fresh_app
    prj = tmp_path / "p.sciprj"
    for what, text in _ODD_TEXTS.items():
        app.new_project(force=True)
        cells = ["p", text if field == "cell" else "q"]
        t = app.create_table({"x": [1.0, 2.0], "s": cells}, name="T")
        if field in ("name", "units", "comment", "long_name"):
            try:
                t.set_meta(1, **{field: text})
            except tg.ToriGraphError:
                continue  # refused, nothing to save
        before = [t.get_meta(1).get(k) for k in ("name", "units", "comment", "long_name")]
        cells = t.get_column(1)
        app.save_project(prj)
        try:
            app.open_project(prj, force=True)
        except tg.ToriGraphError as e:
            pytest.fail(f"{field}, {what}: {e}")
        t = app.table("T")
        assert t.get_column(0) == [1.0, 2.0], what
        # XML has no way to write most control characters; everything else is kept.
        if not re.search("[\x00-\x08\x0b-\x1f\ufffe\uffff]", text):
            after = [t.get_meta(1).get(k) for k in ("name", "units", "comment", "long_name")]
            assert after == before, what
            assert t.get_column(1) == cells, what


def test_project_with_a_control_character_in_a_comment_opens(
    fresh_app: tg.Session, tmp_path: Path
) -> None:
    """Such files were written by ToriGraph 1.1.0 and older."""
    app = fresh_app
    t = app.create_table({"x": [1.0, 2.0]}, name="T")
    t.set_meta(0, comment="run QQ1")
    app.call("matrix.create", name="M", rows=2, cols=2)
    prj = tmp_path / "p.sciprj"
    app.save_project(prj)
    data = prj.read_bytes()
    assert data.count(b"run QQ1") == 1
    prj.write_bytes(data.replace(b"run QQ1", b"run \x0b\x011"))
    app.open_project(prj, force=True)
    assert app.table("T").get_column(0) == [1.0, 2.0]
    assert app.table("T").get_meta(0)["comment"] == "run 1"


_OLD_PROJECT = """{program} project file
<scripting-lang>\tmuParser
<windows>\t1
<table>
Table1\t3\t2\t2007-01-02 10:00:00
geometry\t0\t0\t500\t350
header\t1[X]\t2[Y]
ColWidth\t100\t100
<com>
</com>
ColType\t0;0/6\t0;0/6
Comments\t\t
WindowLabel\t\t2
<data>
0\t{0}\t{1}
1\t{2}\t{3}
2\t{4}\t{5}
</data>
</table>
<log>
</log>
"""


@pytest.mark.parametrize("sign", [".", ","])
@pytest.mark.parametrize(
    "program, ext",
    [("SciDAVis 0.1.4", ".sciprj"), ("QtiPlot 0.8.9", ".qti"), ("QtiPlot 0.9.0", ".qti")],
)
def test_old_project_reads_both_decimal_signs(
    fresh_app: tg.Session, tmp_path: Path, program: str, ext: str, sign: str
) -> None:
    numbers = ["1.5", "1.0e-3", "2.25", "1234.5", "3.125", "1.23400000000000e+03"]
    prj = tmp_path / ("old" + ext)
    text = _OLD_PROJECT.format(*[n.replace(".", sign) for n in numbers], program=program)
    prj.write_text(text, encoding="utf-8", newline="\n")
    fresh_app.open_project(prj, force=True)
    t = fresh_app.table("Table1")
    assert t.get_column(0) == [1.5, 2.25, 3.125]
    assert t.get_column(1) == [0.001, 1234.5, 1234.0]


def test_project_saved_over_a_qti_file_opens(fresh_app: tg.Session, tmp_path: Path) -> None:
    """ToriGraph 1.1.0 and older wrote their own format into the .qti file on Ctrl+S."""
    app = fresh_app
    app.create_table({"x": [1.0, 2.0]}, name="T")
    app.save_project(tmp_path / "p.sciprj")
    qti = tmp_path / "p.qti"
    qti.write_bytes((tmp_path / "p.sciprj").read_bytes())
    app.open_project(qti, force=True)
    assert app.table("T").get_column(0) == [1.0, 2.0]
    app.open_project(qti, append=True)
    assert len(app.list_windows("Table")) == 2


def test_damaged_table_in_a_folder_is_an_error(torigraph_exe: Path, tmp_path: Path) -> None:
    with tg.launch(exe_path=torigraph_exe, headless=True, rpc_timeout=20) as app:
        for n in range(3):
            app.create_table({"x": [1.0, 2.0], "y": [3.0, 4.0]}, name=f"T{n}")
        prj = tmp_path / "p.sciprj"
        app.save_project(prj)
        app.new_project(force=True)
        app.create_table({"x": [1.0, 2.0], "y": [3.0, 4.0]}, name="Top")
        app.open_project(prj, append=True)  # goes into a folder of its own
        app.save_project(prj)
        windows = app.list_windows()
        text = prj.read_text(encoding="utf-8")
        at = text.rindex("<row ")
        prj.write_text(text[:at] + "<rox " + text[at + 5 :], encoding="utf-8", newline="")
        try:
            with pytest.raises(tg.ToriGraphError, match="(?i)load"):
                app.open_project(prj, force=True)
            assert app.list_windows() == windows  # the project before is still there
        finally:
            if app.process is not None and app.process.poll() is None:
                app.process.kill()


@pytest.mark.parametrize("sep", [",", "\t", ";"])
@pytest.mark.parametrize(
    "rows, labels",
    [
        ("Temperature,YS,UTS|C,MPa,MPa|RT,250,300|100,240,290|200,200,250", ["RT", "100", "200"]),
        ("Temperature,YS,UTS|C,MPa,MPa|LN2,350,400|RT,250,300|100,240,290", ["LN2", "RT", "100"]),
        ("Temperature,YS|C,MPa|RT,250|100,240|200,200", ["RT", "100", "200"]),
        ("Time,HV|h,HV|as-quenched,95|1,110|10,150", ["as-quenched", "1", "10"]),
        ("T,YS,UTS|RT,250,300|100,240,290|200,200,250", ["RT", "100", "200"]),
        ("T,c,d|<20,1,2|30,2,3|40,3,4", ["<20", "30", "40"]),
    ],
)
def test_first_record_with_a_label_is_data(
    fresh_app: tg.Session, tmp_path: Path, rows: str, labels: list, sep: str
) -> None:
    lines = rows.split("|")
    f = tmp_path / "t.csv"
    f.write_text("\n".join(lines).replace(",", sep) + "\n", encoding="utf-8")
    t = fresh_app.import_csv(f)
    records = [r.split(",") for r in lines[-3:]]
    assert t.get_column(0) == labels
    for c in range(1, len(records[0])):
        assert t.get_column(c) == [float(r[c]) for r in records]
    names = lines[0].split(",")
    assert [t.get_meta(c)["long_name"] or t.get_meta(c)["name"] for c in range(len(names))] == names
    if len(lines) == 5:
        assert [t.get_meta(c)["units"] for c in range(len(names))] == lines[1].split(",")


@pytest.mark.parametrize(
    "text, names",
    [
        ("Operator,Tanaka\nMonth,2024\n1,100\n2,200\n3,300\n", ["Month", "2024"]),
        ("El,2020,2021\n1,5,6\n2,7,8\n3,9,10\n", ["El", "2020", "2021"]),
        ("Specimen,A,B\nRun,1,2\n0,10,20\n1,11,21\n2,12,22\n", ["Run", "1", "2"]),
    ],
)
def test_numbers_above_the_data_remain_names(
    fresh_app: tg.Session, tmp_path: Path, text: str, names: list
) -> None:
    f = tmp_path / "t.csv"
    f.write_text(text, encoding="utf-8")
    t = fresh_app.import_csv(f)
    metas = [t.get_meta(c) for c in range(len(names))]
    assert [m["long_name"] or m["name"] for m in metas] == names
    assert len(t.get_column(0)) == 3


@pytest.mark.parametrize(
    "times, header",
    [
        (["2024-01-01 00:00:00", "2024-01-01 00:00:01", "2024-01-01 00:00:02"], ""),
        (["2024/1/5", "2024/1/6", "2024/1/7"], ""),
        (["00:00:01", "00:00:02", "00:00:03"], ""),
        (["2024/1/5", "2024/1/6", "2024/1/7"], "Date,300,400\n"),
        (["1", "2", "3"], "2024/1/5,2024/1/6,2024/1/7\n"),
    ],
)
def test_time_stamps_without_a_header_are_data(
    fresh_app: tg.Session, tmp_path: Path, times: list, header: str
) -> None:
    f = tmp_path / "log.csv"
    f.write_text(header + "".join(f"{t},{i}.5,{i + 1}\n" for i, t in enumerate(times)))
    t = fresh_app.import_csv(f)
    assert t.get_column(1) == [0.5, 1.5, 2.5]
    assert t.get_column(2) == [1.0, 2.0, 3.0]
    assert len(t.get_column(0)) == 3


def _picture(path: Path) -> Any:
    np = pytest.importorskip("numpy")
    image = pytest.importorskip("PIL.Image")
    return np.asarray(image.open(path).convert("RGB")).astype(int)


def test_heatmap_export_keeps_every_cell(fresh_app: tg.Session, tmp_path: Path) -> None:
    """The image was sampled at 96 dpi whatever the export DPI: most single cells were lost."""
    np = pytest.importorskip("numpy")
    app = fresh_app
    n = 600
    z = np.zeros((n, n))
    spots = [(40 + 52 * i + (7 * i + 3 * j) % 9, 40 + 52 * j + (5 * j + 2 * i) % 9)
             for i in range(11) for j in range(11)]
    for r, c in spots:
        z[r, c] = 1.0
    g = app.plot_matrix(app.create_matrix(z.tolist(), name="Spots"), style="heatmap",
                        show_colorbar=False)
    g.apply_style_preset("isij_85mm")

    def seen(dpi: int, threshold: int) -> int:
        """Cells with a pixel at least this far from the background colour of the heatmap."""
        path = tmp_path / f"s{dpi}.png"
        g.export(path, dpi=dpi)
        far = np.abs(_picture(path) - np.array([68, 1, 84])).sum(2)
        rows, cols = np.where((far < 3).sum(1) > 200)[0], np.where((far < 3).sum(0) > 200)[0]
        top, bottom, left, right = rows[0], rows[-1], cols[0], cols[-1]
        found = 0
        near = 8 * dpi // 600  # the axis line covers the edge: 13 pixels at 1200 dpi
        for r, c in spots:
            x = left + (right - left) * c / (n - 1)
            y = bottom - (bottom - top) * r / (n - 1)
            part = far[int(y) - near : int(y) + near + 1, int(x) - near : int(x) + near + 1]
            found += bool(part.max() > threshold)
        return found

    assert seen(600, 90) == len(spots)
    assert seen(1200, 180) == len(spots)
    # vector formats embed the picture with at least the matrix resolution
    g.export(tmp_path / "s.pdf")
    pdf = (tmp_path / "s.pdf").read_bytes()
    assert max(int(m) for m in re.findall(rb"/Width (\d+)", pdf)) >= n
    assert b"/DCTDecode" not in pdf  # JPEG mixes the colours of neighbouring cells
    g.export(tmp_path / "s.svg")
    sizes = [int.from_bytes(base64.b64decode(m[:64])[16:20], "big")
             for m in re.findall(rb"base64,([^\"]+)", (tmp_path / "s.svg").read_bytes())]
    assert max(sizes) >= n


def test_contours_follow_the_matrix_grid(fresh_app: tg.Session, tmp_path: Path) -> None:
    """Contours used half the canvas in 96 dpi pixels as grid: narrow peaks lost their lines."""
    np = pytest.importorskip("numpy")
    app = fresh_app
    n = 400
    y, x = np.indices((n, n))
    z = np.zeros((n, n))
    centres = [(22 + 40 * i + (3 * i + j) % 5, 22 + 40 * j + (2 * j + i) % 5)
               for i in range(10) for j in range(10)]
    for r, c in centres:
        z += np.exp(-((y - r) ** 2 + (x - c) ** 2) / 2.0)
    g = app.plot_matrix(app.create_matrix(z.tolist(), name="Peaks"), style="contour", levels=3,
                        show_colorbar=False)
    g.apply_style_preset("isij_85mm")
    g.export(tmp_path / "c.png", dpi=600)
    ink = _picture(tmp_path / "c.png").sum(2) < 600
    rows, cols = np.where(ink.mean(1) > 0.5)[0], np.where(ink.mean(0) > 0.5)[0]
    top, bottom, left, right = rows[0], rows[-1], cols[0], cols[-1]
    drawn = 0
    for r, c in centres:
        px = left + (right - left) * c / (n - 1)
        py = bottom - (bottom - top) * r / (n - 1)
        drawn += bool(ink[int(py) - 12 : int(py) + 13, int(px) - 12 : int(px) + 13].any())
    assert drawn == len(centres)


def test_text_angle_turns_the_text(fresh_app: tg.Session, tmp_path: Path) -> None:
    """The angle was stored and saved but the text always stayed horizontal."""
    np = pytest.importorskip("numpy")
    image = pytest.importorskip("PIL.Image")
    app = fresh_app
    t = app.create_table({"x": [0.0, 1.0, 2.0], "y": [0.0, 0.0, 0.0]}, name="A")

    def text_box(angle: float, name: str) -> Any:
        g = app.plot_xy(t, "x", ["y"], graph_name=name)
        g.set_axis("x", lim=(0, 10))
        g.set_axis("y", lim=(0, 10))
        g.set_legend(visible=False)
        g.add_text("annealed 400 C", x=3.0, y=8.0, font_size=16, color="#ff0000", angle=angle)
        path = tmp_path / f"{name}.png"
        g.export(path, dpi=200)
        a = np.asarray(image.open(path).convert("RGB")).astype(int)
        ys, xs = np.where((a[:, :, 0] > 180) & (a[:, :, 1] < 90) & (a[:, :, 2] < 90))
        return int(xs.min()), int(xs.max()), int(ys.min()), int(ys.max()), a, name

    def size(b: Any) -> tuple:
        return b[1] - b[0], b[3] - b[2]

    flat, up, down = text_box(0, "T0"), text_box(90, "T90"), text_box(270, "T270")
    slanted = text_box(45, "T45")
    w, h = size(flat)
    assert w > 5 * h
    for b in (up, down):
        assert abs(size(b)[0] - h) <= 4 and abs(size(b)[1] - w) <= 4
    assert 0.6 * w < size(slanted)[0] < w and 0.6 * w < size(slanted)[1] < w
    # counterclockwise: the tall "l" and "d" near the end of the word point to the left at 90
    # degrees, so turning the picture back clockwise gives the horizontal text again
    def crop(b: Any) -> Any:
        a = b[4][b[2] : b[3] + 1, b[0] : b[1] + 1]
        return (a[:, :, 1] < 128).astype(float)

    back = np.rot90(crop(up), -1)
    ref = crop(flat)
    rows, cols = min(back.shape[0], ref.shape[0]), min(back.shape[1], ref.shape[1])
    assert np.abs(back[:rows, :cols] - ref[:rows, :cols]).mean() < 0.15
    # the turned text is saved
    prj = tmp_path / "angle.sciprj"
    app.save_project(prj)
    app.open_project(prj, force=True)
    app.graph("T45").export(tmp_path / "again.png", dpi=200)
    assert (tmp_path / "again.png").read_bytes() == (tmp_path / "T45.png").read_bytes()


def _installed_fonts() -> str:
    import winreg

    names = []
    for root in (winreg.HKEY_LOCAL_MACHINE, winreg.HKEY_CURRENT_USER):
        try:
            with winreg.OpenKey(root, r"SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts") as key:
                names += [winreg.EnumValue(key, i)[0] for i in range(winreg.QueryInfoKey(key)[1])]
        except OSError:
            pass
    return "\n".join(names)


def test_pdf_text_has_the_size_of_its_font(fresh_app: tg.Session, tmp_path: Path) -> None:
    """Qt scales embedded outlines by 1 / ascent: Arial came out 10 % too large, Courier New and
    MS Gothic 16-20 %, Yu Gothic UI 23 % too small."""
    app = fresh_app
    t = app.create_table({"x": [0.0, 1.0], "y": [0.0, 0.0]}, name="F")
    g = app.plot_xy(t, "x", ["y"], graph_name="Fonts")
    # ascent in em; the text size written must be this part of the 40 pt (53.3 px) asked for
    ascents = {"Arial": 0.905, "Courier New": 0.833, "Times New Roman": 0.891, "Meiryo": 1.060,
               "MS Gothic": 0.859, "Yu Gothic UI": 1.079, "BIZ UDPGothic": 0.8795}
    installed = _installed_fonts()
    for i, (family, ascent) in enumerate(ascents.items()):
        if family not in installed:  # an English Windows has no Meiryo
            continue
        g.add_text("HHH", x=0.1, y=0.0, font_size=40, font_family=family)
        path = tmp_path / f"f{i}.pdf"
        g.export(path)
        app.undo(graph="Fonts")
        pdf = path.read_bytes()
        sizes = []
        for m in re.finditer(rb"stream\r?\n", pdf):
            try:
                text = zlib.decompressobj().decompress(pdf[m.end() :])
            except zlib.error:
                continue
            sizes += [float(v) for v in re.findall(rb"/F\d+ ([\d.]+) Tf", text)]
        assert abs(max(sizes) / (ascent * 40 * 96 / 72) - 1) < 0.01, (family, max(sizes))


def test_export_names_the_reason_of_a_failure(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    t = app.create_table({"x": [0.0, 1.0], "y": [0.0, 1.0]}, name="R")
    g = app.plot_xy(t, "x", ["y"])
    g.set_page_size(300, 200, unit="mm", dpi=300)
    with pytest.raises(tg.ToriGraphError, match="more than the limit of 200 million"):
        g.export(tmp_path / "big.png", dpi=2400)
    assert not list(tmp_path.glob("*.png"))


@pytest.mark.parametrize("sep", [",", "\t"])
@pytest.mark.parametrize("above", ["", ";試料 Al\n"])
def test_names_and_units_of_instrument_headers(
    fresh_app: tg.Session, tmp_path: Path, sep: str, above: str
) -> None:
    """"DSC/(mW/mg)" had the axis title "DSC/ / mW/mg", ";2θ" kept its comment sign."""
    path = tmp_path / "scan.txt"
    header = [";2θ", "DSC/(mW/mg)", "K/(MPa·m^0.5)"]
    rows = [[f"{30 + 0.02 * i:.2f}", f"{0.5 * i}", f"{i + 7}"] for i in range(5)]
    text = above + "".join(sep.join(r) + "\n" for r in [header, *rows])
    path.write_text(text, encoding="utf-8")
    columns = fresh_app.import_csv(path).info()["columns"]
    assert [(c["name"], c["units"], c["formatted_axis_title"]) for c in columns] == [
        ("2θ", "", "2θ"),
        ("DSC", "mW/mg", "DSC / mW/mg"),
        ("K", "MPa·m^0.5", "K / MPa·m^0.5"),
    ]
