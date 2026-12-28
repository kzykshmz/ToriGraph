"""Regression tests for pasted and imported text and for Undo of edits (review round 8)."""

from __future__ import annotations

from pathlib import Path

import pytest


def _columns(t):
    return [[None if v in ("", "#N/A") else v for v in col] for col in t.get_data_dict().values()]


@pytest.mark.parametrize(
    "text, a, b",
    [
        ("#N/A,10\n#N/A,20\n1.5,30\n2.5,40\n", [None, None, 1.5, 2.5], [10, 20, 30, 40]),
        ("#1,10\n#2,20\nref,30\n", ["#1", "#2", "ref"], [10, 20, 30]),
        ("#A1,10\n#A2,20\nref,30\n", ["#A1", "#A2", "ref"], [10, 20, 30]),
        ("# note\n#1,10\n#2,20\n", ["#1", "#2"], [10, 20]),
        ("# note\n#Temp,300\n1,10\n2,20\n", [1, 2], [10, 20]),
    ],
)
@pytest.mark.parametrize("route", ["paste", "blanks", "csv", "txt"])
def test_hash_rows_are_rows(tg_app, tmp_path: Path, text, a, b, route):
    if route in ("paste", "blanks"):
        text = text.replace(",", "\t" if route == "paste" else " ")
        t = tg_app.paste_tsv(text, table=tg_app.create_table(1, 2), header=False)
    else:
        p = tmp_path / f"hash.{route}"
        p.write_text(text if route == "csv" else text.replace(",", "\t"), encoding="utf-8")
        t = tg_app.import_csv(str(p), header=False)
    assert _columns(t) == [a, b]


@pytest.mark.parametrize("sep", [",", "\t", " "])
@pytest.mark.parametrize("header", [None, True])
def test_names_in_a_comment_line(tg_app, tmp_path: Path, sep, header):
    # numpy.savetxt(..., header="time,load")
    p = tmp_path / "savetxt.dat"
    p.write_text(f"# time{sep}load\n0{sep}1\n1{sep}2\n", encoding="utf-8")
    t = tg_app.import_csv(str(p), header=header)
    assert t.get_data_dict() == {"time": [0, 1], "load": [1, 2]}
    assert _columns(tg_app.import_csv(str(p), header=False)) == [[0, 1], [1, 2]]


@pytest.mark.parametrize("text", ["# made by X\n0,1\n1,2\n", "# 5,6\n0,1\n1,2\n", "# a,b,c\n0,1\n1,2\n"])
def test_other_comment_lines_are_no_names(tg_app, tmp_path: Path, text):
    p = tmp_path / "comment.csv"
    p.write_text(text, encoding="utf-8")
    assert _columns(tg_app.import_csv(str(p))) == [[0, 1], [1, 2]]


def test_pasted_names_in_a_comment_line(tg_app):
    t = tg_app.paste_tsv("# time\tload\n0\t1\n1\t2\n", name="CommentNames")
    assert t.get_data_dict() == {"time": [0, 1], "load": [1, 2]}


@pytest.mark.parametrize("value", [None, 7])
def test_undo_gives_the_entered_value_of_a_running_sum_back(tg_app, value):
    t = tg_app.create_table({"A": [1, 2, 3, 4], "Sum": [0, 0, 0, 0]})
    t.set_formula("Sum", 'if(i==1, col("A"), cell("Sum", i-1) + col("A"))')
    t.set_cell(1, "Sum", 100)
    before = t.get_column("Sum")
    assert before == [1, 100, 103, 107]
    t.set_cell(1, "Sum", value)
    after = t.get_column("Sum")
    assert after != before
    t.undo()
    assert t.get_column("Sum") == before
    t.redo()
    assert t.get_column("Sum") == after


@pytest.mark.parametrize(
    "text, names, columns",
    [
        ("\n1\t2\n3\t4\n", ["A", "B"], [[1, 3], [2, 4]]),
        ("\n\t\nTime\tLoad\n3\t4\n", ["Time", "Load"], [[3], [4]]),
    ],
)
def test_empty_rows_above_a_pasted_table_are_no_names(tg_app, text, names, columns):
    t = tg_app.paste_tsv(text, name="BlankAbove")
    assert [c["name"] for c in t.info()["columns"]] == names
    assert _columns(t) == columns
