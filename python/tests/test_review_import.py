"""Regression tests for the import of text files and Excel sheets (review round 12)."""

from __future__ import annotations

from pathlib import Path
from typing import Any, List, Sequence, Tuple

import pytest

import torigraph as tg
from test_review_dates import _book

Cols = List[Tuple[str, str, List[Any]]]


def _csv(app: tg.Session, path: Path, text: str, **kw: Any) -> Cols:
    path.write_bytes(text.encode("utf-8"))
    table = app.import_csv(path, **kw)
    info = app.call("table.get_info", table=table.name)
    return [(c["name"], c["units"], table.get_column(c["index"])) for c in info["columns"]]


def _names(cols: Cols) -> List[Tuple[str, str]]:
    return [(name, units) for name, units, _ in cols]


CURVE = "".join(f"{k * 0.1:.1f},{k * 0.01:.2f},{k * 3.5:.1f}\n" for k in range(60))
FORCE = [k * 3.5 for k in range(60)]


# --- numbers with thousands separators ------------------------------------------------------------


@pytest.mark.parametrize(
    "ext, sep, quote, swap, form",
    [
        ("csv", ",", '"', False, ",.1f"),
        ("csv", ",", '"', False, ",.0f"),
        ("txt", "\t", "", False, ",.1f"),
        ("csv", ";", "", True, ",.1f"),
        ("csv", ";", "", True, ",.0f"),
    ],
)
@pytest.mark.parametrize("step", [11, 40])  # 9 % and 74 % of the values are >= 1,000
def test_thousands_separators_are_read(
    tg_app: tg.Session, tmp_path: Path, ext: str, sep: str, quote: str, swap: bool, form: str, step: int
) -> None:
    def number(v: float, f: str) -> str:
        s = format(v, f)
        return s.translate({44: 46, 46: 44}) if swap else s

    rows = "".join(
        f"{number(k * 0.1, '.1f')}{sep}{quote}{number(k * step, form)}{quote}\n" for k in range(100)
    )
    cols = _csv(tg_app, tmp_path / f"load.{ext}", f"Time (s){sep}Load (N)\n{rows}")
    assert cols[1] == ("Load", "N", [k * step for k in range(100)])


@pytest.mark.parametrize(
    "text, want",
    [
        # decimal commas are no thousands separators: the texts stay
        ("a\tb\n0,5\t1,125\n0,6\t2,250\n0,7\t3,250\n", ["1,125", "2,250", "3,250"]),
        ("a\tb\n1\t0,500\n2\t1,125\n3\t2,250\n", ["0,500", "1,125", "2,250"]),
        # nothing tells which of the two it is
        ("a\tb\n1\t1,125\n2\t1,250\n3\t2,250\n", ["1,125", "1,250", "2,250"]),
        # 1.250 next to 2.5 is a decimal point in a ';' file too
        ("a;b;c\n0,5;1.250;1\n0,6;2.5;2\n0,7;3.250;3\n", [1.25, 2.5, 3.25]),
        # the decimal comma of another column counts more than a point (sample numbers, dates)
        (
            "No\tm (g)\td (mm)\n1.1\t12,345\t0,512\n1.2\t13,345\t0,612\n1.3\t14,021\t1,012\n",
            ["12,345", "13,345", "14,021"],
        ),
        ("Tag;mm;N\n01.03;12,345;100,125\n02.03;13,345;101,125\n03.03;14,345;102,125\n", None),
        ('x,y,z\n0.5,"2,125","2,12"\n0.6,"3,125","3,12"\n', ["2,125", "3,125"]),
        # 2.345 between 1 and 3, written without zeros at the end
        ("N\tmm\n1\t1\n2\t2,345\n3\t3,345\n4\t4\n", ["1", "2,345", "3,345", "4"]),
    ],
)
def test_other_commas_are_not_taken_for_thousands(
    tg_app: tg.Session, tmp_path: Path, text: str, want: Any
) -> None:
    got = _csv(tg_app, tmp_path / "a.txt", text)[1][2]
    if want is None:  # text or empty, but no number 1000 times too large
        assert not [v for v in got if isinstance(v, (int, float))], got
    else:
        assert got == want


