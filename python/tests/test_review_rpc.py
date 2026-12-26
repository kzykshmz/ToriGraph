"""Regression tests for the JSON-RPC server and the Python SDK transport / data coercion."""

from __future__ import annotations

import socket
import threading
import warnings
from pathlib import Path
from typing import Any, Dict, List

import pytest

import torigraph as tg
from torigraph.client import _coerce_1d_sequence, _coerce_tabular_input, _TcpTransport

FAILING_STEP = {"method": "table.get_info", "params": {"table": "no such table"}}


def _set_cell(table: str) -> Dict[str, Any]:
    return {"method": "table.set_cell", "params": {"table": table, "row": 0, "col": 0, "value": 1}}


def _failed_batch(app: tg.Session, first: Dict[str, Any]) -> None:
    res = app.call("app.batch", commands=[first, FAILING_STEP])
    assert res["ok"] is False and res["rolled_back"] is True


def _assert_unsaved(app: tg.Session) -> None:
    with pytest.raises(tg.ToriGraphError, match="unsaved changes"):
        app.call("app.new_project", force=False)


# --------------------------------------------------------------------------- app.batch rollback


def test_rolled_back_batch_keeps_unsaved_changes(tg_app: tg.Session, tmp_path: Path) -> None:
    tg_app.call("app.new_project", force=True)
    try:
        # untitled project
        tg_app.create_table({"x": [1.0, 2.0]}, name="Unsaved")
        _failed_batch(tg_app, _set_cell("Unsaved"))
        _assert_unsaved(tg_app)

        # project on disk: unmodified stays unmodified, modified stays modified
        tg_app.call("app.save_project", path=str(tmp_path / "日本語 p.sciprj"))
        _failed_batch(tg_app, _set_cell("Unsaved"))
        tg_app.call("table.set_cell", table="Unsaved", row=1, col=0, value=7)
        _failed_batch(tg_app, _set_cell("Unsaved"))
        _assert_unsaved(tg_app)
        assert tg_app.call("table.get_column_data", table="Unsaved", col=0)["data"] == [1.0, 7.0]
    finally:
        tg_app.call("app.new_project", force=True)


def test_rolled_back_batch_keeps_saved_project_unmodified(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    tg_app.call("app.new_project", force=True)
    tg_app.create_table({"x": [1.0, 2.0]}, name="Saved")
    tg_app.call("app.save_project", path=str(tmp_path / "saved.sciprj"))
    _failed_batch(tg_app, _set_cell("Saved"))
    tg_app.call("app.new_project", force=False)  # nothing to lose: accepted


def test_rolled_back_batch_on_emptied_project_is_still_modified(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    """The rollback paths without a snapshot (no window / one untouched table) as well."""
    path = str(tmp_path / "p.sciprj")
    tg_app.call("app.new_project", force=True)
    try:
        tg_app.create_table({"x": [1.0]}, name="T")
        tg_app.call("app.save_project", path=path)
        tg_app.call("app.close_window", name="T")
        _failed_batch(tg_app, {"method": "table.create", "params": {"name": "Tmp"}})
        assert tg_app.info()["window_count"] == 0
        _assert_unsaved(tg_app)

        tg_app.call("table.create", name="Blank", rows=3, cols=2)
        _failed_batch(tg_app, _set_cell("Blank"))
        assert tg_app.info()["window_count"] == 1
        _assert_unsaved(tg_app)
    finally:
        tg_app.call("app.new_project", force=True)


# --------------------------------------------------------------------------- large responses


def test_tcp_response_larger_than_the_request_limit_is_accepted() -> None:
    """The 64 MiB limit is the server's limit for requests; its responses may be larger."""
    size = 65 * 1024 * 1024
    srv = socket.create_server(("127.0.0.1", 0))

    def serve() -> None:
        conn, _ = srv.accept()
        with conn:
            conn.recv(4096)  # rpc.auth
            conn.sendall(b'{"jsonrpc": "2.0", "id": 0, "result": {"authenticated": true}}\n')
            conn.sendall(b"x" * size + b"\n" + b"next\n")
            while conn.recv(4096):  # until the client closes
                pass

    th = threading.Thread(target=serve, daemon=True)
    th.start()
    transport = _TcpTransport("127.0.0.1", srv.getsockname()[1], timeout=30.0, token="t")
    try:
        assert len(transport.recv_line()) == size
        assert transport.recv_line() == b"next"
    finally:
        transport.close()
        th.join(10)
        srv.close()


def test_large_matrix_can_be_read_back(tg_app: tg.Session) -> None:
    np = pytest.importorskip("numpy")
    n = 2000
    m = tg_app.create_matrix(n, n)
    try:
        m.set_formula("sin(i*1.234)*cos(j*0.777)/3")
        arr = m.to_numpy()  # > 64 MiB of JSON
        assert arr.shape == (n, n)
        i, j = 1999, 1234
        assert arr[i, j] == pytest.approx(
            np.sin((i + 1) * 1.234) * np.cos((j + 1) * 0.777) / 3, abs=1e-9
        )
        assert tg_app.usable
    finally:
        tg_app.call("app.close_window", name=m.name)


# --------------------------------------------------------------------------- repeated column names


def _columns(data: Any, **kwargs: Any) -> Dict[str, List[Any]]:
    cols, order, *_ = _coerce_tabular_input(data, **kwargs)
    assert list(cols) == order
    return cols


def test_dataframe_with_repeated_column_names_keeps_every_column() -> None:
    pd = pytest.importorskip("pandas")
    df = pd.DataFrame([[1, 2, 3], [4, 5, 6]], columns=["A", "B", "A"])
    assert _columns(df) == {"A": [1, 4], "B": [2, 5], "A 1": [3, 6]}
    # the generated name does not take the name of a real column
    df = pd.DataFrame([[1, 2, 3]], columns=["A", "A", "A 1"])
    assert _columns(df) == {"A": [1], "A 2": [2], "A 1": [3]}
    # names that are equal only as text, and an index named like a column
    assert _columns(pd.DataFrame([[1, 2]], columns=[1, "1"])) == {"1": [1], "1 1": [2]}
    df = pd.DataFrame({"t": [7, 8]}, index=pd.Index([0, 1], name="t"))
    assert _columns(df) == {"t": [0, 1], "t 1": [7, 8]}
    # col_names still renames by position
    df = pd.DataFrame([[1, 2]], columns=["A", "A"])
    assert _columns(df, col_names=["p", "q"]) == {"p": [1], "q": [2]}


def test_mapping_keys_equal_as_text_keep_every_column() -> None:
    assert _columns({1: [10], "1": [20]}) == {"1": [10], "1 1": [20]}


def test_dataframe_is_not_a_column_of_values() -> None:
    pd = pytest.importorskip("pandas")
    with pytest.raises(TypeError, match="1D sequence"):
        _coerce_1d_sequence(pd.DataFrame({"a": [1, 2]}))


def test_repeated_column_names_reach_the_table(tg_app: tg.Session) -> None:
    pd = pytest.importorskip("pandas")
    df = pd.DataFrame([[1, 2, 3], [4, 5, 6]], columns=["A", "B", "A"])
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        table = tg_app.create_table(df)
    try:
        assert table.get_data_dict() == {"A": [1, 4], "B": [2, 5], "A 1": [3, 6]}
    finally:
        tg_app.call("app.close_window", name=table.name)
