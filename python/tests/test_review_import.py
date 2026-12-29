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
