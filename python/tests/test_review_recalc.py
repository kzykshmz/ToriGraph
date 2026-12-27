"""Regression tests of the review: values written over JSON-RPC into formula columns."""
from __future__ import annotations

import pytest

pytestmark = pytest.mark.app

WRITES = {
    "set_cell": ("table.set_cell", {"row": 1, "col": "B", "value": 99}, [None, 99, None]),
    "set_cell_empty": ("table.set_cell", {"row": 1, "col": "B", "value": None}, [None, "empty", None]),
    "set_cell_text": ("table.set_cell", {"row": 1, "col": "B", "value": "99"}, [None, 99, None]),
    "set_column": ("table.set_column_data", {"col": "B", "data": [7, 8, 9]}, [7, 8, 9]),
    "set_column_short": ("table.set_column_data", {"col": "B", "data": [7]}, [7, "empty", "empty"]),
    "set_data_dict": ("table.set_data_dict", {"data": {"B": [7, 8, 9]}}, [7, 8, 9]),
    "paste_tsv": (
        "table.paste_tsv",
        {"text": "7\n8", "start_row": 1, "start_col": 1, "has_header": False},
        [None, 7, 8],
    ),
}


@pytest.mark.parametrize("name", list(WRITES))
def test_value_replaces_the_formula_of_its_cells(tg_app, name):
    method, params, expected = WRITES[name]
    t = tg_app.create_table(data={"A": [1, 2, 3], "B": [0, 0, 0]})
    tg_app.call("table.set_formula", table=t.name, col="B", formula='col("A")*10')
    assert t.get_column("B") == [10, 20, 30]

    tg_app.call(method, table=t.name, **params)
    for row, value in enumerate([4, 5, 6]):  # B = A*10 again where the formula is left
        tg_app.call("table.set_cell", table=t.name, row=row, col="A", value=value)
    wanted = [
        10 * a if e is None else None if e == "empty" else e
        for a, e in zip([4, 5, 6], expected)
    ]
    assert t.get_column("B") == wanted
    tg_app.call("table.recalculate", table=t.name)
    assert t.get_column("B") == wanted


def test_paste_beside_a_formula_column_updates_it(tg_app):
    t = tg_app.create_table(data={"A": [1, 2, 3], "B": [0, 0, 0]})
    tg_app.call("table.set_formula", table=t.name, col="B", formula='col("A")*10')
    tg_app.call("table.set_column_data", table=t.name, col="A", data=[4, 5, 6])
    assert t.get_column("B") == [40, 50, 60]
