"""Regression tests of the review: text that becomes numbers and dates over JSON-RPC."""
from __future__ import annotations

import math

import pytest

from torigraph import ToriGraphError


def _table(t):
    return {c["name"]: t.get_column(c["index"]) for c in t.info()["columns"]}


# --- names narrower than the rows ------------------------------------------------------------


@pytest.mark.parametrize("sep", [",", "\t"])
def test_remark_in_the_first_data_row_keeps_the_header(tg_app, tmp_path, sep):
    # the names became a preamble and the first data row the names
    p = tmp_path / "remark.csv"
    rows = ["Time (s),Load (N)", "0,0.1,start", "1,20.5", "2,30.5", "3,31.0,yield", "4,33"]
    p.write_text("\n".join(rows).replace(",", sep) + "\n", encoding="utf-8")
    cols = list(_table(tg_app.import_csv(str(p))).items())
    assert [c[0] for c in cols[:2]] == ["Time", "Load"]
    assert cols[0][1] == [0, 1, 2, 3, 4]
    assert cols[1][1] == [0.1, 20.5, 30.5, 31.0, 33]
    assert cols[2][1] == ["start", "", "", "yield", ""]


def test_remark_in_every_row_and_under_a_title(tg_app, tmp_path):
    p = tmp_path / "all.csv"
    p.write_text("x,y\n1,10,a\n2,20,b\n3,30,c\n", encoding="utf-8")
    t = _table(tg_app.import_csv(str(p)))
    assert (t["x"], t["y"]) == ([1, 2, 3], [10, 20, 30])
    p.write_text("Tensile test\n\nx,y\n1,10,a\n2,20\n3,30\n", encoding="utf-8")
    t = _table(tg_app.import_csv(str(p)))
    assert (t["x"], t["y"]) == ([1, 2, 3], [10, 20, 30])


def test_line_of_text_above_wider_numbers_is_no_header(tg_app, tmp_path):
    p = tmp_path / "title.csv"
    p.write_text("Al7075,T6\n1,2,3\n4,5,6\n7,8,9\n", encoding="utf-8")
    assert list(_table(tg_app.import_csv(str(p))).values()) == [[1, 4, 7], [2, 5, 8], [3, 6, 9]]


# --- VASP DOSCAR -----------------------------------------------------------------------------

NE = 21


def _doscar(path, total, pdos):
    head = "     10.00000000    -10.00000000  %d      2.50000000      1.00000000\n" % NE
    out = [
        "   2   2   1   0\n  0.1660000E+02  0.4046000E-09  0.4046E-09  0.4046E-09  0.5E-15\n"
        "  1.00000000000000001E-004\n  CAR \n Al test\n",
        head,
    ]
    energy = [-10.0 + i for i in range(NE)]
    out += ["%11.3f%s\n" % (e, "".join("  %s" % v for v in total(i))) for i, e in enumerate(energy)]
    for _ in range(2):  # two atoms
        out.append(head)
        out += ["%11.3f%s\n" % (e, "".join("  %s" % v for v in pdos(i))) for i, e in enumerate(energy)]
    path.write_text("".join(out), encoding="ascii")
    return str(path)


def _pdos(tg_app, path):
    t = _table(tg_app.import_csv(path))
    return [t["PDOS_" + o] for o in "spd"]


def _fort(v):
    return "%.4E" % v


@pytest.mark.parametrize("orbitals,expected", [(3, (2, 4, 6)), (9, (2, 18, 70)), (16, (2, 18, 70))])
def test_doscar_non_collinear_sums_the_total_only(tg_app, tmp_path, orbitals, expected):
    # total, mx, my, mz of every orbital: the magnetisation was added to p and d
    def pdos(i):
        return [_fort(v) for o in range(orbitals) for v in (1.0 + o, 0.01, -0.02, 0.5)]

    path = _doscar(tmp_path / "DOSCAR", lambda i: [_fort(1), _fort(i)], pdos)
    for values, want in zip(_pdos(tg_app, path), expected):
        assert values == pytest.approx([want] * NE)


