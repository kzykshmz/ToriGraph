"""Regression tests for pasted and imported text and for Undo of edits (review round 8)."""

from __future__ import annotations

import pytest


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