def _de(v: float, digits: int) -> str:
    return f"{v:,.{digits}f}".translate({44: 46, 46: 44})


@pytest.mark.parametrize("how", ["file", "paste"])
@pytest.mark.parametrize("sep", [";", "\t"])
@pytest.mark.parametrize("time", [False, True])
def test_point_groups_beside_decimal_commas(
    tg_app: tg.Session, tmp_path: Path, how: str, sep: str, time: bool
) -> None:
    """R14-regr13-1: 959, 1.096 fell to 1.096, or the file was cut at the decimal commas."""
    rows = [["Zeit (s)", "Kraft (N)", "Weg (mm)"]]
    rows += [[_de(0.1 * k, 1), _de(137 * k, 0), _de(0.02 * k, 2)] for k in range(60)]
    text = "".join(sep.join(r if time else r[1:]) + "\n" for r in rows)
    if how == "file":
        path = tmp_path / ("a.csv" if sep == ";" else "a.txt")
        path.write_text(text, encoding="utf-8")
        table = tg_app.import_csv(path)
    else:
        table = tg_app.paste_tsv(text, name="PointGroups")
    data = table.get_data_dict()
    assert list(data) == (["Zeit", "Kraft", "Weg"] if time else ["Kraft", "Weg"])
    assert data["Kraft"] == [137 * k for k in range(60)]
    if sep == ";":
        assert data["Weg"] == pytest.approx([0.02 * k for k in range(60)])


@pytest.mark.parametrize(
    "text, want",
    [
        # nothing tells whether 1.234 is 1.234 or 1234: the texts stay
        ("a;b\n0,5;1.234\n0,6;1.345\n0,7;1.456\n", ["1.234", "1.345", "1.456"]),
        # ',' groups and decimal points
        ("a;b\n1,250;1.500\n1,350;1.600\n1,450;1.700\n", [1.5, 1.6, 1.7]),
        ("a;b\n0,5;0.950\n0,6;1.050\n0,7;1.150\n", [0.95, 1.05, 1.15]),
        # a single mistyped comma
        ("a\tb\n1\t100\n1,5\t200\n2\t1.345\n", [100, 200, 1.345]),
    ],
)
@pytest.mark.parametrize("how", ["file", "paste"])
def test_other_points_are_not_taken_for_thousands(
    tg_app: tg.Session, tmp_path: Path, text: str, want: Any, how: str
) -> None:
    if how == "file":
        assert _csv(tg_app, tmp_path / "a.csv", text)[1][2] == want
    else:
        assert tg_app.paste_tsv(text, name="Points").get_column(1) == want


@pytest.mark.parametrize("how", ["file", "paste"])
def test_cells_left_empty_for_an_unclear_point_are_reported(
    tg_app: tg.Session, tmp_path: Path, how: str
) -> None:
    text = "t;n\n" + "".join(f"{k},5;{1500 + k}\n" for k in range(20)) + "20,5;1.520\n"
    with pytest.warns(UserWarning, match=r"Column 'n': 1 cell\(s\) such as '1\.520'"):
        if how == "file":
            got = _csv(tg_app, tmp_path / "a.csv", text)[1][2]
        else:
            got = tg_app.paste_tsv(text, name="Unclear").get_column(1)
    assert got == [1500 + k for k in range(20)] + [None]