def test_doscar_exponent_without_e(tg_app, tmp_path):
    def total(i):
        return ["0.1234-102" if i == 7 else _fort(1 + i), _fort(i)]

    def pdos(i):
        return ["0.1234-102" if (i == 5 and o == 0) else _fort(1.0 + o) for o in range(9)]

    path = _doscar(tmp_path / "DOSCAR", total, pdos)
    t = _table(tg_app.import_csv(path))
    assert len(t["Energy"]) == NE  # was cut at the value
    assert t["DOS_Total"][7] == pytest.approx(0.1234e-102)
    assert t["DOS_Total"][8] == 9
    assert t["PDOS_s"] == pytest.approx([0 if i == 5 else 2 for i in range(NE)])
    assert t["PDOS_d"] == pytest.approx([70] * NE)


def test_doscar_stars_are_missing_values(tg_app, tmp_path):
    path = _doscar(
        tmp_path / "DOSCAR",
        lambda i: ["***********" if i == 7 else _fort(1 + i), _fort(i)],
        lambda i: [_fort(1.0 + o) for o in range(9)],
    )
    t = _table(tg_app.import_csv(path))
    assert len(t["Energy"]) == NE
    assert t["DOS_Total"][7] is None and t["DOS_Total"][8] == 9
    assert t["PDOS_p"] == pytest.approx([18] * NE)


# --- SPEC ------------------------------------------------------------------------------------


def test_spec_mca_lines_are_no_scan_points(tg_app, tmp_path):
    p = tmp_path / "mca.spec"
    p.write_text(
        "#F run1\n#E 1700000000\n#D Mon Jan 01 00:00:00 2024\n\n"
        "#S 1 ascan th 0 1 3 1\n#N 4\n#L Theta  Epoch  Monitor  Detector\n"
        "0 1 1000 10\n@A 0 0 1 2\\\n 5 9 3 1\\\n 7 7 7 7\n"
        "0.5 2 1000 20\n@A 0 0 1 2 5 9 3 1\n1 3 1000 30\n@A 0 0 1 2 5 9 3 1\n",
        encoding="ascii",
    )
    t = _table(tg_app.import_csv(str(p)))
    assert t["Theta"] == [0, 0.5, 1]
    assert t["Detector"] == [10, 20, 30]


# --- dates and numbers -----------------------------------------------------------------------


@pytest.mark.parametrize(
    "texts,expected",
    [
        (["01/02/26", "15/02/26", "28/02/26"], ["2026-02-01", "2026-02-15", "2026-02-28"]),
        (["26/12/24", "26/12/25"], ["2026-12-24", "2026-12-25"]),
        (["26/12/24 10:30", "26/12/25 11:00"], ["2026-12-24", "2026-12-25"]),
        (["31.12.99", "01.01.00"], ["1999-12-31", "2000-01-01"]),
    ],
)
def test_two_digit_years(tg_app, texts, expected):
    t = tg_app.create_table({"d": texts, "v": [1.0] * len(texts)})
    t.set_column("d", texts, mode="datetime")
    assert [v[:10] for v in t.get_column("d")] == expected


@pytest.mark.parametrize("text", ["0,125", "1,250", "-0,250", "1.234,5", "5 MPa", "50%"])
def test_text_is_never_stored_as_another_number(tg_app, text):
    t = tg_app.create_table({"a": [1.0, 2.0], "b": [3.0, 4.0]})
    t.paste_tsv("p\tq\n%s\t2\n%s\t3\n" % (text, text))
    allowed = {"0,125": 0.125, "1,250": None, "-0,250": -0.25}.get(text)
    for value in t.get_column(0):
        if isinstance(value, float) and not math.isnan(value):
            assert value == allowed
        else:
            assert value is None or value == text


# --- the wrong window ------------------------------------------------------------------------


def test_window_given_with_the_wrong_parameter_is_an_error(tg_app):
    first = tg_app.create_table({"a": [1.0]}, name="First")
    tg_app.create_table({"b": [2.0]}, name="Second")
    # answered for the active table "Second"
    with pytest.raises(ToriGraphError, match="'table'"):
        tg_app.call("table.get_info", name=first.name)
    with pytest.raises(ToriGraphError, match="'table'"):
        tg_app.call("table.set_cell", name=first.name, row=0, col=0, value=5.0)
    with pytest.raises(ToriGraphError, match="'matrix'"):
        tg_app.call("matrix.get_info", table=first.name)
    assert tg_app.call("table.get_info", table=first.name)["name"] == first.name
    assert tg_app.call("table.get_info", window=first.name)["name"] == first.name