def test_cells_left_empty_for_an_unclear_comma_are_reported(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    rows = "".join(f"{k}\t{1500 + k}\n" for k in range(20)) + "20\t1,520\n"
    with pytest.warns(UserWarning, match=r"Column 'n': 1 cell\(s\) such as '1,520'"):
        cols = _csv(tg_app, tmp_path / "a.txt", "t\tn\n" + rows)
    assert cols[1][2] == [1500 + k for k in range(20)] + [None]


def test_labelled_rows_left_out_above_the_names_are_reported(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    rows = "".join(f"{k},{k},{k}\n" for k in range(30))
    text = "Results\nA1,100.5,200.5\nA2,101.5,201.5\nA3,102.5,202.5\n\nSample,YS,UTS\n" + rows
    with pytest.warns(UserWarning, match=r"3 row\(s\) of numbers above the column names"):
        cols = _csv(tg_app, tmp_path / "r.csv", text)
    assert cols[1][2] == list(range(30))


# --- metadata lines above the names ---------------------------------------------------------------


@pytest.mark.parametrize(
    "meta",
    [
        "Sample,A7075\nWidth,12.5,Thickness,1.02\nGauge length,50,Area,12.75\nRate,1.0,Temp,25\n",
        "Sample,A7075\nWidth (mm),12.5,12.4,12.6\nThickness (mm),1.01,1.02,1.00\nGauge (mm),50\n\n",
        "Sample,A\nChannels,1,2,3\nGain,10,20,50\nOffset,0,0,0\n",
    ],
)
def test_numeric_metadata_lines_are_not_the_data(
    tg_app: tg.Session, tmp_path: Path, meta: str
) -> None:
    cols = _csv(tg_app, tmp_path / "m.csv", meta + "Time,Stroke,Force\ns,mm,N\n" + CURVE)
    assert _names(cols) == [("Time", "s"), ("Stroke", "mm"), ("Force", "N")]
    assert cols[2][2] == FORCE


def test_scan_block_of_a_diffractometer_file(tg_app: tg.Session, tmp_path: Path) -> None:
    text = (
        "[Measurement conditions]\nScan axis,Gonio\nScan range,5.0131,10.2131\n"
        "Scan step size,0.026\nNo. of points,200\nScan type,CONTINUOUS\nPhi,0\n\n"
        "[Scan points]\nAngle,Intensity\n"
    ) + "".join(f"{5 + k * 0.026:.3f},{100 + k}\n" for k in range(200))
    cols = _csv(tg_app, tmp_path / "scan.csv", text)
    assert _names(cols) == [("Angle", ""), ("Intensity", "")]
    assert cols[1][2] == [100 + k for k in range(200)]


def test_tables_with_labels_are_still_read_from_their_first_row(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    named = _csv(tg_app, tmp_path / "a.csv", "Alloy,YS,UTS\nA,1,2\nB,3,4\nC,5,6\nx,y,z\n" + CURVE)
    assert [n for n, _, _ in named] == ["Alloy", "YS", "UTS"]
    assert named[1][2][:3] == [1, 3, 5]


@pytest.mark.parametrize("sep", [",", "\t"])
@pytest.mark.parametrize(
    "above, names, units",
    [
        ("Scan range,5.0,90.0\nAngle,Intensity,ESD\n", ["Angle", "Intensity", "ESD"], ["", "", ""]),
        ("Sample,A\nROI,10,20\nTime,Stroke,Force\n", ["Time", "Stroke", "Force"], ["", "", ""]),
        # numbers that are names: units below them, or nothing but the numbers tells them apart
        ("Temp,300,400\ns,MPa,MPa\n", ["Temp", "300", "400"], ["s", "MPa", "MPa"]),
    ],
)
def test_a_line_of_numbers_above_the_names(
    tg_app: tg.Session, tmp_path: Path, sep: str, above: str, names: List[str], units: List[str]
) -> None:
    text = (above + CURVE).replace(",", sep)
    cols = _csv(tg_app, tmp_path / ("a.csv" if sep == "," else "a.txt"), text)
    assert _names(cols) == list(zip(names, units))
    assert cols[2][2] == FORCE


# --- a first table above the table ----------------------------------------------------------------


def test_a_first_table_is_kept_or_reported(tg_app: tg.Session, tmp_path: Path) -> None:
    head = "Time,Load\ns,N\n0,1\n1,2\n\n"
    long = "".join(f"{k},{2 * k}\n" for k in range(20))
    cols = _csv(tg_app, tmp_path / "same.csv", head + "Time,Load\ns,N\n" + long)
    assert _names(cols) == [("Time", "s"), ("Load", "N")]
    assert [v for v in cols[1][2] if v is not None] == [1, 2] + [2 * k for k in range(20)]

    with pytest.warns(UserWarning, match=r"2 row\(s\) of numbers above"):
        cols = _csv(tg_app, tmp_path / "other.csv", head + "Time,Disp\ns,mm\n" + long)
    assert _names(cols) == [("Time", "s"), ("Disp", "mm")]
    assert cols[1][2] == [2 * k for k in range(20)]


# --- '#' ------------------------------------------------------------------------------------------


@pytest.mark.parametrize("sep", [",", "\t"])
@pytest.mark.parametrize(
    "labels", [["#A", "#B", "#C"], ["# 1", "# 2", "# 3"], ["#A-1", "T6", "#C-2"], ["#1", "#2", "#3"]]
)
def test_names_with_a_hash_survive_the_export(
    tg_app: tg.Session, tmp_path: Path, sep: str, labels: List[str]
) -> None:
    source = tg_app.create_table(data={"Sample": labels, "YS": [1.5, 2.5, 3.5]})
    path = tmp_path / "out.csv"
    source.export_csv(path, separator=sep)
    back = tg_app.import_csv(path)
    assert (back.get_column(0), back.get_column(1)) == (labels, [1.5, 2.5, 3.5])


@pytest.mark.parametrize("sep", [";", ",", " "])
@pytest.mark.parametrize("sign", ["#", "##", "## "])
def test_a_comment_header_names_the_columns(
    tg_app: tg.Session, tmp_path: Path, sep: str, sign: str
) -> None:
    rows = "".join(sep.join(f"{v:.2f}" for v in (k * 0.5, k * 0.1, k)) + "\n" for k in range(20))
    text = "#INSTRUMENT:x\n#\n" + sign + sep.join(["Temp./°C", "Time/min", "DSC/(mW/mg)"]) + "\n"
    cols = _csv(tg_app, tmp_path / "ntz.txt", text + rows)
    assert [n for n, _, _ in cols] == ["Temp./°C", "Time/min", "DSC"]


# --- Excel sheets without names -------------------------------------------------------------------


@pytest.mark.parametrize(
    "rows",
    [
        [["Control", 1.2, 3.4], ["10 ppm H", 1.0, 2.5], ["50 ppm H", 0.8, 1.9]],
        [["As-quenched", 120, 130, 145], ["T6", 150, 152, 160], ["T73 (over-aged)", 140, 143, 150]],
        [["ref", 1000], ["s1", 3], ["s2", 4]],
        [["ID1", 10, 20, 30], ["B-7", 11, 21, 31], ["c", 12, 22, 32]],
    ],
)
def test_first_record_of_an_excel_sheet_is_kept(
    tg_app: tg.Session, tmp_path: Path, rows: Sequence[Sequence[Any]]
) -> None:
    (table,) = tg_app.import_xlsx(_book(tmp_path / "a.xlsx", rows))
    assert [table.get_column(c) for c in range(len(rows[0]))] == [list(c) for c in zip(*rows)]


def test_excel_names_with_numbers_are_reported(tg_app: tg.Session, tmp_path: Path) -> None:
    rows = [["Alloy", 2020, 2021], ["Al", 3, 4], ["Cu", 5, 6]]
    with pytest.warns(UserWarning, match="a row with numbers was taken as the column names"):
        (table,) = tg_app.import_xlsx(_book(tmp_path / "a.xlsx", rows))
    assert table.get_column(1) == [3, 5]


# --- dates ----------------------------------------------------------------------------------------


@pytest.mark.parametrize(
    "texts, want",
    [
        (["03/04/2026", "03/13/2026"], ["2026-03-04", "2026-03-13"]),
        (["3-4-2026 10:30", "3-13-2026 11:00"], ["2026-03-04 10:30", "2026-03-13 11:00"]),
        # day first is proven, or nothing is: as before
        (["03/04/2026", "13/04/2026"], ["2026-04-03", "2026-04-13"]),
        (["03/04/2026", "05/06/2026"], ["2026-04-03", "2026-06-05"]),
        (["13/04/2026", "03/04/2026", "04/05/2026"], ["2026-04-13", "2026-04-03", "2026-05-04"]),
    ],
)
def test_month_first_dates_are_read_in_one_order(
    tg_app: tg.Session, texts: List[str], want: List[str]
) -> None:
    table = tg_app.create_table(data={"d": texts})
    table.set_meta("d", mode="datetime")
    got = [str(v).replace("T", " ") for v in table.get_column("d")]
    assert [g[: len(w)] for g, w in zip(got, want)] == want
