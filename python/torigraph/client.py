"""Pure-Python 3.8+ JSON-RPC 2.0 client SDK for ToriGraph."""

from __future__ import annotations

import ctypes
import ipaddress
import json
import math
import os
import posixpath
import queue
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import warnings
import weakref
from decimal import Decimal
from numbers import Real
from pathlib import Path
from typing import (
    Any,
    Callable,
    Dict,
    Iterable,
    List,
    Mapping,
    Optional,
    Sequence,
    Tuple,
    Union,
    overload,
)


class ToriGraphError(RuntimeError):
    """Base exception for ToriGraph SDK errors."""


class TransportError(ToriGraphError):
    """Raised when the underlying TCP or Named Pipe connection fails.

    Two subclasses tell the usual causes apart (both are still ``TransportError``):
    :class:`ToriGraphTimeoutError` (no answer in time -- ToriGraph may still be busy)
    and :class:`ToriGraphDisconnectedError` (connection lost, closed or invalidated).
    """


class ToriGraphTimeoutError(TransportError):
    """No answer arrived within ``rpc_timeout``.

    ToriGraph may still be working on the request (long fit, big import).  The
    session is invalidated so a late answer cannot be mistaken for the next one;
    call :meth:`Session.reconnect` to continue, or raise ``rpc_timeout=`` next time.
    """


class ToriGraphDisconnectedError(TransportError):
    """The connection was lost, closed by the peer, or the session was invalidated.

    Unlike :class:`ToriGraphTimeoutError` there is no pending work to wait for:
    call :meth:`Session.reconnect` (same endpoint) or connect / launch again.
    """


class BatchReadError(ToriGraphError):
    """A synchronous read (``get_*`` / ``info`` / ``to_dataframe`` ...) was attempted
    inside ``with app.batch():``, where calls are only recorded, not executed."""


class BatchTokenScopeError(ToriGraphError, ValueError):
    """A ``$steps[i]`` token recorded by one ``with app.batch():`` block was passed to a call
    recorded by a different (typically nested) batch.

    Each batch numbers its own steps from 0 and is sent on its own, so inside an inner batch
    ``$steps[0]`` would silently resolve to the *inner* step 0, not the outer step that produced
    the token. Use the value only inside its own batch, or read the real name after that
    batch has run.
    """


class RpcError(ToriGraphError):
    """Raised when ToriGraph returns a JSON-RPC 2.0 error object.

    When the server lists valid choices (palette names, sample IDs, ...) they are in
    ``.available`` and the first 10 are also part of ``str(exc)``.
    """

    #: How many ``available`` candidates are spelled out in the exception message.
    MAX_SHOWN_CANDIDATES = 10

    def __init__(self, code: int, message: str, data: Any = None) -> None:
        available: Optional[List[str]] = (
            [str(x) for x in data["available"]]
            if isinstance(data, Mapping) and isinstance(data.get("available"), (list, tuple))
            else None
        )
        text = f"[RPC {code}] {message}"
        if available:
            shown = ", ".join(available[: self.MAX_SHOWN_CANDIDATES])
            more = len(available) - self.MAX_SHOWN_CANDIDATES
            text += f" (available: {shown}" + (f", ... +{more} more" if more > 0 else "") + ")"
        super().__init__(text)
        self.code = int(code)
        self.message = str(message)
        self.data = data
        self.available: Optional[List[str]] = available


ToriGraphRpcError = RpcError


class ToriGraphVersionWarning(UserWarning):
    """Emitted when the connected ToriGraph application and this SDK have different versions."""


#: Default time (seconds) to wait for the answer to one RPC call.  Separate from
#: the start-up / connect timeout of :func:`launch` and :func:`connect`; override
#: per session with ``rpc_timeout=`` or per call with ``Session.call(..., rpc_timeout=)``.
DEFAULT_RPC_TIMEOUT = 120.0


def _cleanup_spawned_session(
    proc: Optional[subprocess.Popen[bytes]],
    transport: Any,
    cleanup_files: Sequence[str],
) -> None:
    """GC / explicit cleanup helper for spawned ToriGraph child processes and temp files."""
    if transport is not None:
        try:
            transport.close()
        except Exception:
            pass
    if proc is not None:
        try:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5.0)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=2.0)
        except Exception:
            pass
    for fpath in cleanup_files:
        try:
            if not fpath:
                continue
            if os.path.isdir(fpath) and not os.path.islink(fpath):
                shutil.rmtree(fpath, ignore_errors=True)
            elif os.path.exists(fpath):
                os.remove(fpath)
        except OSError:
            pass


# Guards only against an endless line. The 64 MiB frame limit of the server is for requests:
# its answers (a 2000 x 2000 matrix, a column with millions of rows) may be much larger.
_MAX_RPC_RESPONSE_BYTES = 2 * 1024 * 1024 * 1024


def _is_ascii_digits(value: str) -> bool:
    return bool(value) and value.isascii() and value.isdigit()


_MAX_INT_DIGITS = 10


_MAX_TIMEOUT_SECONDS = 86400.0 * 7  # 7 days; safely below poll()/Win32 DWORD ms and _PyTime limits


def _validate_timeout(value: float, label: str = "timeout") -> float:
    if isinstance(value, bool):
        raise TransportError(
            f"Invalid {label} {value!r}: expected a positive finite number <= {_MAX_TIMEOUT_SECONDS:g}s."
        )
    try:
        timeout = float(value)
    except (TypeError, ValueError, OverflowError) as exc:
        raise TransportError(
            f"Invalid {label} {value!r}: expected a positive finite number <= {_MAX_TIMEOUT_SECONDS:g}s."
        ) from exc
    if not (math.isfinite(timeout) and 0 < timeout <= _MAX_TIMEOUT_SECONDS):
        raise TransportError(
            f"Invalid {label} {value!r}: expected a positive finite number <= {_MAX_TIMEOUT_SECONDS:g}s."
        )
    return timeout


def _parse_tcp_port(port_s: str, endpoint: str) -> int:
    if not _is_ascii_digits(port_s) or len(port_s) > _MAX_INT_DIGITS:
        raise TransportError(f"Invalid TCP endpoint '{endpoint}'.")
    port = int(port_s)
    if not (1 <= port <= 65535):
        raise TransportError(
            f"Invalid TCP port {port} in endpoint '{endpoint}' (expected 1..65535)."
        )
    return port


def _emit_warnings(result: Any) -> None:
    """Raise the ``warnings`` of a plot result as ``UserWarning`` at the caller of the SDK method."""
    for message in result.get("warnings", []):
        warnings.warn(message, UserWarning, stacklevel=3)


def _warn_ignored_params(result: Any) -> None:
    """Report the parameters ToriGraph did not know as ``UserWarning`` at the user's own line."""
    messages = result.get("param_warnings") if isinstance(result, Mapping) else None
    if not messages:
        return
    level = 2
    frame = sys._getframe(1)
    while frame.f_back is not None and frame.f_globals.get("__name__") == __name__:
        frame = frame.f_back
        level += 1
    for message in messages:
        warnings.warn(str(message), UserWarning, stacklevel=level)


def _is_missing_scalar(value: Any) -> bool:
    """Detect None, NaN/Inf floats, and duck-typed pandas/numpy NA/NaT scalars without imports."""
    if value is None:
        return True
    if isinstance(value, float) and not math.isfinite(value):
        return True
    tname = type(value).__name__
    if tname in ("NAType", "NaTType", "MaskedConstant"):
        return True
    tmod = getattr(type(value), "__module__", "")
    if tmod.startswith(("pandas", "numpy")) and str(value) in ("NaT", "<NA>"):
        return True
    return False


def _plain_time_values(value: Any) -> Any:
    """Prepare a NumPy scalar or array for ``item()`` / ``tolist()``; other values are returned as is.

    For dates finer than a microsecond (``datetime64[ns]``, the unit of pandas < 3) and for
    some durations these return bare integers, so the meaning of the values would be lost.
    """
    dtype = getattr(value, "dtype", None)
    kind = getattr(dtype, "kind", None)
    if kind == "m" and hasattr(value, "astype"):
        raise TypeError(
            "timedelta64 values have no fixed unit in ToriGraph; convert them to numbers first, "
            "e.g. values / np.timedelta64(1, 's') for seconds."
        )
    if kind == "M" and getattr(dtype, "str", "").endswith(("ns]", "ps]", "fs]", "as]")):
        return value.astype("datetime64[us]")
    return value


def _numpy_scalar_item(value: Any) -> Any:
    """``value.item()`` of a NumPy scalar / 0-D array, else ``value`` itself."""
    if not (hasattr(value, "item") and callable(value.item)) or int(getattr(value, "ndim", 0)) != 0:
        return value
    value = _plain_time_values(value)
    try:
        item = value.item()
    except Exception:
        return value
    # np.longdouble has no Python counterpart: item() gives np.longdouble again
    return value if type(item) is type(value) else item


def _coerce_scalar(value: Any) -> Any:
    """Convert scalar values (including numpy scalars, NA/NaN/Inf, Path, dates) to JSON-safe Python types.

    Raises :class:`TypeError` for a value that a worksheet cell cannot hold.
    """
    if value is None or isinstance(value, (bool, int, str)):
        return value
    if isinstance(value, float):
        return value if math.isfinite(value) else None
    if isinstance(value, os.PathLike):
        return os.fspath(value)
    if _is_missing_scalar(value):
        return None
    if isinstance(value, (BatchStepRef, TableProxy, MatrixProxy, GraphProxy, WorkbookProxy)):
        return value  # replaced by its name / token in _sanitize_for_json
    item = _numpy_scalar_item(value)
    if item is not value:
        return _coerce_scalar(item)
    if isinstance(value, (Real, Decimal)):  # np.longdouble, Fraction, Decimal
        number = float(value)
        return number if math.isfinite(number) else None
    if hasattr(value, "isoformat") and callable(value.isoformat):
        try:
            return value.isoformat()
        except Exception:
            pass
    raise TypeError(
        f"A cell value must be a number, text, date or None, got {type(value).__name__}: "
        f"{str(value)[:80]}. Convert it first (complex -> .real / abs(), duration -> seconds, "
        "bytes -> .decode(), others -> str())."
    )


def _is_ndarray_like(obj: Any) -> bool:
    """Duck-typed check for numpy.ndarray (or compatible N-dimensional array) with zero imports."""
    if isinstance(obj, (str, bytes, bytearray, Mapping)):
        return False
    return (
        hasattr(obj, "ndim")
        and hasattr(obj, "shape")
        and (hasattr(obj, "tolist") or hasattr(obj, "__array_interface__"))
        and not hasattr(obj, "columns")
    )


def _is_polars_dataframe(obj: Any) -> bool:
    if isinstance(obj, Mapping):
        return False
    tmod = getattr(type(obj), "__module__", "")
    if tmod.startswith("polars") and hasattr(obj, "columns") and hasattr(obj, "to_dict"):
        return True
    return hasattr(obj, "columns") and hasattr(obj, "schema") and hasattr(obj, "to_dict") and hasattr(obj, "get_columns")


def _is_pandas_dataframe(obj: Any) -> bool:
    if isinstance(obj, Mapping) or _is_polars_dataframe(obj):
        return False
    return hasattr(obj, "columns") and hasattr(obj, "index") and hasattr(obj, "iloc")


def _is_dataframe_like(obj: Any) -> bool:
    return _is_pandas_dataframe(obj) or _is_polars_dataframe(obj)


def _is_1d_series_or_array(obj: Any) -> bool:
    if isinstance(obj, (str, bytes, bytearray, Mapping)) or _is_dataframe_like(obj):
        return False
    if hasattr(obj, "to_list") and callable(obj.to_list):
        return True
    if _is_ndarray_like(obj):
        return int(obj.ndim) == 1
    return False


def _extract_series_attrs(seq: Any) -> Dict[str, str]:
    """Extract optional 'name', 'units', 'long_name', 'comment' from a pandas/polars Series."""
    out: Dict[str, str] = {}
    sname = getattr(seq, "name", None)
    if isinstance(sname, str) and sname.strip():
        out["name"] = sname
    attrs = getattr(seq, "attrs", None)
    if isinstance(attrs, Mapping):
        for key in ("units", "unit", "long_name", "comment"):
            val = attrs.get(key)
            if isinstance(val, str) and val:
                out["units" if key == "unit" else key] = val
    return out


def _coerce_1d_sequence(seq: Any) -> List[Any]:
    """Convert any 1D iterable, numpy ndarray, pandas Series, or polars Series to a sanitized Python list."""
    # (iterating over a DataFrame would give its column labels, not values)
    if isinstance(seq, (str, bytes, bytearray)) or _is_dataframe_like(seq):
        raise TypeError(f"Expected 1D sequence of column values, got {type(seq).__name__}.")
    if hasattr(seq, "to_list") and callable(seq.to_list):
        raw = seq.to_list()
    elif _is_ndarray_like(seq):
        ndim = int(seq.ndim)
        seq = _plain_time_values(seq)
        if ndim == 1:
            raw = seq.tolist()
        elif ndim == 2 and int(seq.shape[1]) == 1:
            raw = [row[0] for row in seq.tolist()]
        else:
            raise ValueError(f"Column values expect a 1D array, got shape {tuple(seq.shape)}.")
    elif hasattr(seq, "tolist") and callable(seq.tolist):
        raw = seq.tolist()
    elif isinstance(seq, (list, tuple)):
        raw = seq
    else:
        raw = list(seq)
    return [_coerce_scalar(v) for v in raw]


def _unique_column_names(names: Sequence[str]) -> List[str]:
    """Rename repeated names to ``"A 1"``, ``"A 2"``, ... without taking a name that is in use."""
    seen = set()
    out: List[str] = []
    for name in names:
        unique, n = name, 0
        while unique in seen or (n > 0 and unique in names):
            n += 1
            unique = f"{name} {n}"
        seen.add(unique)
        out.append(unique)
    return out


def _coerce_tabular_input(
    data: Any,
    col_names: Optional[Sequence[str]] = None,
    *,
    include_index: Optional[bool] = None,
) -> Tuple[
    Dict[str, List[Any]],
    List[str],
    Dict[str, str],
    Dict[str, str],
    Dict[str, str],
    Dict[str, str],
]:
    """Coerce DataFrame / ndarray / Mapping into ``(cols_dict, col_order, units, long_names, comments, designations)``."""
    units: Dict[str, str] = {}
    long_names: Dict[str, str] = {}
    comments: Dict[str, str] = {}
    designations: Dict[str, str] = {}

    def _apply_col_names_override(
        raw_cols: List[str],
        cols: Dict[str, List[Any]],
        u: Dict[str, str],
        ln: Dict[str, str],
        cm: Dict[str, str],
        des: Dict[str, str],
        *,
        allow_subset: bool = True,
    ) -> Tuple[Dict[str, List[Any]], List[str], Dict[str, str], Dict[str, str], Dict[str, str], Dict[str, str]]:
        if col_names is None:
            return cols, raw_cols, u, ln, cm, des
        override = [str(c) for c in col_names]
        if len(set(override)) != len(override):
            raise ValueError(
                f"col_names ({override!r}) must not contain duplicate column names."
            )
        if not override and raw_cols:
            raise ValueError(
                f"col_names must not be empty when input has columns ({raw_cols!r})."
            )
        if allow_subset and all(c in cols for c in override):
            keep = set(override)
            return (
                {c: cols[c] for c in override},
                override,
                {k: v for k, v in u.items() if k in keep},
                {k: v for k, v in ln.items() if k in keep},
                {k: v for k, v in cm.items() if k in keep},
                {k: v for k, v in des.items() if k in keep},
            )
        if len(override) == len(raw_cols):
            rename_map = dict(zip(raw_cols, override))
            return (
                {override[i]: cols[raw_cols[i]] for i in range(len(raw_cols))},
                override,
                {rename_map.get(k, k): v for k, v in u.items()},
                {rename_map.get(k, k): v for k, v in ln.items()},
                {rename_map.get(k, k): v for k, v in cm.items()},
                {rename_map.get(k, k): v for k, v in des.items()},
            )
        raise ValueError(
            f"col_names ({override!r}) must either be a subset/reordering of existing "
            f"columns ({raw_cols!r}) or have the same length ({len(raw_cols)})."
        )

    # 1. Polars DataFrame
    if _is_polars_dataframe(data):
        as_dict = data.to_dict(as_series=False)
        raw_cols = [str(c) for c in data.columns]
        cols_dict = {str(k): [_coerce_scalar(v) for v in vals] for k, vals in as_dict.items()}
        return _apply_col_names_override(raw_cols, cols_dict, units, long_names, comments, designations)

    # 2. Pandas DataFrame
    if _is_pandas_dataframe(data):
        cols_dict = {}
        ordered: List[str] = []
        idx = getattr(data, "index", None)
        idx_name = getattr(idx, "name", None)
        use_index = (
            bool(include_index)
            if include_index is not None
            else (idx is not None and idx_name is not None and bool(str(idx_name).strip()))
        )
        col_labels = list(data.columns)
        names = [str(c) for c in col_labels]
        if use_index and idx is not None:
            iname = str(idx_name).strip() if (idx_name is not None and str(idx_name).strip()) else "Index"
            names = [iname, *names]
            ordered.append(iname)
            cols_dict[iname] = _coerce_1d_sequence(idx)
            designations[iname] = "X"

        names = _unique_column_names(names)[len(ordered):]
        for i, (col, cname) in enumerate(zip(col_labels, names)):
            ser = data[col]
            if _is_dataframe_like(ser):  # repeated label: data[col] is every column named so
                ser = data.iloc[:, i]
            ordered.append(cname)
            cols_dict[cname] = _coerce_1d_sequence(ser)
            s_attrs = _extract_series_attrs(ser)
            if "units" in s_attrs:
                units[cname] = s_attrs["units"]
            if "long_name" in s_attrs:
                long_names[cname] = s_attrs["long_name"]
            if "comment" in s_attrs:
                comments[cname] = s_attrs["comment"]

        attrs = getattr(data, "attrs", None)
        if isinstance(attrs, Mapping):
            if isinstance(attrs.get("units"), Mapping):
                for k, v in attrs["units"].items():
                    if v is not None and str(v) != "":
                        units[str(k)] = str(v)
            if isinstance(attrs.get("long_names"), Mapping):
                for k, v in attrs["long_names"].items():
                    if v is not None and str(v) != "":
                        long_names[str(k)] = str(v)
            if isinstance(attrs.get("comments"), Mapping):
                for k, v in attrs["comments"].items():
                    if v is not None and str(v) != "":
                        comments[str(k)] = str(v)
            if isinstance(attrs.get("designations"), Mapping):
                for k, v in attrs["designations"].items():
                    if v is not None and str(v) != "":
                        designations[str(k)] = str(v)

        return _apply_col_names_override(ordered, cols_dict, units, long_names, comments, designations)

    # 3. Mapping[str, Sequence | ndarray | Series]
    if isinstance(data, Mapping):
        cols_dict = {}
        raw_cols = []
        for ck, val in zip(_unique_column_names([str(k) for k in data]), data.values()):
            raw_cols.append(ck)
            cols_dict[ck] = _coerce_1d_sequence(val)
            s_attrs = _extract_series_attrs(val)
            if "units" in s_attrs:
                units[ck] = s_attrs["units"]
            if "long_name" in s_attrs:
                long_names[ck] = s_attrs["long_name"]
            if "comment" in s_attrs:
                comments[ck] = s_attrs["comment"]
        return _apply_col_names_override(raw_cols, cols_dict, units, long_names, comments, designations)

    # 4. NumPy ndarray (structured, 1D, or 2D)
    if _is_ndarray_like(data):
        dtype_names = getattr(getattr(data, "dtype", None), "names", None)
        if dtype_names:
            raw_fields = [str(fn) for fn in dtype_names]
            cols_dict = {fn: _coerce_1d_sequence(data[fn]) for fn in raw_fields}
            return _apply_col_names_override(raw_fields, cols_dict, units, long_names, comments, designations)

        ndim = int(data.ndim)
        if ndim == 1:
            raw_cols = ["Y"]
            cols_dict = {"Y": _coerce_1d_sequence(data)}
            return _apply_col_names_override(
                raw_cols, cols_dict, units, long_names, comments, designations,
                allow_subset=False,
            )
        if ndim == 2:
            n_rows, n_cols = int(data.shape[0]), int(data.shape[1])
            if n_cols == 0:
                if col_names is not None and len(col_names) > 0:
                    raise ValueError(
                        f"col_names ({[str(c) for c in col_names]!r}) must be empty for a 0-column 2D array."
                    )
                return {}, [], units, long_names, comments, designations
            raw_2d = _plain_time_values(data).tolist()
            if n_cols == 1:
                raw_cols = ["Y"]
            elif n_cols == 2:
                raw_cols = ["X", "Y"]
            else:
                raw_cols = ["X"] + [f"Y{j}" for j in range(1, n_cols)]
            cols_dict = {
                raw_cols[j]: [_coerce_scalar(raw_2d[r][j]) for r in range(n_rows)]
                for j in range(n_cols)
            }
            if n_cols >= 2:
                designations[raw_cols[0]] = "X"
            return _apply_col_names_override(
                raw_cols, cols_dict, units, long_names, comments, designations,
                allow_subset=False,
            )
        raise ValueError(f"Tabular data expects a 1D or 2D array, got shape {tuple(data.shape)}.")

    raise TypeError(
        f"Unsupported tabular data type {type(data).__name__!r}; expected dict, DataFrame, or 1D/2D ndarray."
    )


def _coerce_2d_matrix(data: Any) -> List[List[Optional[float]]]:
    """Coerce a 2D nested sequence, numpy.ndarray, or DataFrame into row-major ``List[List[Optional[float]]]``."""
    def _to_cell(v: Any) -> Optional[float]:
        try:
            sv = _coerce_scalar(v)
            if sv is None:
                return None
            fv = float(sv)
            return fv if math.isfinite(fv) else None
        except (TypeError, ValueError) as exc:
            raise ValueError(f"Matrix cell must be numeric or None/NaN, got {v!r}.") from exc

    if _is_polars_dataframe(data):
        cols = [data[c].to_list() for c in data.columns]
        if not cols:
            return []
        n_r = len(cols[0])
        return [[_to_cell(cols[c][r]) for c in range(len(cols))] for r in range(n_r)]

    if _is_pandas_dataframe(data):
        raw_vals = _plain_time_values(data.to_numpy()).tolist() if hasattr(data, "to_numpy") else [list(row) for _, row in data.iterrows()]
        return [[_to_cell(v) for v in row] for row in raw_vals]

    if _is_ndarray_like(data):
        ndim = int(data.ndim)
        if ndim != 2:
            raise ValueError(f"Matrix expects a 2D array, got shape {tuple(data.shape)}.")
        return [[_to_cell(v) for v in row] for row in _plain_time_values(data).tolist()]

    rows_list = list(data)
    return [[_to_cell(v) for v in row] for row in rows_list]


class _BatchToken(str):
    """A ``$steps[i]...`` string that remembers which :class:`BatchContext` recorded step ``i``.

    It is an ordinary ``str`` for comparison, formatting and JSON; the owner is only used to
    refuse the token in a call recorded by a *different* batch (see
    :class:`BatchTokenScopeError`).
    """

    __slots__ = ("_owner_ref",)

    def __new__(cls, text: str, owner: Optional["BatchContext"] = None) -> "_BatchToken":
        obj = super().__new__(cls, text)
        obj._owner_ref = weakref.ref(owner) if owner is not None else None
        return obj

    def _owner(self) -> Optional["BatchContext"]:
        return self._owner_ref() if self._owner_ref is not None else None

    # immutable like str: copies keep the owner, pickling gives a plain str
    def __copy__(self) -> "_BatchToken":
        return self

    def __deepcopy__(self, memo: Any) -> "_BatchToken":
        return self

    def __reduce__(self) -> Any:
        return (str, (str(self),))


def _keep_token_str(value: Any) -> str:
    """``str(value)``, except that a :class:`_BatchToken` keeps its recording batch."""
    return value if isinstance(value, _BatchToken) else str(value)


class BatchStepRef:
    """Lazy pipeline reference token resolving to ``$steps[i].<field>`` inside ``app.batch``."""

    def __init__(self, step_index: int, path: str = "", _owner: Optional["BatchContext"] = None) -> None:
        self._idx = int(step_index)
        self._path = str(path)
        self._owner_ref = weakref.ref(_owner) if _owner is not None else None

    def _owner(self) -> Optional["BatchContext"]:
        return self._owner_ref() if self._owner_ref is not None else None

    def __getattr__(self, attr: str) -> "BatchStepRef":
        if attr.startswith("_"):
            raise AttributeError(attr)
        sub = f"{self._path}.{attr}" if self._path else attr
        return BatchStepRef(self._idx, sub, self._owner())

    def __getitem__(self, key: Union[int, str]) -> "BatchStepRef":
        if isinstance(key, int):
            sub = f"{self._path}[{key}]"
        else:
            sub = f"{self._path}.{key}" if self._path else str(key)
        return BatchStepRef(self._idx, sub, self._owner())

    def to_token(self) -> str:
        text = f"$steps[{self._idx}].{self._path}" if self._path else f"$steps[{self._idx}]"
        # a ref made by BatchContext.add() carries its batch; a hand-made BatchStepRef(i) does not
        return _BatchToken(text, self._owner()) if self._owner_ref is not None else text

    def __str__(self) -> str:
        return self.to_token()

    def __repr__(self) -> str:
        return f"BatchStepRef({self.to_token()!r})"


_READ_ONLY_RPC_SUFFIXES = ("get_", "list_", "describe", "to_python")
_READ_ONLY_RPC_NAMES = frozenset(
    {
        "ping", "info", "inspect", "query", "supported_methods", "column_stats",
        "table.row_stats", "matrix.determinant", "app.check_updates",
        "app.info", "app.supported_methods", "app.describe_api", "app.list_windows", "app.window_info",
        "graph.inspect", "gadget.query", "workbook.list",
    }
)


def _coerce_designations_mapping(
    designations: Optional[Union[Sequence[str], Mapping[str, str]]],
    column_order: Sequence[str],
    total_cols: Optional[int] = None,
) -> Dict[str, str]:
    """Normalize dict or positional list/tuple designations into ``{col_name: role}``."""
    if designations is None:
        return {}
    if isinstance(designations, Mapping):
        return {str(k): str(v) for k, v in designations.items()}
    if isinstance(designations, (str, bytes)):
        raise TypeError("designations must be a mapping or a sequence of role strings, not a single string.")
    role_list = [str(d) for d in designations]
    cap = max(len(column_order), int(total_cols) if total_cols is not None else 0)
    if len(role_list) > cap:
        raise ValueError(
            f"designations has {len(role_list)} entries but the table has only {cap} columns."
        )
    return dict(zip(column_order, role_list))


def _is_read_only_rpc(method: str) -> bool:
    """True for RPC methods that only *return* data (so they cannot be batch-recorded)."""
    m = str(method)
    if m in _READ_ONLY_RPC_NAMES:
        return True
    tail = m.rsplit(".", 1)[-1]
    return tail in _READ_ONLY_RPC_NAMES or tail.startswith(_READ_ONLY_RPC_SUFFIXES)


class _BatchRecordedResult(dict):
    """Placeholder result dict returned by ``Session.call`` while recording inside ``with app.batch():``."""

    def __init__(
        self,
        step_index: int,
        method: str,
        params: Mapping[str, Any],
        owner: Optional["BatchContext"] = None,
    ) -> None:
        self._owner_ref = weakref.ref(owner) if owner is not None else None
        self._step_index = int(step_index)
        name_token = self._token("name")
        super().__init__(ok=True, name=name_token, _batch_step=step_index, _method=method)
        self._method = str(method)
        self._params = dict(params)
        if method.startswith("plot.") or method.startswith("graph."):
            super().__setitem__("graph", name_token)

    def _token(self, key: str) -> str:
        owner = self._owner_ref() if self._owner_ref is not None else None
        return _BatchToken(f"$steps[{self._step_index}].{key}", owner)

    def __getitem__(self, key: str) -> Any:
        if dict.__contains__(self, key):
            return dict.__getitem__(self, key)
        return self._token(key)

    def get(self, key: str, default: Any = None) -> Any:
        if dict.__contains__(self, key):
            return dict.__getitem__(self, key)
        if key in ("name", "graph", "table", "matrix"):
            return self._token(key)
        return default


class BatchContext:
    """Context manager & builder for atomic single-round-trip ``app.batch`` pipelines."""

    def __init__(
        self,
        session: "Session",
        *,
        stop_on_error: bool = True,
        atomic: bool = True,
        defer_replot: bool = True,
        raise_on_error: bool = True,
    ) -> None:
        self.session = session
        self.stop_on_error = bool(stop_on_error)
        self.atomic = bool(atomic)
        self.defer_replot = bool(defer_replot)
        self.raise_on_error = bool(raise_on_error)
        self.commands: List[Dict[str, Any]] = []
        self.result: Optional[Dict[str, Any]] = None
        self.response: Optional[Dict[str, Any]] = None
        self.results: List[Any] = []
        self.ok: Optional[bool] = None
        self.rolled_back: bool = False
        self._prev_batch: Optional["BatchContext"] = None
        self._pending_proxies: List[Tuple[int, str, "weakref.ReferenceType[Any]"]] = []
        self._flushed: bool = False

    def _record_raw(self, method: str, params: Dict[str, Any]) -> _BatchRecordedResult:
        if self._flushed:
            self.commands.clear()
            self._pending_proxies.clear()
            self._flushed = False
        self._reject_foreign_tokens(method, params)
        idx = len(self.commands)
        self.commands.append({"method": str(method), "params": params})
        return _BatchRecordedResult(idx, method, params, self)

    def _reject_foreign_tokens(self, method: str, value: Any, where: str = "params") -> None:
        """Raise :class:`BatchTokenScopeError` for a ``$steps[i]`` token recorded by another batch.

        Nested batches are flushed separately and number their steps from 0, so an outer
        batch's ``$steps[0].name`` used in an inner batch would resolve to the inner step 0.
        """
        if isinstance(value, _BatchToken):
            if value._owner_ref is not None and value._owner() is not self:
                raise BatchTokenScopeError(
                    f"'{method}' ({where}) uses {str(value)!r}, which refers to a step of a "
                    "different `with app.batch():` block. Batches are sent separately and each "
                    "numbers its steps from 0, so here it would silently resolve to a step of "
                    "this batch instead. Use it inside the batch that created it, or after that "
                    "batch has run."
                )
            return
        if isinstance(value, Mapping):
            for k, v in value.items():
                self._reject_foreign_tokens(method, v, f"{where}.{k}")
        elif isinstance(value, (list, tuple)):
            for i, v in enumerate(value):
                self._reject_foreign_tokens(method, v, f"{where}[{i}]")

    def _register_proxy(self, proxy: Any, token_name: str) -> None:
        # A proxy named by another batch's token is patched by *that* batch when it runs;
        # registering it here would rename it from this batch's step of the same index.
        if isinstance(token_name, _BatchToken) and token_name._owner_ref is not None:
            owner = token_name._owner()
            if owner is not self:
                if owner is not None:
                    owner._register_proxy(proxy, token_name)
                return
        if token_name.startswith("$steps[") and "]." in token_name:
            body = token_name[len("$steps[") :]
            idx_s, field = body.split("].", 1)
            if _is_ascii_digits(idx_s):
                if len(idx_s) > _MAX_INT_DIGITS:
                    raise ValueError(
                        f"Batch step index is too large in token '{token_name[:64]}'."
                    )
                self._pending_proxies.append((int(idx_s), field, weakref.ref(proxy)))

    def add(
        self,
        method: str,
        params: Optional[Mapping[str, Any]] = None,
        /,
        **kwargs: Any,
    ) -> BatchStepRef:
        """Explicitly append a command to the batch and return a :class:`BatchStepRef`."""
        if self._flushed:
            self.commands.clear()
            self._pending_proxies.clear()
            self._flushed = False
        merged: Dict[str, Any] = {}
        if params is not None:
            merged.update(_sanitize_for_json(dict(params)))
        if kwargs:
            merged.update(_clean_kwargs(kwargs))
        self._reject_foreign_tokens(str(method), merged)
        idx = len(self.commands)
        self.commands.append({"method": str(method), "params": merged})
        return BatchStepRef(idx, _owner=self)

    call = add

    def execute(self) -> Dict[str, Any]:
        """Flush recorded commands to ToriGraph in a single ``app.batch`` RPC call."""
        if not self.commands or self._flushed:
            empty_res: Dict[str, Any] = {
                "ok": True,
                "completed": 0,
                "total": 0,
                "rolled_back": False,
                "results": [],
            }
            if not self._flushed:
                self.result = empty_res
                self.response = empty_res
                self.results = []
                self.ok = True
                self.rolled_back = False
                self._flushed = True
            return self.result if self.result is not None else empty_res

        self._flushed = True
        prev = self.session._active_batch
        self.session._active_batch = None
        try:
            res = self.session.call(
                "app.batch",
                commands=list(self.commands),
                stop_on_error=self.stop_on_error,
                atomic=self.atomic,
                defer_replot=self.defer_replot,
            )
        finally:
            self.session._active_batch = prev

        self.result = res
        self.response = res
        step_results = res.get("results")
        self.results = list(step_results) if isinstance(step_results, list) else []
        self.ok = bool(res.get("ok", True))
        self.rolled_back = bool(res.get("rolled_back", False))

        # Patch recorded proxy .name attributes from server step results
        if self.ok and self.results:
            for step_idx, field, pref in self._pending_proxies:
                obj = pref()
                if obj is not None and 0 <= step_idx < len(self.results):
                    sres = self.results[step_idx]
                    if isinstance(sres, Mapping):
                        resolved = sres.get(field) or sres.get("name") or sres.get("graph")
                        if isinstance(resolved, str) and resolved:
                            obj.name = resolved

        if not self.ok and self.raise_on_error:
            err_info = res.get("error")
            if isinstance(err_info, Mapping):
                code = int(err_info.get("code", -32000))
                msg = str(err_info.get("message", "Batch step failed"))
            else:
                code = -32000
                msg = str(err_info or "Batch execution failed")
            raise RpcError(code, msg, data=res)

        return res

    def __enter__(self) -> "BatchContext":
        self._prev_batch = self.session._active_batch
        self.session._active_batch = self
        return self

    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None:
        self.session._active_batch = self._prev_batch
        self._prev_batch = None
        if exc_type is None and self.commands and not self._flushed:
            self.execute()


def _sanitize_for_json(value: Any) -> Any:
    """Recursively convert NaN/Inf -> None, Path -> str, proxies -> name, and duck-typed arrays -> list."""
    if value is None or isinstance(value, (bool, int, str)):
        return value
    if isinstance(value, BatchStepRef):
        return value.to_token()
    if isinstance(value, float):
        return value if math.isfinite(value) else None
    if isinstance(value, os.PathLike):
        return os.fspath(value)
    if _is_missing_scalar(value):
        return None
    if isinstance(value, (TableProxy, MatrixProxy, GraphProxy, WorkbookProxy)):
        return value.name
    item = _numpy_scalar_item(value)
    if item is not value:
        return _sanitize_for_json(item)
    if isinstance(value, (Real, Decimal)):  # np.longdouble, Fraction, Decimal
        number = float(value)
        return number if math.isfinite(number) else None
    if hasattr(value, "isoformat") and callable(value.isoformat):
        try:
            return value.isoformat()
        except Exception:
            pass
    if isinstance(value, Mapping):
        return {str(k): _sanitize_for_json(v) for k, v in value.items()}
    if isinstance(value, (list, tuple)):
        return [_sanitize_for_json(v) for v in value]
    if hasattr(value, "to_list") and callable(value.to_list) and not _is_dataframe_like(value):
        return _sanitize_for_json(value.to_list())
    if hasattr(value, "tolist") and callable(value.tolist) and not _is_dataframe_like(value):
        plain = _plain_time_values(value).tolist()
        return plain if type(plain) is type(value) else _sanitize_for_json(plain)
    if isinstance(value, Iterable) and not isinstance(value, (bytes, bytearray)):
        return [_sanitize_for_json(v) for v in value]
    return value


def _clean_kwargs(kwargs: Dict[str, Any]) -> Dict[str, Any]:
    """Drop None-valued optional arguments and sanitize remaining values for JSON."""
    return {k: _sanitize_for_json(v) for k, v in kwargs.items() if v is not None}


def _name_of(
    obj: Union[str, "TableProxy", "MatrixProxy", "GraphProxy", "WorkbookProxy", BatchStepRef, None]
) -> Optional[str]:
    if obj is None:
        return None
    if isinstance(obj, BatchStepRef):
        return obj.to_token()
    if isinstance(obj, str):
        return obj
    if hasattr(obj, "name"):
        return _keep_token_str(obj.name)
    return str(obj)


@overload
def _abs_path(path: None) -> None: ...


@overload
def _abs_path(path: Union[str, "os.PathLike[str]"]) -> str: ...


def _abs_path(path: Optional[Union[str, "os.PathLike[str]"]]) -> Optional[str]:
    """Return ``path`` as an absolute local path for sending to ToriGraph.

    ToriGraph runs with its own working folder (``tg.launch`` uses the folder of
    ToriGraph.exe), so every file path the SDK sends is resolved here first: a leading
    ``~`` or ``~/`` (the current user's home) is expanded and a relative path is taken relative to the current directory of
    this Python process.  ``None`` stays ``None`` (an omitted optional argument) and an
    empty string stays empty (the server's "use the default" value).
    """
    if path is None:
        return None
    text = os.fspath(path)
    if isinstance(text, bytes):
        text = os.fsdecode(text)
    if not text.strip():
        return text
    # On Windows expand only the current user's home ("~", "~/x", "~\x"):
    # ntpath.expanduser("~draft.sciprj") would become C:\Users\draft.sciprj,
    # sending a file whose name merely starts with "~" to another folder.
    # POSIX expanduser resolves "~alice/x" through the password database and
    # leaves names of unknown users alone, so it keeps its full behaviour there.
    if os.name != "nt" or text == "~" or text.startswith(("~/", "~\\")):
        text = os.path.expanduser(text)
    return os.path.abspath(text)


def _coerce_col_list(
    items: Optional[Union[int, str, Sequence[Union[int, str]]]]
) -> Optional[List[Union[int, str]]]:
    """Coerce a single str/int column/curve selector or sequence of them into a list (or None)."""
    if items is None:
        return None
    if isinstance(items, (str, int)) and not isinstance(items, bool):
        return [items]
    return list(items)


def _deprecated_alias(canonical: str, old: str) -> Callable[..., Any]:
    """Return a method ``old`` that warns (:class:`DeprecationWarning`) and forwards to ``canonical``.

    Older scripts keep working; new code should use the canonical name, which is the one
    listed in ``python/API.md`` and in ``app.describe_api()`` (``sdk_method``).
    The forward goes through ``getattr`` so a subclass override of ``canonical`` is honoured.
    """

    def _alias(self: Any, *args: Any, **kwargs: Any) -> Any:
        cls_name = type(self).__name__
        warnings.warn(
            f"{cls_name}.{old}() is a deprecated alias; use {cls_name}.{canonical}() instead.",
            DeprecationWarning,
            stacklevel=2,
        )
        return getattr(self, canonical)(*args, **kwargs)

    _alias.__name__ = old
    _alias.__qualname__ = old
    _alias.__doc__ = f"Deprecated alias of :meth:`{canonical}`."
    _alias._torigraph_alias_of = canonical  # type: ignore[attr-defined]
    return _alias


def _is_loopback_host(host: str) -> bool:
    """True only for a loopback IP literal (127.0.0.0/8, ::1) or exactly ``localhost``.

    The local ``tcp_<port>.token`` is sent only to such hosts. A prefix test such as
    ``startswith("127.")`` also matched DNS names like ``127.attacker.example`` and leaked
    the token to whatever they resolve to.
    """
    h = str(host).strip().lower()
    if h.startswith("[") and h.endswith("]"):
        h = h[1:-1]
    if h == "localhost":
        return True
    try:
        return ipaddress.ip_address(h).is_loopback
    except ValueError:
        return False


def _local_tcp_token_candidate_paths(port: int) -> List[Path]:
    """Return candidate local filesystem paths for ToriGraph's ``tcp_<port>.token`` file."""
    fname = f"tcp_{int(port)}.token"
    candidates: List[Path] = []
    local_app_data = os.environ.get("LOCALAPPDATA", "").strip()
    if local_app_data:
        candidates.append(Path(local_app_data) / "ToriGraph" / "rpc" / fname)
    if os.name == "nt":
        candidates.append(Path.home() / "AppData" / "Local" / "ToriGraph" / "rpc" / fname)
    else:
        xdg = os.environ.get("XDG_DATA_HOME", "").strip()
        if xdg:
            candidates.append(Path(xdg) / "ToriGraph" / "rpc" / fname)
        candidates.append(Path.home() / ".local" / "share" / "ToriGraph" / "rpc" / fname)
        candidates.append(
            Path.home() / "Library" / "Application Support" / "ToriGraph" / "rpc" / fname
        )
    temp_dir = tempfile.gettempdir().strip()
    if temp_dir:
        candidates.append(Path(temp_dir) / "ToriGraph" / "rpc" / fname)
    seen: set[str] = set()
    unique: List[Path] = []
    for cand in candidates:
        key = os.path.normcase(os.fspath(cand))
        if key not in seen:
            seen.add(key)
            unique.append(cand)
    return unique


def _find_local_tcp_token_files(port: int) -> List[Path]:
    """Return existing local ``tcp_<port>.token`` files matching standard ToriGraph RPC dirs."""
    found: List[Path] = []
    for cand in _local_tcp_token_candidate_paths(port):
        try:
            if cand.is_file():
                found.append(cand)
        except OSError:
            continue
    return found


def _read_local_tcp_token_file(port: int) -> Optional[str]:
    for cand in _find_local_tcp_token_files(port):
        try:
            tok = cand.read_text(encoding="utf-8").strip()
            if tok:
                return tok
        except OSError:
            continue
    return None


def _resolve_tcp_auth_token(
    host: str,
    port: int,
    explicit_token: Optional[str] = None,
    query_token: Optional[str] = None,
) -> str:
    if explicit_token is not None and str(explicit_token).strip():
        return str(explicit_token).strip()
    if query_token is not None and str(query_token).strip():
        return str(query_token).strip()
    # Resolution order: explicit argument > endpoint query > TORIGRAPH_RPC_TOKEN (loopback only) > token file (loopback only).
    # A stale `tcp_<port>.token` left behind by an earlier run must never override
    # a token the caller supplied on purpose.
    if _is_loopback_host(host):
        env_tok = os.environ.get("TORIGRAPH_RPC_TOKEN", "").strip()
        if env_tok:
            return env_tok
        file_tok = _read_local_tcp_token_file(port)
        if file_tok:
            return file_tok
    return ""


class _TcpTransport:
    """Newline-delimited UTF-8 JSON-RPC 2.0 transport over loopback TCP."""

    def __init__(
        self,
        host: str,
        port: int,
        timeout: float = 30.0,
        token: Optional[str] = None,
        *,
        _query_token: Optional[str] = None,
    ) -> None:
        self.host = host
        self.port = int(port)
        self.timeout = _validate_timeout(timeout)
        sock: Optional[socket.socket] = None
        reader: Any = None
        connect_host = self.host.strip()
        if connect_host.startswith("[") and connect_host.endswith("]"):
            connect_host = connect_host[1:-1]
        try:
            sock = socket.create_connection((connect_host, self.port), timeout=self.timeout)
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            sock.settimeout(self.timeout)
            reader = sock.makefile("rb")
        except BaseException as exc:
            if reader is not None:
                try:
                    reader.close()
                except Exception:
                    pass
            if sock is not None:
                try:
                    sock.close()
                except Exception:
                    pass
            if isinstance(exc, OSError):
                raise TransportError(
                    f"Failed to connect to tcp://{self.host}:{self.port}: {exc}"
                ) from exc
            raise
        self._sock = sock
        self._reader = reader

        auth_token = _resolve_tcp_auth_token(
            self.host, self.port, explicit_token=token, query_token=_query_token
        )
        auth_req = json.dumps(
            {
                "jsonrpc": "2.0",
                "id": 0,
                "method": "rpc.auth",
                "params": {"token": auth_token},
            },
            ensure_ascii=False,
        ).encode("utf-8")
        try:
            raw_auth_resp = self.request_line(auth_req, timeout=self.timeout)
            auth_resp = json.loads(raw_auth_resp.decode("utf-8"))
            if not isinstance(auth_resp, Mapping):
                raise TransportError(
                    f"Invalid rpc.auth response from {self.endpoint}: expected JSON object."
                )
            if auth_resp.get("error") is not None:
                err = auth_resp["error"]
                if isinstance(err, Mapping):
                    raw_code = err.get("code", -32001)
                    err_code = (
                        raw_code
                        if (isinstance(raw_code, int) and not isinstance(raw_code, bool))
                        else -32001
                    )
                else:
                    err_code = -32001
                # Legacy servers predating rpc.auth reply -32601 Method not found and stay open.
                if err_code != -32601:
                    raw_msg = (
                        str(err.get("message", "Unauthorized: rpc.auth required"))
                        if isinstance(err, Mapping)
                        else str(err)
                    )
                    if err_code == -32001:
                        raw_msg = (
                            f"{raw_msg}. Recovery: pass token=..., set TORIGRAPH_RPC_TOKEN, "
                            f"verify the local tcp_{int(self.port)}.token file is readable, "
                            "or connect via a tokenless local pipe:// endpoint shown in Tools -> Python Console."
                        )
                    err_data = err.get("data") if isinstance(err, Mapping) else None
                    raise RpcError(err_code, raw_msg, err_data)
            else:
                auth_result = auth_resp.get("result")
                if isinstance(auth_result, Mapping) and auth_result.get("authenticated") is False:
                    raise RpcError(
                        -32001,
                        f"Authentication rejected by {self.endpoint} (authenticated=false).",
                    )
        except BaseException:
            self.close()
            raise

    @property
    def endpoint(self) -> str:
        return f"tcp://{self.host}:{self.port}"

    def _effective_timeout(self, timeout: Optional[float]) -> float:
        return max(0.05, _validate_timeout(self.timeout if timeout is None else timeout))

    def send_line(self, payload: bytes, timeout: Optional[float] = None) -> None:
        t = self._effective_timeout(timeout)
        try:
            self._sock.settimeout(t)
            self._sock.sendall(payload + b"\n")
        except socket.timeout as exc:
            self.close()
            raise TransportError(f"Timed out after {t:.1f}s sending to {self.endpoint}.") from exc
        except OSError as exc:
            self.close()
            raise TransportError(f"Socket I/O error on {self.endpoint}: {exc}") from exc

    def recv_line(self, timeout: Optional[float] = None) -> bytes:
        """Read the next non-empty response line.

        A timeout leaves the buffered socket reader unusable, so the transport is
        closed; the owning Session then refuses further calls instead of reading a
        late response as the answer to the next request.
        """
        t = self._effective_timeout(timeout)
        deadline = time.monotonic() + t
        try:
            while True:
                rem = deadline - time.monotonic()
                if rem <= 0:
                    self.close()
                    raise TransportError(
                        f"Timed out after {t:.1f}s waiting for a response from {self.endpoint}."
                    )
                self._sock.settimeout(max(0.01, rem))
                line = self._reader.readline(_MAX_RPC_RESPONSE_BYTES + 2)
                if not line:
                    raise TransportError(f"Connection closed by ToriGraph ({self.endpoint}).")
                if len(line) > _MAX_RPC_RESPONSE_BYTES and (
                    not line.endswith(b"\n") or len(line.rstrip(b"\r\n")) > _MAX_RPC_RESPONSE_BYTES
                ):
                    self.close()
                    raise TransportError(
                        f"RPC response frame exceeded {_MAX_RPC_RESPONSE_BYTES} bytes on {self.endpoint}."
                    )
                stripped = line.strip()
                if stripped:
                    return stripped
        except socket.timeout as exc:
            self.close()
            raise TransportError(
                f"Timed out after {t:.1f}s waiting for a response from {self.endpoint}."
            ) from exc
        except OSError as exc:
            self.close()
            raise TransportError(f"Socket I/O error on {self.endpoint}: {exc}") from exc

    def request_line(self, payload: bytes, timeout: Optional[float] = None) -> bytes:
        self.send_line(payload, timeout)
        return self.recv_line(timeout)

    def close(self) -> None:
        try:
            self._reader.close()
        except Exception:
            pass
        try:
            self._sock.close()
        except Exception:
            pass


def _unix_local_socket_candidates(pipe_name: str) -> List[str]:
    """Socket paths to try for a Unix ``pipe://<name>`` endpoint, most likely first.

    ``QLocalServer::listen("<name>")`` creates the socket under ``QDir::tempPath()``, which is
    ``$TMPDIR`` when it is set (macOS always sets it) and ``/tmp`` otherwise.  An absolute name
    (containing ``/``) is used as is.
    """
    if "/" in pipe_name:
        return [pipe_name]
    candidates = [posixpath.join(tempfile.gettempdir(), pipe_name)]
    legacy = f"/tmp/{pipe_name}"
    if posixpath.normpath(legacy) != posixpath.normpath(candidates[0]):
        candidates.append(legacy)
    return candidates


class _LocalPipeTransport:
    """Newline-delimited UTF-8 JSON-RPC 2.0 transport over Windows Named Pipe / Unix socket."""

    def __init__(self, pipe_name: str, timeout: float = 30.0) -> None:
        self.pipe_name = pipe_name
        self.timeout = max(0.05, _validate_timeout(timeout))
        self._buf = bytearray()
        self._win_handle: Any = None
        self._win_osfhandle: Optional[int] = None
        self._unix_sock: Optional[socket.socket] = None
        self._endpoint = f"pipe://{pipe_name}"

        if os.name == "nt":
            import msvcrt

            full_path = (
                pipe_name
                if pipe_name.startswith("\\\\.\\pipe\\")
                else f"\\\\.\\pipe\\{pipe_name}"
            )
            deadline = time.monotonic() + self.timeout
            last_err: Optional[Exception] = None
            kernel32 = getattr(ctypes, "windll", None)
            wait_named_pipe = (
                getattr(kernel32.kernel32, "WaitNamedPipeW", None)
                if kernel32 is not None and hasattr(kernel32, "kernel32")
                else None
            )
            while True:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    break
                if wait_named_pipe is not None:
                    wait_ms = max(1, min(100, int(remaining * 1000.0)))
                    wait_named_pipe(ctypes.c_wchar_p(full_path), ctypes.c_uint32(wait_ms))
                rem_open = deadline - time.monotonic()
                if rem_open <= 0:
                    break
                try:
                    fh = self._run_win_op(
                        lambda: open(full_path, "r+b", buffering=0),
                        "connect",
                        rem_open,
                        on_late_result=self._quiet_close,
                    )
                    try:
                        osfh = int(msvcrt.get_osfhandle(fh.fileno()))
                    except Exception:
                        self._quiet_close(fh)
                        raise
                    self._win_handle = fh
                    self._win_osfhandle = osfh
                    break
                except TransportError as exc:
                    last_err = exc
                    break
                except OSError as exc:
                    last_err = exc
                    sleep_s = min(0.02, max(0.0, deadline - time.monotonic()))
                    if sleep_s <= 0:
                        break
                    time.sleep(sleep_s)
            if self._win_handle is None:
                raise TransportError(
                    f"Failed to open named pipe '{full_path}' within {self.timeout:.2f}s: {last_err}"
                )
        else:
            candidates = _unix_local_socket_candidates(pipe_name)
            errors: List[str] = []
            last_exc: Optional[OSError] = None
            for path in candidates:
                sock: Optional[socket.socket] = None
                try:
                    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                    sock.settimeout(self.timeout)
                    sock.connect(path)
                    self._unix_sock = sock
                    break
                except OSError as exc:
                    if sock is not None:
                        try:
                            sock.close()
                        except OSError:
                            pass
                    errors.append(f"'{path}': {exc}")
                    last_exc = exc
            if self._unix_sock is None:
                raise TransportError(
                    "Failed to connect Unix domain socket " + "; ".join(errors)
                ) from last_exc

    @property
    def endpoint(self) -> str:
        return self._endpoint

    def _abort_win_handle_nonblocking(self) -> None:
        fh = self._win_handle
        osfh = self._win_osfhandle
        self._win_handle = None
        self._win_osfhandle = None
        if osfh is not None and os.name == "nt":
            try:
                ctypes.windll.kernel32.CancelIoEx(ctypes.c_void_p(osfh), None)
            except Exception:
                pass
        if fh is not None:
            try:
                threading.Thread(
                    target=self._quiet_close,
                    args=(fh,),
                    name="torigraph-pipe-close",
                    daemon=True,
                ).start()
            except RuntimeError:
                pass

    @staticmethod
    def _quiet_close(fh: Any) -> None:
        try:
            fh.close()
        except Exception:
            pass

    def _run_win_op(
        self,
        fn: Callable[[], Any],
        op_name: str,
        timeout_sec: float,
        *,
        on_late_result: Optional[Callable[[Any], None]] = None,
    ) -> Any:
        result_q: "queue.Queue[Tuple[bool, Any]]" = queue.Queue(maxsize=1)
        state_lock = threading.Lock()
        state = {"timed_out": False}

        def _worker() -> None:
            try:
                res = fn()
            except BaseException as exc:  # noqa: BLE001
                with state_lock:
                    if not state["timed_out"]:
                        result_q.put_nowait((False, exc))
                return
            is_late = False
            with state_lock:
                if state["timed_out"]:
                    is_late = True
                else:
                    result_q.put_nowait((True, res))
            if is_late and on_late_result is not None:
                on_late_result(res)

        th = threading.Thread(target=_worker, name="torigraph-pipe-io", daemon=True)
        th.start()
        try:
            ok, payload = result_q.get(timeout=max(0.01, timeout_sec))
        except BaseException as exc:
            late_res: Any = None
            has_late = False
            with state_lock:
                state["timed_out"] = True
                try:
                    late_ok, late_payload = result_q.get_nowait()
                    if late_ok:
                        late_res = late_payload
                        has_late = True
                except queue.Empty:
                    pass
            if has_late and on_late_result is not None:
                on_late_result(late_res)
            self._abort_win_handle_nonblocking()
            if isinstance(exc, queue.Empty):
                raise TransportError(
                    f"Named pipe {op_name} timed out after {timeout_sec:.2f}s ({self._endpoint})."
                ) from exc
            raise
        if ok:
            return payload
        raise payload

    def _effective_timeout(self, timeout: Optional[float]) -> float:
        return max(0.05, _validate_timeout(self.timeout if timeout is None else timeout))

    def send_line(self, payload: bytes, timeout: Optional[float] = None) -> None:
        t = self._effective_timeout(timeout)
        msg = payload + b"\n"
        try:
            if self._win_handle is not None:
                fh = self._win_handle
                self._run_win_op(lambda: (fh.write(msg), fh.flush()), "write", t)
                return
            if self._unix_sock is not None:
                self._unix_sock.settimeout(t)
                self._unix_sock.sendall(msg)
                return
            raise TransportError("Transport is closed.")
        except TransportError:
            raise
        except OSError as exc:
            self.close()
            raise TransportError(f"Pipe I/O error on {self._endpoint}: {exc}") from exc

    def request_line(self, payload: bytes, timeout: Optional[float] = None) -> bytes:
        self.send_line(payload, timeout)
        return self.recv_line(timeout)

    def recv_line(self, timeout: Optional[float] = None) -> bytes:
        """Read the next non-empty response line within ``timeout`` seconds.

        On timeout the pipe is closed (a late response must never be read as the
        answer to a later request).
        """
        t = self._effective_timeout(timeout)
        deadline = time.monotonic() + t
        searched = 0  # bytes of the buffer known to hold no line end
        try:
            if self._win_handle is not None:
                peek_fn = ctypes.windll.kernel32.PeekNamedPipe
                avail = ctypes.c_uint32(0)
                sleep_step = 0.001
                while True:
                    nl = self._buf.find(b"\n", searched)
                    if nl >= 0:
                        searched = 0
                        if nl > _MAX_RPC_RESPONSE_BYTES:
                            self._abort_win_handle_nonblocking()
                            self._buf.clear()
                            raise TransportError(
                                f"RPC response frame exceeded {_MAX_RPC_RESPONSE_BYTES} bytes on {self._endpoint}."
                            )
                        raw = bytes(self._buf[:nl]).strip()
                        del self._buf[: nl + 1]
                        if raw:
                            return raw
                        continue
                    searched = len(self._buf)
                    if searched > _MAX_RPC_RESPONSE_BYTES:
                        self._abort_win_handle_nonblocking()
                        self._buf.clear()
                        raise TransportError(
                            f"RPC response frame exceeded {_MAX_RPC_RESPONSE_BYTES} bytes on {self._endpoint}."
                        )
                    rem = deadline - time.monotonic()
                    if rem <= 0:
                        self._abort_win_handle_nonblocking()
                        raise TransportError(
                            f"Timed out after {t:.1f}s waiting for a response from {self._endpoint}."
                        )
                    fh_cur = self._win_handle
                    osfh = self._win_osfhandle
                    if fh_cur is None or osfh is None:
                        raise TransportError(f"Named pipe closed ({self._endpoint}).")
                    avail.value = 0
                    ok_peek = peek_fn(
                        ctypes.c_void_p(osfh),
                        None,
                        0,
                        None,
                        ctypes.byref(avail),
                        None,
                    )
                    if not ok_peek:
                        self.close()
                        raise TransportError(f"Named pipe closed ({self._endpoint}).")
                    if avail.value == 0:
                        time.sleep(min(sleep_step, max(0.0, deadline - time.monotonic())))
                        sleep_step = min(0.01, sleep_step * 1.5)
                        continue
                    sleep_step = 0.001
                    to_read = min(65536, int(avail.value))
                    chunk = self._run_win_op(lambda fh=fh_cur, n=to_read: fh.read(n), "read", rem)
                    if not chunk:
                        raise TransportError(f"Named pipe closed ({self._endpoint}).")
                    self._buf.extend(chunk)
            elif self._unix_sock is not None:
                while True:
                    nl = self._buf.find(b"\n", searched)
                    if nl >= 0:
                        searched = 0
                        if nl > _MAX_RPC_RESPONSE_BYTES:
                            self.close()
                            self._buf.clear()
                            raise TransportError(
                                f"RPC response frame exceeded {_MAX_RPC_RESPONSE_BYTES} bytes on {self._endpoint}."
                            )
                        raw = bytes(self._buf[:nl]).strip()
                        del self._buf[: nl + 1]
                        if raw:
                            return raw
                        continue
                    searched = len(self._buf)
                    if searched > _MAX_RPC_RESPONSE_BYTES:
                        self.close()
                        self._buf.clear()
                        raise TransportError(
                            f"RPC response frame exceeded {_MAX_RPC_RESPONSE_BYTES} bytes on {self._endpoint}."
                        )
                    rem = deadline - time.monotonic()
                    if rem <= 0:
                        self.close()
                        raise TransportError(
                            f"Timed out after {t:.1f}s waiting for a response from {self._endpoint}."
                        )
                    self._unix_sock.settimeout(max(0.01, rem))
                    chunk = self._unix_sock.recv(65536)
                    if not chunk:
                        raise TransportError(f"Unix socket closed ({self._endpoint}).")
                    self._buf.extend(chunk)
            raise TransportError("Transport is closed.")
        except TransportError:
            raise
        except OSError as exc:
            self.close()
            raise TransportError(f"Pipe I/O error on {self._endpoint}: {exc}") from exc

    def close(self) -> None:
        self._win_osfhandle = None
        if self._win_handle is not None:
            try:
                self._win_handle.close()
            except Exception:
                pass
            self._win_handle = None
        if self._unix_sock is not None:
            try:
                self._unix_sock.close()
            except Exception:
                pass
            self._unix_sock = None


def _parse_and_connect_transport(
    endpoint: str, timeout: float = 30.0, token: Optional[str] = None
) -> Union[_TcpTransport, _LocalPipeTransport]:
    ep = str(endpoint).strip()
    if not ep:
        raise TransportError("Empty ToriGraph RPC endpoint.")
    query_token: Optional[str] = None
    if "?" in ep:
        from urllib.parse import parse_qs

        ep_base, query_str = ep.split("?", 1)
        ep = ep_base.rstrip("/")
        qmap = parse_qs(query_str, keep_blank_values=False)
        tok_vals = qmap.get("token")
        if tok_vals and tok_vals[0].strip():
            query_token = tok_vals[0].strip()

    if ep.startswith("tcp://"):
        host_port = ep[len("tcp://") :]
        host, sep, port_s = host_port.rpartition(":")
        if not sep:
            raise TransportError(f"Invalid TCP endpoint '{endpoint}'.")
        port = _parse_tcp_port(port_s, endpoint)
        return _TcpTransport(
            host or "127.0.0.1",
            port,
            timeout=timeout,
            token=token,
            _query_token=query_token,
        )
    if ep.startswith("pipe://"):
        return _LocalPipeTransport(ep[len("pipe://") :], timeout=timeout)
    if ep.startswith("\\\\.\\pipe\\"):
        return _LocalPipeTransport(ep, timeout=timeout)
    if _is_ascii_digits(ep):
        port = _parse_tcp_port(ep, endpoint)
        return _TcpTransport(
            "127.0.0.1", port, timeout=timeout, token=token, _query_token=query_token
        )
    if ":" in ep:
        host, _, port_s = ep.rpartition(":")
        if _is_ascii_digits(port_s):
            port = _parse_tcp_port(port_s, endpoint)
            return _TcpTransport(
                host or "127.0.0.1",
                port,
                timeout=timeout,
                token=token,
                _query_token=query_token,
            )
    return _LocalPipeTransport(ep, timeout=timeout)


class _NamespaceProxy:
    """Dynamic dotted namespace forwarding e.g. `app.analysis.fit_nonlinear(...)`."""

    def __init__(self, session: "Session", prefix: str) -> None:
        self._session = session
        self._prefix = prefix

    def __getattr__(self, method_suffix: str) -> Any:
        if not method_suffix or method_suffix.startswith("_"):
            raise AttributeError(f"{type(self).__name__} has no attribute {method_suffix!r}")
        rpc_method = f"{self._prefix}.{method_suffix}"

        def _invoke(
            _params: Optional[Dict[str, Any]] = None, /, **kwargs: Any
        ) -> Dict[str, Any]:
            return self._session.call(rpc_method, _params, **kwargs)

        return _invoke


class _TableDomain(_NamespaceProxy):
    """Callable `app.table(name) -> TableProxy` AND dotted `app.table.create(...)`."""

    def __init__(self, session: "Session") -> None:
        super().__init__(session, "table")

    def __call__(self, name: str) -> "TableProxy":
        return TableProxy(self._session, name)


class _MatrixDomain(_NamespaceProxy):
    """Callable `app.matrix(name) -> MatrixProxy` AND dotted `app.matrix.create(...)`."""

    def __init__(self, session: "Session") -> None:
        super().__init__(session, "matrix")

    def __call__(self, name: str) -> "MatrixProxy":
        return MatrixProxy(self._session, name)


class _WorkbookDomain(_NamespaceProxy):
    """Callable `app.workbook(name) -> WorkbookProxy` AND dotted `app.workbook.create(...)`."""

    def __init__(self, session: "Session") -> None:
        super().__init__(session, "workbook")

    def __call__(self, name: str) -> "WorkbookProxy":
        return WorkbookProxy(self._session, name)


class _GraphDomain(_NamespaceProxy):
    """Callable `app.graph(name) -> GraphProxy` AND dotted `app.graph.export(...)`."""

    def __init__(self, session: "Session") -> None:
        super().__init__(session, "graph")

    def __call__(self, name: str) -> "GraphProxy":
        return GraphProxy(self._session, name)


class TableProxy:
    """High-level proxy for a ToriGraph Worksheet (`Table` window)."""

    def __init__(self, session: "Session", name: str) -> None:
        self.session = session
        self.name = _keep_token_str(name)
        if getattr(session, "_active_batch", None) is not None and self.name.startswith("$steps["):
            session._active_batch._register_proxy(self, self.name)  # type: ignore[union-attr]

    def __repr__(self) -> str:
        return f"TableProxy(name={self.name!r})"

    def info(self) -> Dict[str, Any]:
        return self.session.call("table.get_info", table=self.name)

    get_info = _deprecated_alias("info", "get_info")

    def resize(self, rows: Optional[int] = None, cols: Optional[int] = None) -> Dict[str, Any]:
        return self.session.call("table.resize", table=self.name, rows=rows, cols=cols)

    def add_column(
        self,
        name: Optional[str] = None,
        plot_designation: str = "Y",
        mode: Optional[str] = None,
        data: Optional[Iterable[Any]] = None,
        **meta_kwargs: Any,
    ) -> Dict[str, Any]:
        coerced_data: Optional[List[Any]] = None
        if data is not None:
            s_attrs = _extract_series_attrs(data)
            if name is None and "name" in s_attrs:
                name = s_attrs["name"]
            for mkey in ("units", "long_name", "comment"):
                if mkey in s_attrs and meta_kwargs.get(mkey) is None:
                    meta_kwargs[mkey] = s_attrs[mkey]
            coerced_data = _coerce_1d_sequence(data)
        res = self.session.call(
            "table.add_column",
            table=self.name,
            name=name,
            plot_designation=plot_designation,
            mode=mode,
            data=coerced_data,
            **meta_kwargs,
        )
        _emit_warnings(res)
        return res

    def remove_column(self, col: Union[int, str]) -> Dict[str, Any]:
        return self.session.call("table.remove_column", table=self.name, col=col)

    def set_column(
        self,
        col: Union[int, str],
        values: Optional[Iterable[Any]] = None,
        mode: Optional[str] = None,
        *,
        data: Optional[Iterable[Any]] = None,
        **meta_kwargs: Any,
    ) -> Dict[str, Any]:
        seq = data if data is not None else values
        if seq is None:
            raise ValueError("Provide column 'values' (or 'data') iterable.")
        s_attrs = _extract_series_attrs(seq)
        for mkey in ("units", "long_name", "comment"):
            if mkey in s_attrs and meta_kwargs.get(mkey) is None:
                meta_kwargs[mkey] = s_attrs[mkey]
        res = self.session.call(
            "table.set_column_data",
            table=self.name,
            col=col,
            data=_coerce_1d_sequence(seq),
            mode=mode,
            **meta_kwargs,
        )
        _emit_warnings(res)
        return res

    set_column_data = _deprecated_alias("set_column", "set_column_data")
    set_col = _deprecated_alias("set_column", "set_col")

    def get_column(
        self,
        col: Union[int, str],
        *,
        compact: bool = False,
        include_masked: bool = True,
        start_row: Optional[int] = None,
        end_row: Optional[int] = None,
    ) -> List[Any]:
        """Values of a column; an empty cell is ``None``.

        With ``include_masked=False`` a masked cell is ``None`` as well, so that the rows stay
        aligned with those of the other columns.
        """
        eff_inc_mask: Optional[bool] = (
            False if not include_masked else (None if compact else True)
        )
        res = self.session.call(
            "table.get_column_data",
            table=self.name,
            col=col,
            compact=(True if compact else None),
            include_masked=eff_inc_mask,
            start_row=start_row,
            end_row=end_row,
        )
        return list(res.get("data", res.get("values", [])))

    get_column_data = _deprecated_alias("get_column", "get_column_data")
    get_col = _deprecated_alias("get_column", "get_col")

    def set_data_dict(
        self,
        data: Any,
        meta: Optional[Mapping[str, Mapping[str, Any]]] = None,
        units: Optional[Mapping[str, str]] = None,
        long_names: Optional[Mapping[str, str]] = None,
        comments: Optional[Mapping[str, str]] = None,
        designations: Optional[Union[Sequence[str], Mapping[str, str]]] = None,
        column_order: Optional[Sequence[str]] = None,
        *,
        columns: Optional[Sequence[str]] = None,
        include_index: Optional[bool] = None,
    ) -> Dict[str, Any]:
        """Write ``{column_name: values}`` into this worksheet.

        A key that names an existing column overwrites that column; the other keys are added as
        new columns at the end. When no key names an existing column (e.g. a new table with the
        default column names), the columns are written from the left and renamed to the keys.

        Rows written into a column with a formula lose the formula, so a recalculation keeps
        the values.
        """
        req_order = column_order if column_order is not None else columns
        (
            payload_data,
            ordered,
            inf_units,
            inf_long_names,
            inf_comments,
            inf_designations,
        ) = _coerce_tabular_input(data, col_names=req_order, include_index=include_index)

        merged_units = {**inf_units, **(dict(units) if units is not None else {})} or None
        merged_long_names = {**inf_long_names, **(dict(long_names) if long_names is not None else {})} or None
        merged_comments = {**inf_comments, **(dict(comments) if comments is not None else {})} or None
        explicit_desig = _coerce_designations_mapping(designations, ordered)
        merged_designations = {**inf_designations, **explicit_desig} or None

        res = self.session.call(
            "table.set_data_dict",
            table=self.name,
            data=payload_data,
            column_order=ordered,
            meta=meta,
            units=merged_units,
            long_names=merged_long_names,
            comments=merged_comments,
            designations=merged_designations,
        )
        _emit_warnings(res)
        return res

    def get_data_dict(
        self, columns: Optional[Sequence[Union[int, str]]] = None
    ) -> Dict[str, List[Any]]:
        """Return `{column_name: [values, ...]}` preserving column order (symmetric with `set_data_dict`)."""
        cols_info = self.info().get("columns", [])
        if columns is None:
            return {
                str(c["name"]): self.get_column(int(c["index"]))
                for c in cols_info
                if "name" in c and "index" in c
            }
        by_idx = {int(c["index"]): str(c["name"]) for c in cols_info if "index" in c and "name" in c}
        out: Dict[str, List[Any]] = {}
        for col_spec in columns:
            if isinstance(col_spec, int) and not isinstance(col_spec, bool):
                col_name = by_idx.get(col_spec) or str(self.get_meta(col_spec).get("name", col_spec))
                out[col_name] = self.get_column(col_spec)
            else:
                col_name = str(col_spec)
                out[col_name] = self.get_column(col_name)
        return out

    to_dict = _deprecated_alias("get_data_dict", "to_dict")

    def to_dataframe(
        self,
        backend: str = "auto",
        *,
        columns: Optional[Sequence[Union[int, str]]] = None,
    ) -> Any:
        """Export worksheet columns to a ``pandas.DataFrame``, ``polars.DataFrame``, ``np.ndarray``, or ``dict``.

        When returning a ``pandas.DataFrame``, ``df.attrs['units']`` and ``df.attrs['long_names']``
        are populated so round-tripping back via ``create_table(df)`` / ``set_data_dict(df)`` is lossless.
        """
        b = str(backend).strip().lower()
        col_dict = self.get_data_dict(columns=columns)
        if b == "dict":
            return col_dict
        if b == "numpy":
            return self.to_numpy(columns=columns)

        info = self.info()
        cols_meta = info.get("columns", [])
        units_map = {
            str(c["name"]): str(c["units"])
            for c in cols_meta
            if "name" in c and c.get("units")
            and (columns is None or str(c["name"]) in col_dict)
        }
        long_names_map = {
            str(c["name"]): str(c["long_name"])
            for c in cols_meta
            if "name" in c and c.get("long_name")
            and (columns is None or str(c["name"]) in col_dict)
        }

        if b in ("auto", "pandas", "pd"):
            try:
                import pandas as pd  # type: ignore[import-not-found]

                df = pd.DataFrame(col_dict)
                df.attrs["units"] = units_map
                df.attrs["long_names"] = long_names_map
                df.attrs["table_name"] = self.name
                return df
            except ImportError:
                if b in ("pandas", "pd"):
                    raise

        if b in ("auto", "polars", "pl"):
            try:
                import polars as pl  # type: ignore[import-not-found]

                return pl.DataFrame(col_dict)
            except ImportError:
                if b in ("polars", "pl"):
                    raise

        raise ImportError(
            f"Requested DataFrame backend {backend!r} is not installed. "
            "Install 'pandas' or 'polars', or call tbl.get_data_dict()."
        )

    def to_numpy(
        self,
        columns: Optional[Sequence[Union[int, str]]] = None,
        *,
        dtype: Any = float,
    ) -> Any:
        """Export numeric worksheet columns as a 2D ``numpy.ndarray`` (converting invalid cells to ``np.nan``)."""
        import numpy as np  # type: ignore[import-not-found]

        col_dict = self.get_data_dict(columns=columns)
        if not col_dict:
            return np.empty((0, 0), dtype=dtype)
        arr_cols = [
            [(np.nan if v is None else v) for v in col_vals]
            for col_vals in col_dict.values()
        ]
        return np.column_stack(arr_cols).astype(dtype, copy=False)

    def set_cell(self, row: int, col: Union[int, str], value: Any) -> Dict[str, Any]:
        return self.session.call(
            "table.set_cell", table=self.name, row=int(row), col=col, value=_coerce_scalar(value)
        )

    def get_cell(self, row: int, col: Union[int, str]) -> Any:
        res = self.session.call("table.get_cell", table=self.name, row=int(row), col=col)
        return res.get("value")

    def set_meta(
        self,
        col: Union[int, str],
        *,
        name: Optional[str] = None,
        long_name: Optional[str] = None,
        units: Optional[str] = None,
        comment: Optional[str] = None,
        plot_designation: Optional[str] = None,
        mode: Optional[str] = None,
        numeric_format: Optional[str] = None,
        precision: Optional[int] = None,
    ) -> Dict[str, Any]:
        res = self.session.call(
            "table.set_column_meta",
            table=self.name,
            col=col,
            name=name,
            long_name=long_name,
            units=units,
            comment=comment,
            plot_designation=plot_designation,
            mode=mode,
            numeric_format=numeric_format,
            precision=precision,
        )
        _emit_warnings(res)
        return res

    set_column_meta = _deprecated_alias("set_meta", "set_column_meta")

    def get_meta(self, col: Union[int, str]) -> Dict[str, Any]:
        return self.session.call("table.get_column_meta", table=self.name, col=col)

    get_column_meta = _deprecated_alias("get_meta", "get_column_meta")

    def set_formula(
        self, col: Union[int, str], formula: str, recalculate: bool = True
    ) -> Dict[str, Any]:
        return self.session.call(
            "table.set_formula",
            table=self.name,
            col=col,
            formula=formula,
            recalculate=recalculate,
        )

    def recalculate(self, col: Optional[Union[int, str]] = None) -> Dict[str, Any]:
        return self.session.call("table.recalculate", table=self.name, col=col)

    def mask_rows(
        self,
        rows: Optional[Union[int, Sequence[int]]] = None,
        col: Optional[Union[int, str]] = None,
        *,
        start_row: Optional[int] = None,
        end_row: Optional[int] = None,
    ) -> Dict[str, Any]:
        row_list = (
            None
            if rows is None
            else ([int(rows)] if isinstance(rows, int) else [int(r) for r in rows])
        )
        return self.session.call(
            "table.mask_rows",
            table=self.name,
            rows=row_list,
            col=col,
            start_row=start_row,
            end_row=end_row,
        )

    def unmask_rows(
        self,
        rows: Optional[Union[int, Sequence[int]]] = None,
        col: Optional[Union[int, str]] = None,
    ) -> Dict[str, Any]:
        row_list = (
            None
            if rows is None
            else ([int(rows)] if isinstance(rows, int) else [int(r) for r in rows])
        )
        return self.session.call("table.unmask_rows", table=self.name, rows=row_list, col=col)

    def clear_masks(self, col: Optional[Union[int, str]] = None) -> Dict[str, Any]:
        return self.session.call("table.clear_masks", table=self.name, col=col)

    def get_masked_rows(self, col: Optional[Union[int, str]] = None) -> List[int]:
        res = self.session.call("table.get_masked_rows", table=self.name, col=col)
        return [int(r) for r in res.get("rows", res.get("masked_rows", []))]

    def sort(
        self,
        by_col: Optional[Union[int, str]] = None,
        ascending: bool = True,
        separately: bool = False,
        *,
        by: Optional[Union[int, str]] = None,
        only_column: Optional[bool] = None,
    ) -> Dict[str, Any]:
        target_col = by if by is not None else (by_col if by_col is not None else 0)
        single_col = separately if only_column is None else only_column
        return self.session.call(
            "table.sort",
            table=self.name,
            by=target_col,
            ascending=ascending,
            only_column=single_col,
        )

    def stats(
        self, col: Optional[Union[int, str]] = None, ignore_masked: bool = True
    ) -> Dict[str, Any]:
        return self.session.call(
            "table.column_stats", table=self.name, col=col, ignore_masked=ignore_masked
        )

    column_stats = _deprecated_alias("stats", "column_stats")

    def row_stats(
        self,
        rows: Optional[Sequence[int]] = None,
        *,
        start_row: Optional[int] = None,
        end_row: Optional[int] = None,
    ) -> Dict[str, Any]:
        return self.session.call(
            "table.row_stats",
            table=self.name,
            rows=([int(r) for r in rows] if rows is not None else None),
            start_row=start_row,
            end_row=end_row,
        )

    def export_csv(
        self,
        path: Union[str, os.PathLike[str]],
        separator: str = ",",
        with_labels: bool = True,
        with_comments: bool = False,
        *,
        header: Optional[bool] = None,
    ) -> Dict[str, Any]:
        use_header = with_labels if header is None else header
        return self.session.call(
            "table.export_csv",
            table=self.name,
            path=_abs_path(path),
            separator=separator,
            header=use_header,
            with_labels=use_header,
            with_comments=with_comments,
        )

    def to_matrix(self, name: Optional[str] = None) -> "MatrixProxy":
        res = self.session.call("table.to_matrix", table=self.name, name=name)
        return MatrixProxy(self.session, res["name"])

    def paste_tsv(
        self,
        text: Optional[str] = None,
        *,
        header: Optional[bool] = None,
        separator: Optional[str] = None,
        encoding: str = "auto",
        units_row: Optional[Union[int, bool, str]] = None,
        numeric: bool = True,
        start_row: int = 0,
        start_col: int = 0,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        res = self.session.call(
            "table.paste_tsv",
            table=self.name,
            text=text,
            header=header,
            separator=separator,
            encoding=encoding,
            units_row=units_row,
            numeric=numeric,
            start_row=int(start_row),
            start_col=int(start_col),
            **kwargs,
        )
        _emit_warnings(res)
        return res

    def undo(self) -> Dict[str, Any]:
        return self.session.call("app.undo", table=self.name)

    def redo(self) -> Dict[str, Any]:
        return self.session.call("app.redo", table=self.name)


class WorkbookProxy:
    """A workbook: several worksheets (tables) shown as sheet tabs of one window.

    Every sheet is an ordinary worksheet; ``sheets()`` returns them as TableProxy objects
    and graphs / formulas keep referring to the table names.
    """

    def __init__(self, session: "Session", name: str) -> None:
        self.session = session
        self.name = _keep_token_str(name)
        if getattr(session, "_active_batch", None) is not None and self.name.startswith("$steps["):
            session._active_batch._register_proxy(self, self.name)  # type: ignore[union-attr]

    def __repr__(self) -> str:
        return f"WorkbookProxy(name={self.name!r})"

    def info(self) -> Dict[str, Any]:
        for wb in self.session.list_workbooks():
            if wb.get("name") == self.name:
                return wb
        raise ToriGraphError(f"Workbook {self.name!r} not found")

    def sheets(self) -> List["TableProxy"]:
        return [TableProxy(self.session, str(s["table"])) for s in self.info().get("sheets", [])]

    def add_sheet(
        self, name: Optional[str] = None, *, index: int = -1, activate: bool = True
    ) -> "TableProxy":
        res = self.session.call(
            "workbook.add_sheet", book=self.name, name=(name or ""), index=int(index),
            activate=bool(activate),
        )
        return TableProxy(self.session, _keep_token_str(res["table"]))

    def attach(self, table: Union[str, "TableProxy"], *, index: int = -1) -> Dict[str, Any]:
        return self.session.call(
            "workbook.attach_sheet", book=self.name, table=_name_of(table), index=int(index)
        )

    def set_current(self, table: Union[str, "TableProxy"]) -> Dict[str, Any]:
        return self.session.call("workbook.set_current", table=_name_of(table))

    def move_sheet(self, table: Union[str, "TableProxy"], index: int) -> Dict[str, Any]:
        return self.session.call("workbook.move_sheet", table=_name_of(table), index=int(index))

    def rename_sheet(self, table: Union[str, "TableProxy"], name: str) -> "TableProxy":
        res = self.session.call("workbook.rename_sheet", table=_name_of(table), name=str(name))
        return TableProxy(self.session, _keep_token_str(res["table"]))

    def rename(self, new_name: str) -> "WorkbookProxy":
        res = self.session.call("workbook.rename", book=self.name, new_name=str(new_name))
        self.name = _keep_token_str(res.get("name", new_name))
        if getattr(self.session, "_active_batch", None) is not None and self.name.startswith("$steps["):
            self.session._active_batch._register_proxy(self, self.name)  # type: ignore[union-attr]
        return self

    def ungroup(self) -> Dict[str, Any]:
        return self.session.call("workbook.ungroup", book=self.name)


class MatrixProxy:
    """High-level proxy for a ToriGraph 2D Matrix window."""

    def __init__(self, session: "Session", name: str) -> None:
        self.session = session
        self.name = _keep_token_str(name)
        if getattr(session, "_active_batch", None) is not None and self.name.startswith("$steps["):
            session._active_batch._register_proxy(self, self.name)  # type: ignore[union-attr]

    def __repr__(self) -> str:
        return f"MatrixProxy(name={self.name!r})"

    def info(self) -> Dict[str, Any]:
        return self.session.call("matrix.get_info", matrix=self.name)

    get_info = _deprecated_alias("info", "get_info")

    def set_coordinates(
        self, x_min: float, x_max: float, y_min: float, y_max: float
    ) -> Dict[str, Any]:
        return self.session.call(
            "matrix.set_coordinates",
            matrix=self.name,
            x_min=x_min,
            x_max=x_max,
            y_min=y_min,
            y_max=y_max,
        )

    def set_data(self, data: Any = None, *, rows_2d: Any = None) -> Dict[str, Any]:
        src = rows_2d if rows_2d is not None else data
        if src is None:
            raise ValueError("Provide 2D matrix 'data' (or 'rows_2d').")
        coerced = _coerce_2d_matrix(src)
        return self.session.call("matrix.set_data", matrix=self.name, data=coerced)

    def get_data(self) -> List[List[Optional[float]]]:
        res = self.session.call("matrix.get_data", matrix=self.name)
        return list(res.get("data", []))

    def to_numpy(self, *, dtype: Any = float) -> Any:
        """Return matrix cells as a 2D ``numpy.ndarray`` (converting ``None`` cells to ``np.nan``)."""
        import numpy as np  # type: ignore[import-not-found]

        grid = self.get_data()
        if not grid:
            return np.empty((0, 0), dtype=dtype)
        clean = [[(np.nan if v is None else v) for v in row] for row in grid]
        return np.asarray(clean, dtype=dtype)

    def set_formula(self, formula: str) -> Dict[str, Any]:
        return self.session.call("matrix.set_formula", matrix=self.name, formula=formula)

    def transpose(self) -> Dict[str, Any]:
        return self.session.call("matrix.transpose", matrix=self.name)

    def invert(self) -> Dict[str, Any]:
        return self.session.call("matrix.invert", matrix=self.name)

    def determinant(self) -> float:
        res = self.session.call("matrix.determinant", matrix=self.name)
        return float(res["determinant"])

    def flip(self, mode: str = "h", *, direction: Optional[str] = None) -> Dict[str, Any]:
        chosen = direction if direction is not None else mode
        return self.session.call("matrix.flip", matrix=self.name, mode=chosen)

    def fft2d(
        self,
        inverse: bool = False,
        shift: bool = True,
        *,
        shift_center: Optional[bool] = None,
    ) -> Dict[str, Any]:
        use_shift = shift if shift_center is None else shift_center
        return self.session.call(
            "matrix.fft2d",
            matrix=self.name,
            inverse=inverse,
            shift_center=use_shift,
        )

    def filter2d(
        self,
        method: str = "gaussian",
        sigma: float = 1.2,
        radius: int = 1,
        in_place: bool = True,
        plot_heatmap: bool = False,
    ) -> "MatrixProxy":
        res = self.session.call(
            "matrix.filter2d",
            matrix=self.name,
            method=method,
            sigma=sigma,
            radius=radius,
            in_place=in_place,
            plot_heatmap=plot_heatmap,
        )
        out_name = res.get("name", self.name)
        return self if out_name == self.name else MatrixProxy(self.session, out_name)

    def analyze_2d_peaks(
        self,
        prominence: Optional[float] = None,
        max_peaks: int = 10,
        graph: Optional[Union[str, "GraphProxy"]] = None,
        *,
        min_prominence: Optional[float] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        use_prom = (
            0.10
            if (prominence is None and min_prominence is None)
            else prominence
        )
        return self.session.call(
            "matrix.analyze_2d_peaks",
            matrix=self.name,
            prominence=use_prom,
            min_prominence=min_prominence,
            max_peaks=max_peaks,
            graph=_name_of(graph),
            **kwargs,
        )

    find_2d_peaks = _deprecated_alias("analyze_2d_peaks", "find_2d_peaks")

    def to_table(self, name: Optional[str] = None) -> TableProxy:
        res = self.session.call("matrix.to_table", matrix=self.name, name=name)
        return TableProxy(self.session, res["name"])

    def plot_heatmap(self, **kwargs: Any) -> "GraphProxy":
        return self.session.plot_matrix(self.name, style="colormap", **kwargs)

    def plot_contour(self, **kwargs: Any) -> "GraphProxy":
        return self.session.plot_matrix(self.name, style="contour", **kwargs)

    def plot_grayscale(self, **kwargs: Any) -> "GraphProxy":
        return self.session.plot_matrix(self.name, style="grayscale", **kwargs)

    def plot_3d(self, style: str = "surface", **kwargs: Any) -> "GraphProxy":
        return self.session.plot_3d_matrix(self.name, style=style, **kwargs)

    def undo(self) -> Dict[str, Any]:
        return self.session.call("app.undo", matrix=self.name)

    def redo(self) -> Dict[str, Any]:
        return self.session.call("app.redo", matrix=self.name)


class GraphProxy:
    """High-level proxy for a ToriGraph 2D MultiLayer or 3D Graph window."""

    def __init__(self, session: "Session", name: str) -> None:
        self.session = session
        self.name = _keep_token_str(name)
        if getattr(session, "_active_batch", None) is not None and self.name.startswith("$steps["):
            session._active_batch._register_proxy(self, self.name)  # type: ignore[union-attr]

    def __repr__(self) -> str:
        return f"GraphProxy(name={self.name!r})"

    def call(
        self,
        _method: Optional[str] = None,
        _params: Optional[Mapping[str, Any]] = None,
        /,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Invoke a JSON-RPC method defaulting ``graph=self.name`` when not already supplied."""
        has_graph = ("graph" in kwargs and kwargs["graph"] is not None) or (
            _params is not None and "graph" in _params and _params["graph"] is not None
        )
        if not has_graph:
            kwargs["graph"] = self.name
        return self.session.call(_method, _params, **kwargs)

    def info(self) -> Dict[str, Any]:
        return self.session.call("graph.get_info", graph=self.name)

    get_info = _deprecated_alias("info", "get_info")

    def inspect(
        self,
        *,
        include_ticks: bool = True,
        diagnose: bool = True,
    ) -> Dict[str, Any]:
        """Return full semantic + pixel-geometry snapshot and deterministic layout diagnostics."""
        return self.session.call(
            "graph.inspect",
            graph=self.name,
            include_ticks=bool(include_ticks),
            diagnose=bool(diagnose),
        )

    def diagnose_layout(self) -> List[Dict[str, Any]]:
        """Return deterministic layout warning dicts from `graph.inspect`."""
        res = self.inspect(include_ticks=True, diagnose=True)
        return list(res.get("warnings", []))

    def auto_layout(
        self,
        *,
        pad_fraction: float = 0.05,
        allow_outside_legend: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Deterministically resolve axis, clipping, panel, tick-collision, and legend/callout overlaps.

        An axis range you set is kept as long as it shows a part of the data; no room for
        the legend or a callout is added to it.
        """
        return self.session.call(
            "graph.auto_layout",
            graph=self.name,
            pad_fraction=float(pad_fraction),
            allow_outside_legend=bool(allow_outside_legend),
            **kwargs,
        )

    fix_layout = _deprecated_alias("auto_layout", "fix_layout")

    def set_title(
        self,
        title: str = "",
        *,
        font_size: Optional[float] = None,
        color: Optional[str] = None,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.set_title",
            graph=self.name,
            title=title,
            font_size=font_size,
            color=color,
            layer=layer,
            **kwargs,
        )

    def add_curve(
        self,
        table: Union[str, TableProxy, Any],
        y_col: Union[int, str],
        x_col: Optional[Union[int, str]] = None,
        style: str = "line_symbol",
        right_axis: bool = False,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self.session._ensure_table_ref(table)
        res = self.session.call(
            "plot.add_curve",
            graph=self.name,
            table=tbl_ref,
            x_col=x_col,
            y_col=y_col,
            style=style,
            right_axis=right_axis,
            layer=layer,
            **kwargs,
        )
        _emit_warnings(res)
        return res

    def remove_curve(
        self, curve: Union[int, str], layer: Optional[int] = None
    ) -> Dict[str, Any]:
        return self.session.call(
            "plot.remove_curve", graph=self.name, curve=curve, layer=layer
        )

    def add_error_bars(
        self,
        table_or_err_col: Optional[Union[str, int, TableProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        err_col: Optional[Union[int, str]] = None,
        direction: str = "y",
        *,
        table: Optional[Union[str, TableProxy]] = None,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        if err_col is not None:
            resolved_table = _name_of(table_or_err_col) if table_or_err_col is not None else _name_of(table)  # type: ignore[arg-type]
            resolved_curve = curve
            resolved_err: Union[int, str] = err_col
        else:
            if table_or_err_col is None or isinstance(table_or_err_col, TableProxy):
                raise ValueError("Specify 'err_col' column name or index.")
            resolved_err = table_or_err_col
            resolved_curve = curve
            resolved_table = _name_of(table)
        return self.session.call(
            "plot.add_error_bars",
            graph=self.name,
            table=resolved_table,
            curve=resolved_curve,
            err_col=resolved_err,
            direction=direction,
            layer=layer,
            **kwargs,
        )

    def add_layer(self, **kwargs: Any) -> Dict[str, Any]:
        return self.session.call("graph.add_layer", graph=self.name, **kwargs)

    def remove_layer(self, layer: int) -> Dict[str, Any]:
        return self.session.call("graph.remove_layer", graph=self.name, layer=int(layer))

    def add_linked_layer(
        self,
        link_x: bool = True,
        right_y: bool = False,
        *,
        link_y: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        resolved_link_y = right_y if link_y is None else link_y
        return self.session.call(
            "graph.add_linked_layer",
            graph=self.name,
            link_x=link_x,
            link_y=resolved_link_y,
            **kwargs,
        )

    def add_inset(
        self,
        x_min: Optional[float] = None,
        x_max: Optional[float] = None,
        y_min: Optional[float] = None,
        y_max: Optional[float] = None,
        *,
        show_connectors: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.add_inset_layer",
            graph=self.name,
            x_min=x_min,
            x_max=x_max,
            y_min=y_min,
            y_max=y_max,
            show_connectors=show_connectors,
            **kwargs,
        )

    add_inset_layer = _deprecated_alias("add_inset", "add_inset_layer")

    def arrange_layers(
        self,
        rows: Optional[int] = None,
        cols: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.arrange_layers",
            graph=self.name,
            rows=(rows if (rows is not None and rows > 0) else None),
            cols=(cols if (cols is not None and cols > 0) else None),
            **kwargs,
        )

    def set_page_size(
        self,
        width: float,
        height: float,
        unit: str = "mm",
        dpi: int = 300,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Set the page size.

        ``frame_width`` and ``frame_height`` also fix the size of the plot frame. They are
        always in mm (5 to 1000), whatever ``unit`` is. The frame is drawn smaller if the
        page has no room for the labels.
        """
        return self.session.call(
            "graph.set_page_size",
            graph=self.name,
            width=width,
            height=height,
            unit=unit,
            dpi=dpi,
            **kwargs,
        )

    def fit_page_to_layers(self, margin_px: Optional[int] = None) -> Dict[str, Any]:
        return self.session.call(
            "graph.fit_page_to_layers", graph=self.name, margin_px=margin_px
        )

    def fit_layers_to_page(self) -> Dict[str, Any]:
        return self.session.call("graph.fit_layers_to_page", graph=self.name)

    def apply_style_preset(self, preset: str) -> Dict[str, Any]:
        return self.session.call(
            "graph.apply_style_preset", graph=self.name, preset=preset
        )

    def isij_style(self) -> Dict[str, Any]:
        """Apply the ISIJ paper preset (``isij_85mm``: 85 mm single-column figure)."""
        return self.apply_style_preset("isij_85mm")

    def lab_slide_style(self) -> Dict[str, Any]:
        """Apply the lab slide preset (``lab_slide_83mm``): 83.3 mm wide, 12.9 pt text.

        This is the recommended preset for slides.  ``to_pptx()`` / ``export_graphs_to_pptx()``
        place a graph carrying it at 140 % so the text ends up as 18 pt on the slide.
        """
        return self.apply_style_preset("lab_slide_83mm")

    def slide_style(self) -> Dict[str, Any]:
        """Apply the legacy large-slide preset (``slide_28pt``: 185 mm wide, 28 pt text).

        Prefer :meth:`lab_slide_style` (83.3 mm / 12.9 pt, pasted at 140 % -> 18 pt) for the
        lab's slide template; use this one only when a full-width 28 pt figure is wanted.
        """
        return self.apply_style_preset("slide_28pt")

    def apply_frame_preset(
        self, preset: str = "box_inward", layer: Optional[int] = None
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.apply_frame_preset", graph=self.name, preset=preset, layer=layer
        )

    def apply_square_frame(self) -> Dict[str, Any]:
        return self.session.call("graph.apply_square_frame", graph=self.name)

    def set_frame_linewidth(
        self,
        axes_linewidth: Optional[int] = None,
        *,
        ticks_linewidth: Optional[int] = None,
        layer: Optional[int] = None,
    ) -> Dict[str, Any]:
        """Set the 4-edge graph frame (axis backbone) and/or tick line widths (px)."""
        return self.set_axis(
            axis="x",
            layer=layer,
            axes_linewidth=axes_linewidth,
            ticks_linewidth=ticks_linewidth,
        )

    def set_panel_labels(
        self,
        enabled: bool = True,
        placement: str = "outside_top_left",
        pattern: str = "(%a)",
        font_pt: int = 0,
        *,
        position: Optional[str] = None,
    ) -> Dict[str, Any]:
        eff_placement = position if (position is not None and str(position).strip()) else placement
        return self.session.call(
            "graph.set_panel_labels",
            graph=self.name,
            enabled=enabled,
            placement=eff_placement,
            pattern=pattern,
            font_pt=int(font_pt),
        )

    def sync_axis_color(
        self,
        axis: str = "right",
        curve: Optional[Union[int, str]] = None,
        layer: Optional[int] = None,
        *,
        reset: Optional[bool] = None,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.sync_axis_color",
            graph=self.name,
            axis=axis,
            curve=curve,
            reset=reset,
            layer=layer,
        )

    def step_zoom_history(
        self,
        delta: Union[int, str] = -1,
        layer: Optional[int] = None,
        *,
        direction: Optional[str] = None,
    ) -> Dict[str, Any]:
        if direction is not None:
            resolved_delta = 1 if str(direction).strip().lower() in ("forward", "next", "redo", "+1") else -1
            return self.session.call(
                "graph.step_zoom_history",
                graph=self.name,
                delta=resolved_delta,
                direction=direction,
                layer=layer,
            )
        if isinstance(delta, str):
            resolved_delta = 1 if delta.strip().lower() in ("forward", "next", "redo", "+1") else -1
            return self.session.call(
                "graph.step_zoom_history",
                graph=self.name,
                delta=resolved_delta,
                direction=delta,
                layer=layer,
            )
        return self.session.call(
            "graph.step_zoom_history", graph=self.name, delta=int(delta), layer=layer
        )

    def undo(self) -> Dict[str, Any]:
        return self.session.call("app.undo", graph=self.name)

    def redo(self) -> Dict[str, Any]:
        return self.session.call("app.redo", graph=self.name)

    def drop_columns(
        self,
        table: Union[str, TableProxy],
        columns: Sequence[Union[int, str]],
        x_column: Optional[Union[int, str]] = None,
        right_y: bool = False,
        replace: bool = False,
        layer: Optional[int] = None,
    ) -> Dict[str, Any]:
        col_list = (
            [columns]
            if isinstance(columns, (str, int))
            else [c for c in columns]
        )
        return self.session.call(
            "graph.drop_columns",
            table=_name_of(table),
            columns=col_list,
            x_column=(x_column if x_column is not None else ""),
            graph=self.name,
            layer=(int(layer) if layer is not None else None),
            right_y=bool(right_y),
            replace=bool(replace),
        )

    def set_aspect_ratio(
        self,
        enabled: Union[bool, float] = True,
        ratio: float = 1.0,
        *,
        keep: Optional[bool] = None,
    ) -> Dict[str, Any]:
        if isinstance(enabled, (int, float)) and not isinstance(enabled, bool):
            eff_ratio = float(enabled)
            use_keep = True if keep is None else bool(keep)
        else:
            eff_ratio = float(ratio)
            use_keep = bool(enabled) if keep is None else bool(keep)
        return self.session.call(
            "graph.set_aspect_ratio", graph=self.name, keep=use_keep, ratio=eff_ratio
        )

    def copy_format(self, layer: Optional[int] = None) -> Dict[str, Any]:
        """Copy this graph's format; ``layer=N`` copies that layer's format only.

        A one-layer format is pasted onto every layer of the target, or onto the layer given
        to :meth:`paste_format`.
        """
        return self.session.call("graph.copy_format", graph=self.name, layer=layer)

    def paste_format(
        self,
        layer: Optional[int] = None,
        scopes: Optional[Union[str, Sequence[str]]] = None,
    ) -> Dict[str, Any]:
        """Paste the copied format onto this graph; ``layer=N`` onto that layer only.

        ``scopes`` is one or more of ``"fonts"``, ``"colors"`` (curves and symbols), ``"frame"``
        (frame and ticks), ``"dimensions"`` (page size), ``"scales"`` (axis ranges), ``"breaks"``
        (axis breaks and reference lines) and ``"all"``. Without it, the first four are pasted.
        """
        return self.session.call(
            "graph.paste_format",
            graph=self.name,
            layer=layer,
            scopes=([scopes] if isinstance(scopes, str) else list(scopes) if scopes is not None else None),
        )

    def batch_clone(
        self, tables: Sequence[Union[str, TableProxy]], **kwargs: Any
    ) -> Dict[str, Any]:
        """Make the same graph from other tables.

        A curve is drawn from the column with the same name, long name or place in the new table,
        or from ``x_col`` and ``y_cols`` (one column for each Y column of this graph, in order).
        Curves and error bars without such a column, and fits and other results calculated from
        the data of this graph, are left out and named in a ``UserWarning``. A graph that shows
        only such results (stacked bars, Q-Q plot, FFT, ...) or a matrix is not cloned: make that
        plot from the other table itself.
        """
        t_names = [_name_of(t) for t in tables if t is not None]
        res = self.session.call(
            "graph.batch_clone", graph=self.name, tables=t_names, **kwargs
        )
        _emit_warnings(res)
        return res

    def set_axis(
        self,
        axis: str = "x",
        *,
        layer: Optional[int] = None,
        min: Optional[float] = None,
        max: Optional[float] = None,
        lim: Optional[Sequence[float]] = None,
        step: Optional[float] = None,
        scale: Optional[str] = None,
        title: Optional[str] = None,
        categories: Optional[Sequence[str]] = None,
        font_family: Optional[str] = None,
        font_size: Optional[float] = None,
        title_font_size: Optional[float] = None,
        numbers_font_size: Optional[float] = None,
        tick_font_size: Optional[float] = None,
        ticks_inward: Optional[bool] = None,
        show_backbone: Optional[bool] = None,
        show_labels: Optional[bool] = None,
        show_ticks: Optional[bool] = None,
        unit_format: Optional[str] = None,
        tick_format: Optional[Union[str, int]] = None,
        precision: Optional[int] = None,
        label_rotation: Optional[float] = None,
        divide_by: Optional[float] = None,
        prefix: Optional[str] = None,
        suffix: Optional[str] = None,
        inverted: Optional[bool] = None,
        enabled: Optional[bool] = None,
        axes_linewidth: Optional[int] = None,
        ticks_linewidth: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.set_axis",
            graph=self.name,
            layer=layer,
            axis=axis,
            min=min,
            max=max,
            lim=(list(lim) if lim is not None else None),
            step=step,
            scale=scale,
            title=title,
            categories=([str(c) for c in _coerce_1d_sequence(categories)] if categories is not None else None),
            font_family=font_family,
            font_size=font_size,
            title_font_size=title_font_size,
            numbers_font_size=numbers_font_size,
            tick_font_size=tick_font_size,
            ticks_inward=ticks_inward,
            show_backbone=show_backbone,
            show_labels=show_labels,
            show_ticks=show_ticks,
            unit_format=unit_format,
            tick_format=tick_format,
            precision=precision,
            label_rotation=label_rotation,
            divide_by=divide_by,
            prefix=prefix,
            suffix=suffix,
            inverted=inverted,
            enabled=enabled,
            axes_linewidth=axes_linewidth,
            ticks_linewidth=ticks_linewidth,
            **kwargs,
        )

    def set_category_labels(
        self,
        axis_or_labels: Optional[Union[str, Sequence[Any]]] = None,
        labels_arg: Optional[Sequence[Any]] = None,
        *,
        axis: Optional[str] = None,
        labels: Optional[Sequence[Any]] = None,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Assign explicit text category labels on an axis (`('x', labels)` or `(labels, axis='x')`)."""
        resolved_axis = "x"
        resolved_labels: Optional[Sequence[Any]] = labels

        if isinstance(axis_or_labels, str):
            resolved_axis = axis_or_labels
            if labels_arg is not None:
                resolved_labels = labels_arg
        elif axis_or_labels is not None:
            resolved_labels = axis_or_labels
            if isinstance(labels_arg, str):
                resolved_axis = labels_arg

        if axis is not None:
            resolved_axis = axis
        if resolved_labels is None:
            raise ValueError("Provide category 'labels' sequence.")

        str_labels = ["" if v is None else str(v) for v in _coerce_1d_sequence(resolved_labels)]
        return self.session.call(
            "graph.set_category_labels",
            graph=self.name,
            axis=resolved_axis,
            labels=str_labels,
            layer=layer,
            **kwargs,
        )

    def set_axis_break(
        self,
        axis: str = "x",
        *,
        enabled: bool = True,
        start: Optional[float] = None,
        end: Optional[float] = None,
        position_pct: float = 0.5,
        log_before: Optional[bool] = None,
        log_after: Optional[bool] = None,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.set_axis_break",
            graph=self.name,
            layer=layer,
            axis=axis,
            enabled=enabled,
            start=start,
            end=end,
            position_pct=position_pct,
            log_before=log_before,
            log_after=log_after,
            **kwargs,
        )

    def add_reference_line(
        self,
        value: float = 0.0,
        orientation: str = "horizontal",
        label: str = "",
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.add_reference_line",
            graph=self.name,
            value=value,
            orientation=orientation,
            label=label,
            **kwargs,
        )

    def add_shaded_band(
        self,
        x: Optional[Sequence[float]] = None,
        y_low: Optional[Sequence[float]] = None,
        y_high: Optional[Sequence[float]] = None,
        *,
        label: Optional[str] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.add_shaded_band",
            graph=self.name,
            x=(_coerce_1d_sequence(x) if x is not None else None),
            y_low=(_coerce_1d_sequence(y_low) if y_low is not None else None),
            y_high=(_coerce_1d_sequence(y_high) if y_high is not None else None),
            label=label,
            **kwargs,
        )

    def add_error_band(
        self,
        curve: Union[int, str],
        err: Union[int, str],
        *,
        err_minus: Optional[Union[int, str]] = None,
        table: Optional[str] = None,
        alpha: Optional[float] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Shade Y - err ... Y + err of a data curve (asymmetric with ``err_minus``)."""
        return self.session.call(
            "graph.add_error_band",
            graph=self.name,
            curve=curve,
            err=err,
            err_minus=err_minus,
            table=table,
            alpha=alpha,
            **kwargs,
        )

    def rebuild_density2d(self, **kwargs: Any) -> Dict[str, Any]:
        """Re-count a 2D density graph from its recorded source columns and bin settings."""
        return self.session.call("graph.rebuild_density2d", graph=self.name, **kwargs)

    def remove_reference_line(
        self, index: int = 0, *, layer: Optional[int] = None
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.remove_reference_line",
            graph=self.name,
            index=int(index),
            layer=layer,
        )

    def clear_reference_lines(
        self, *, include_bands: bool = False, layer: Optional[int] = None
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.clear_reference_lines",
            graph=self.name,
            include_bands=bool(include_bands),
            layer=layer,
        )

    def set_grid(self, **kwargs: Any) -> Dict[str, Any]:
        return self.session.call("graph.set_grid", graph=self.name, **kwargs)

    def set_curve_style(
        self,
        curve_index: Optional[Union[int, str]] = 0,
        *,
        curve: Optional[Union[int, str]] = None,
        color: Optional[str] = None,
        line_width: Optional[float] = None,
        linewidth: Optional[float] = None,
        lw: Optional[float] = None,
        line_style: Optional[str] = None,
        linestyle: Optional[str] = None,
        ls: Optional[str] = None,
        alpha: Optional[float] = None,
        symbol_type: Optional[str] = None,
        symbol_style: Optional[str] = None,
        marker: Optional[str] = None,
        symbol_size: Optional[int] = None,
        markersize: Optional[int] = None,
        ms: Optional[int] = None,
        symbol_skip: Optional[int] = None,
        symbol_hollow: Optional[bool] = None,
        symbol_fill: Optional[bool] = None,
        visible: Optional[bool] = None,
        y_axis: Optional[str] = None,
        fill_area: Optional[bool] = None,
        bar_gap: Optional[int] = None,
        bar_offset: Optional[int] = None,
        label: Optional[str] = None,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        resolved_idx: Optional[int] = None
        resolved_curve: Optional[Union[int, str]] = curve
        if isinstance(curve_index, str):
            resolved_curve = curve_index
        elif curve is None and curve_index is not None:
            resolved_idx = int(curve_index)
        eff_sym = symbol_type if symbol_type is not None else symbol_style
        return self.session.call(
            "graph.set_curve_style",
            graph=self.name,
            layer=layer,
            curve_index=resolved_idx,
            curve=resolved_curve,
            color=color,
            line_width=line_width,
            linewidth=linewidth,
            lw=lw,
            line_style=line_style,
            linestyle=linestyle,
            ls=ls,
            alpha=alpha,
            symbol_type=eff_sym,
            marker=marker,
            symbol_size=symbol_size,
            markersize=markersize,
            ms=ms,
            symbol_skip=symbol_skip,
            symbol_hollow=symbol_hollow,
            symbol_fill=symbol_fill,
            visible=visible,
            y_axis=y_axis,
            fill_area=fill_area,
            bar_gap=bar_gap,
            bar_offset=bar_offset,
            label=label,
            **kwargs,
        )

    def set_curve_visible(
        self,
        curve: Union[int, str] = 0,
        visible: bool = True,
        layer: Optional[int] = None,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.set_curve_visible",
            graph=self.name,
            layer=layer,
            curve=curve,
            visible=bool(visible),
        )

    def move_curve(
        self,
        from_index_or_curve: Optional[Union[int, str]] = None,
        to_index_or_direction: Union[int, str] = "up",
        layer: Optional[int] = None,
        *,
        curve: Optional[Union[int, str]] = None,
        direction: Optional[str] = None,
        from_index: Optional[int] = None,
        to_index: Optional[int] = None,
    ) -> Dict[str, Any]:
        target = (
            curve
            if curve is not None
            else (from_index if from_index is not None else from_index_or_curve)
        )
        if target is None:
            raise ValueError("Provide 'curve' (or 'from_index') to move.")
        is_target_idx = isinstance(target, int) and not isinstance(target, bool)
        if to_index is not None or (
            direction is None
            and isinstance(to_index_or_direction, int)
            and not isinstance(to_index_or_direction, bool)
        ):
            dest_idx = int(to_index if to_index is not None else to_index_or_direction)
            if is_target_idx:
                return self.session.call(
                    "graph.move_curve",
                    graph=self.name,
                    layer=layer,
                    from_index=int(target),
                    to_index=dest_idx,
                )
            return self.session.call(
                "graph.move_curve",
                graph=self.name,
                layer=layer,
                curve=target,
                to_index=dest_idx,
            )
        eff_dir = direction if direction is not None else str(to_index_or_direction)
        return self.session.call(
            "graph.move_curve",
            graph=self.name,
            layer=layer,
            curve=target,
            direction=eff_dir,
        )

    def set_stack_offsets(
        self,
        mode: Optional[Union[int, str]] = None,
        y_offset_pct: float = 15.0,
        x_offset_pct: float = 0.0,
        normalize: bool = False,
        layer: Optional[int] = None,
        *,
        y_offset: Optional[float] = None,
        x_offset: Optional[float] = None,
        auto_waterfall: Optional[bool] = None,
        y_gap_pct: Optional[float] = None,
        x_gap_pct: Optional[float] = None,
        reset: bool = False,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Offset the curves of the layer from each other (XRD / spectroscopy stack).

        The offsets are percentages, not data units:

        - ``y_offset_pct`` (or ``y_offset``, default 15): in the waterfall mode each
          curve sits above the previous one with a gap of this % of the mean y span of
          the curves; in the uniform mode curve k moves up by k x (1 + y/100) x that span.
        - ``x_offset_pct`` (or ``x_offset``, default 0): curve k moves right by
          k x this % of the widest x span.

        The waterfall mode is the default: leaving out both ``mode`` and
        ``auto_waterfall`` stacks as ``auto_waterfall=True`` (mode 1).
        ``auto_waterfall=False``, ``mode=0`` or ``mode='uniform'`` select the uniform
        steps; an explicit ``mode`` wins over ``auto_waterfall``. ``normalize=True``
        scales each curve to 0..1 first. ``reset=True`` (or ``mode='none'``) removes
        the offsets.
        """
        eff_y = y_offset if y_offset is not None else (y_offset_pct if y_gap_pct is None else y_gap_pct)
        eff_x = x_offset if x_offset is not None else (x_offset_pct if x_gap_pct is None else x_gap_pct)
        return self.session.call(
            "graph.set_stack_offsets",
            graph=self.name,
            layer=layer,
            mode=mode,
            y_gap_pct=eff_y,
            x_gap_pct=eff_x,
            y_offset=y_offset,
            x_offset=x_offset,
            auto_waterfall=auto_waterfall,
            normalize=normalize,
            reset=reset,
            **kwargs,
        )

    def apply_series_scheme(
        self,
        scheme: str = "bw_hollow_filled",
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.apply_series_scheme",
            graph=self.name,
            scheme=scheme,
            layer=layer,
            **kwargs,
        )

    def apply_palette(
        self,
        palette: str = "okabe_ito",
        layer: Optional[int] = None,
        gradient: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.apply_palette",
            graph=self.name,
            palette=palette,
            layer=layer,
            gradient=gradient,
            **kwargs,
        )

    def set_colorbar(
        self,
        palette: Optional[str] = None,
        z_min: Optional[float] = None,
        z_max: Optional[float] = None,
        title: Optional[str] = None,
        show_contour_lines: Optional[bool] = None,
        levels: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.set_colorbar",
            graph=self.name,
            palette=palette,
            z_min=z_min,
            z_max=z_max,
            title=title,
            show_contour_lines=show_contour_lines,
            levels=levels,
            **kwargs,
        )

    def set_legend(
        self,
        *,
        position: Optional[str] = None,
        visible: Optional[bool] = None,
        columns: Optional[int] = None,
        font_size: Optional[float] = None,
        frame: Optional[Union[bool, int]] = None,
        framed: Optional[Union[bool, int]] = None,
        text: Optional[str] = None,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.set_legend",
            graph=self.name,
            position=position,
            visible=visible,
            columns=columns,
            font_size=font_size,
            frame=frame,
            framed=framed,
            text=text,
            layer=layer,
            **kwargs,
        )

    def auto_place_legend(
        self,
        margin_px: int = 12,
        layer: Optional[int] = None,
        *,
        position: Optional[str] = None,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.auto_place_legend",
            graph=self.name,
            margin_px=int(margin_px),
            layer=layer,
            position=position,
        )

    def add_text(
        self,
        text: str,
        x: Optional[float] = None,
        y: Optional[float] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Add text; ``x``, ``y`` are the axis values of its top left corner.

        ``angle`` turns the text counterclockwise, in degrees. ``x``, ``y`` is then the top
        left corner of the box around the turned text.
        """
        return self.session.call(
            "graph.add_text", graph=self.name, text=text, x=x, y=y, **kwargs
        )

    def add_arrow(
        self, x1: float, y1: float, x2: float, y2: float, **kwargs: Any
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.add_arrow",
            graph=self.name,
            x1=x1,
            y1=y1,
            x2=x2,
            y2=y2,
            **kwargs,
        )

    def remove_marker(
        self,
        marker_id: Optional[int] = None,
        *,
        kind: Optional[str] = None,
        index: Optional[int] = None,
        clear_all: bool = False,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.remove_marker",
            graph=self.name,
            id=marker_id,
            kind=kind,
            index=index,
            clear_all=bool(clear_all),
            layer=layer,
            **kwargs,
        )

    def mask_region(
        self,
        x_min: float,
        x_max: float,
        y_min: Optional[float] = None,
        y_max: Optional[float] = None,
        curve: Optional[Union[int, str]] = None,
        unmask: bool = False,
        *,
        mask: Optional[bool] = None,
        layer: Optional[int] = None,
    ) -> Dict[str, Any]:
        do_mask = (not unmask) if mask is None else mask
        return self.session.call(
            "graph.mask_region",
            graph=self.name,
            layer=layer,
            x_min=x_min,
            x_max=x_max,
            y_min=y_min,
            y_max=y_max,
            curve=curve,
            mask=do_mask,
        )

    def clear_masks(
        self,
        curve: Optional[Union[int, str]] = None,
        layer: Optional[int] = None,
    ) -> Dict[str, Any]:
        return self.session.call(
            "graph.clear_masks", graph=self.name, curve=curve, layer=layer
        )

    def export(
        self,
        path: Union[str, os.PathLike[str]],
        dpi: Optional[int] = None,
        transparent: bool = False,
        *,
        format: Optional[str] = None,
        quality: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Export this graph to an image or vector file (RPC ``graph.export``).

        The format follows the extension of ``path`` (``.png``, ``.tif``, ``.jpg``,
        ``.pdf``, ``.svg``, ``.eps``, ``.emf``) unless ``format`` is given.

        Args:
            path: output file; missing folders are created. ``~`` is expanded and a relative
                path is taken relative to the current directory of this Python process (it is
                made absolute before it is sent, so ToriGraph's own working folder does not
                matter; the same holds for every file path the SDK sends).
            dpi: resolution for raster formats (36-2400; at most 200 million pixels in the
                image, otherwise the error names the highest dpi). When omitted ToriGraph uses the
                graph's page dpi (e.g. 600 for the ``isij_85mm`` preset), the same as the GUI;
                300 for a page without one. A 3D graph gets 72 to 600 dpi and at most 3200 pixels
                on the longer side; the result carries ``warning`` when that is not ``dpi``.
            transparent: transparent background for PNG/TIFF.
            format: force the format (e.g. ``"pdf"`` or ``"emf"``) regardless of the
                extension; the file is checked to really be in that format. ``"eps"``/``"ps"``
                are written as PDF to ``path + ".pdf"`` (Qt5 has no PostScript engine; the
                result then carries ``warning`` and ``actual_path``).
            quality: JPEG quality 1-100 (default 100).

        Returns:
            dict with ``ok``, absolute ``path`` and file size ``bytes``.
        """
        return self.session.call(
            "graph.export",
            graph=self.name,
            path=_abs_path(path),
            dpi=(int(dpi) if dpi is not None else None),
            transparent=transparent,
            format=format,
            quality=quality,
            **kwargs,
        )

    def export_ole(
        self,
        emf_path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        dpi: int = 300,
        include_base64: Optional[bool] = None,
        skip_project_stream: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Export embedded ToriGraph OLE payload metadata + vector EMF preview."""
        return self.session.call(
            "graph.export_ole",
            graph=self.name,
            emf_path=_abs_path(emf_path),
            dpi=int(dpi),
            include_base64=include_base64,
            skip_project_stream=skip_project_stream,
            **kwargs,
        )

    def to_python(
        self,
        output_path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        standalone: bool = True,
        embed_data: str = "inline",
        path: Optional[Union[str, os.PathLike[str]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Generate a reproducible Python script dict for this graph (`graph.to_python`)."""
        out_p = output_path if output_path is not None else path
        out_str = _abs_path(out_p)
        res = self.session.call(
            "graph.to_python",
            graph=self.name,
            standalone=bool(standalone),
            embed_data=str(embed_data),
            output_path=out_str,
            **kwargs,
        )
        script_txt = str(res.get("script") or res.get("code") or "")
        if out_str and script_txt and not os.path.isfile(out_str):
            Path(out_str).parent.mkdir(parents=True, exist_ok=True)
            Path(out_str).write_text(script_txt, encoding="utf-8")
        return res

    def to_python_script(
        self,
        output_path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        standalone: bool = True,
        embed_data: str = "inline",
        path: Optional[Union[str, os.PathLike[str]]] = None,
        **kwargs: Any,
    ) -> str:
        """Return a standalone or console-ready ``import torigraph as tg`` Python script string."""
        res = self.to_python(
            output_path=output_path,
            standalone=standalone,
            embed_data=embed_data,
            path=path,
            **kwargs,
        )
        return str(res.get("script") or res.get("code") or "")

    def to_pptx(
        self,
        path: Union[str, os.PathLike[str]],
        *,
        per_slide: int = 1,
        deck: Optional[Union[str, os.PathLike[str]]] = None,
        slide: Optional[int] = None,
        box: Optional[Sequence[float]] = None,
        replace: Optional[Union[bool, str, Sequence[Any], Mapping[str, Any]]] = None,
        dpi: int = 300,
        overwrite: bool = False,
        titles: Optional[Union[str, Sequence[str]]] = None,
        preset: Optional[str] = None,
        widescreen: bool = True,
        scale: Optional[Union[float, int, str]] = None,
        embed_scope: str = "graph",
        allow_whole_project: bool = False,
    ) -> Dict[str, Any]:
        """Embed this graph into a PowerPoint ``.pptx`` deck as an editable OLE object.

        Same as ``session.to_pptx(path, [graph], ...)``; see :meth:`Session.to_pptx`.

        Args:
            path: output ``.pptx``.
            deck: existing deck to start from (``deck == path`` needs ``overwrite=True``).
            slide: 1-based slide to place on (a new slide when omitted).
            box: ``(left_cm, top_cm, width_cm)`` placement box.
            replace: update an already embedded graph (``True``) or replace a named shape.
            preset: style preset applied before export (e.g. ``"lab_slide_83mm"``).
            scale: place at natural size x scale (``1.4`` or ``"140%"``).
            embed_scope: ``"graph"`` (graph and its tables) or ``"project"``.
            allow_whole_project: allow falling back to a whole-project snapshot when
                per-graph OLE export is unavailable (default ``False``).

        Returns:
            dict describing the written deck and each placement.
        """
        return self.session.to_pptx(
            path,
            [self],
            per_slide=per_slide,
            deck=deck,
            slide=slide,
            box=box,
            replace=replace,
            dpi=dpi,
            overwrite=overwrite,
            titles=titles,
            preset=preset,
            widescreen=widescreen,
            scale=scale,
            embed_scope=embed_scope,
            allow_whole_project=allow_whole_project,
        )

    def copy_image(self, dpi: int = 300) -> Dict[str, Any]:
        return self.session.call("graph.copy_image", graph=self.name, dpi=dpi)

    def copy_ole(
        self,
        *,
        preset: Optional[str] = None,
        active_layer_only: bool = False,
    ) -> Dict[str, Any]:
        params: Dict[str, Any] = {
            "graph": self.name,
            "active_layer_only": bool(active_layer_only),
        }
        if preset is not None:
            params["preset"] = str(preset)
        return self.session.call("graph.copy_ole", **params)

    def set_3d_options(
        self,
        *,
        title: Optional[str] = None,
        title_color: Optional[str] = None,
        title_font_size: Optional[int] = None,
        colormap: Optional[str] = None,
        palette: Optional[str] = None,
        reverse_colormap: Optional[bool] = None,
        from_color: Optional[str] = None,
        to_color: Optional[str] = None,
        x_rotation: Optional[float] = None,
        y_rotation: Optional[float] = None,
        z_rotation: Optional[float] = None,
        zoom: Optional[float] = None,
        orthogonal: Optional[bool] = None,
        style: Optional[str] = None,
        coord_style: Optional[str] = None,
        axes_labels: Optional[Sequence[str]] = None,
        x_scale: Optional[float] = None,
        y_scale: Optional[float] = None,
        z_scale: Optional[float] = None,
        scale: Optional[Sequence[float]] = None,
        x_range: Optional[Union[Sequence[float], str]] = None,
        y_range: Optional[Union[Sequence[float], str]] = None,
        z_range: Optional[Union[Sequence[float], str]] = None,
        resolution: Optional[int] = None,
        legend: Optional[bool] = None,
        transparency: Optional[float] = None,
        mesh_line_width: Optional[float] = None,
        smooth_mesh: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Configure 3D graph appearance, colormap, camera angles, axes, and mesh options.

        ``x_range``, ``y_range`` and ``z_range`` take ``[min, max]``, which stays when the data
        change, or ``"auto"``: the range of the data, which follows them. The box keeps its
        shape when a range changes; ``scale`` is applied after the ranges.
        ``reverse_colormap`` alone turns the named colormap that the graph has.
        """

        def limits(value: Optional[Union[Sequence[float], str]]) -> Any:
            return value if value is None or isinstance(value, str) else list(value)

        return self.session.call(
            "graph.set_3d_options",
            graph=self.name,
            title=title,
            title_color=title_color,
            title_font_size=title_font_size,
            colormap=colormap,
            palette=palette,
            reverse_colormap=reverse_colormap,
            from_color=from_color,
            to_color=to_color,
            x_rotation=x_rotation,
            y_rotation=y_rotation,
            z_rotation=z_rotation,
            zoom=zoom,
            orthogonal=orthogonal,
            style=style,
            coord_style=coord_style,
            axes_labels=(list(axes_labels) if axes_labels is not None else None),
            x_scale=x_scale,
            y_scale=y_scale,
            z_scale=z_scale,
            scale=(list(scale) if scale is not None else None),
            x_range=limits(x_range),
            y_range=limits(y_range),
            z_range=limits(z_range),
            resolution=resolution,
            legend=legend,
            transparency=transparency,
            mesh_line_width=mesh_line_width,
            smooth_mesh=smooth_mesh,
            **kwargs,
        )

    set_options = _deprecated_alias("set_3d_options", "set_options")

    def attach_gadget(self, gadget_type: str = "roi_stats", **kwargs: Any) -> Dict[str, Any]:
        return self.session.call(
            "gadget.attach", graph=self.name, type=gadget_type, **kwargs
        )

    def set_gadget_roi(
        self,
        x_min: Optional[float] = None,
        x_max: Optional[float] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "gadget.set_roi", graph=self.name, x_min=x_min, x_max=x_max, **kwargs
        )

    def query_gadget(
        self, gadget_type: Optional[str] = None, **kwargs: Any
    ) -> Dict[str, Any]:
        # A graph has one gadget at a time; the server reads whichever it is.
        return self.session.call("gadget.query", graph=self.name, **kwargs)

    def clear_gadgets(self, gadget_type: str = "all") -> Dict[str, Any]:
        return self.session.call("gadget.clear", graph=self.name, type=gadget_type)

    clear_gadget = _deprecated_alias("clear_gadgets", "clear_gadget")

    def analyze_tensile(
        self,
        curve: Optional[Union[int, str]] = None,
        *,
        layer: Optional[int] = None,
        offset: float = 0.002,
        strain_in_percent: Optional[bool] = None,
        elastic_min: Optional[float] = None,
        elastic_max: Optional[float] = None,
        plot_construction: bool = True,
        add_callout: bool = True,
        create_true_stress_table: bool = False,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.session.call(
            "curvemath.offset_yield",
            graph=self.name,
            layer=layer,
            curve=curve,
            offset=float(offset),
            strain_in_percent=strain_in_percent,
            elastic_min=elastic_min,
            elastic_max=elastic_max,
            plot_construction=bool(plot_construction),
            add_callout=bool(add_callout),
            create_true_stress_table=bool(create_true_stress_table),
            **kwargs,
        )

    offset_yield = _deprecated_alias("analyze_tensile", "offset_yield")

    def analyze_work_hardening(
        self,
        curve: Optional[Union[int, str]] = None,
        *,
        smooth_window: int = 11,
        create_plot: bool = True,
        plot_mode: Optional[str] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Compute Kocks-Mecking work-hardening rate (d sigma_t / d eps_t) & Considere necking point."""
        return self.session.analyze_work_hardening(
            graph=self.name,
            curve=curve,
            smooth_window=smooth_window,
            create_plot=create_plot,
            plot_mode=plot_mode,
            **kwargs,
        )

    kocks_mecking = _deprecated_alias("analyze_work_hardening", "kocks_mecking")

    def analyze_xrd(
        self,
        curve: Optional[Union[int, str]] = None,
        *,
        wavelength: float = 1.540598,
        xray_energy_kev: Optional[float] = None,
        instr_fwhm: float = 0.05,
        scherrer_k: float = 0.90,
        crystal_system: str = "fcc",
        c_over_a: Optional[float] = None,
        strip_kalpha2: bool = False,
        add_top_d_axis: bool = True,
        create_wh_plot: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Run Bragg d-spacing, Scherrer crystallite size, and Williamson-Hall microstrain analysis."""
        return self.session.analyze_xrd(
            graph=self.name,
            curve=curve,
            wavelength=wavelength,
            xray_energy_kev=xray_energy_kev,
            instr_fwhm=instr_fwhm,
            scherrer_k=scherrer_k,
            crystal_system=crystal_system,
            c_over_a=c_over_a,
            strip_kalpha2=strip_kalpha2,
            add_top_d_axis=add_top_d_axis,
            create_wh_plot=create_wh_plot,
            **kwargs,
        )

    xrd_analyze = _deprecated_alias("analyze_xrd", "xrd_analyze")

    def bragg_convert(
        self,
        *,
        wavelength: float = 1.540598,
        xray_energy_kev: Optional[float] = None,
        mode: str = "d_spacing",
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Convert XRD 2-theta axis/curve to Bragg d-spacing or scattering vector Q."""
        return self.session.bragg_convert(
            graph=self.name,
            wavelength=wavelength,
            xray_energy_kev=xray_energy_kev,
            mode=mode,
            **kwargs,
        )


class Session:
    """Connected ToriGraph JSON-RPC 2.0 Automation Session.

    File paths: every method that takes a file path (open/save/import/export, digitize,
    VASP files, GUI recordings and screenshots, ...) expands ``~`` and makes a relative
    path absolute against the current directory of this Python process before sending
    it, so ``save_project("p.sciprj")`` and ``open_project("p.sciprj")`` refer to the same
    file no matter which folder ToriGraph itself runs in.

    Threads: several threads may share a session; their calls run one after another. Use
    ``with app.batch():`` from one thread only, because it records the calls of all threads.
    """

    def __init__(
        self,
        transport: Union[_TcpTransport, _LocalPipeTransport],
        process: Optional[subprocess.Popen[bytes]] = None,
        cleanup_files: Optional[Sequence[str]] = None,
        rpc_timeout: Optional[float] = None,
    ) -> None:
        self._transport = transport
        self._process = process
        self._cleanup_files = list(cleanup_files or [])
        self._next_id = 1
        self._closed = False
        # one request and its answer at a time, so that threads can share a session
        self._call_lock = threading.RLock()
        #: Seconds to wait for each RPC answer (``None`` -> DEFAULT_RPC_TIMEOUT).
        self._rpc_timeout: float = _validate_timeout(
            DEFAULT_RPC_TIMEOUT if rpc_timeout is None else rpc_timeout,
            label="rpc_timeout",
        )
        #: Number of stale responses (answers to earlier, timed-out requests) discarded.
        self.discarded_responses = 0
        self._broken_reason: Optional[str] = None
        self._active_batch: Optional[BatchContext] = None
        self._slide_preset_graphs: set[str] = set()
        #: (endpoint, connect timeout, token) used by :meth:`reconnect`; set by connect()/launch().
        self._reconnect_info: Optional[Tuple[str, float, Optional[str]]] = None
        self._finalizer: Optional[weakref.finalize] = self._make_finalizer()

        # Callable + dotted domain namespaces
        self.app = _NamespaceProxy(self, "app")
        self.table = _TableDomain(self)
        self.matrix = _MatrixDomain(self)
        self.plot = _NamespaceProxy(self, "plot")
        self.graph = _GraphDomain(self)
        self.analysis = _NamespaceProxy(self, "analysis")
        self.gadget = _NamespaceProxy(self, "gadget")
        self.signal = _NamespaceProxy(self, "signal")
        self.curvemath = _NamespaceProxy(self, "curvemath")
        self.stats = _NamespaceProxy(self, "stats")
        self.digitizer = _NamespaceProxy(self, "digitizer")
        self.table_ops = self.table
        self.matrix_ops = self.matrix
        self.graph_ops = self.graph
        self.workbook = _WorkbookDomain(self)

    @property
    def rpc_timeout(self) -> float:
        """Seconds to wait for each RPC answer."""
        return self._rpc_timeout

    @rpc_timeout.setter
    def rpc_timeout(self, value: float) -> None:
        self._rpc_timeout = _validate_timeout(value, label="rpc_timeout")

    def _make_finalizer(self) -> Optional[weakref.finalize]:
        if self._process is None and not self._cleanup_files:
            return None
        return weakref.finalize(
            self,
            _cleanup_spawned_session,
            self._process,
            self._transport,
            list(self._cleanup_files),
        )

    def __enter__(self) -> "Session":
        return self

    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None:
        self.close()

    @property
    def endpoint(self) -> str:
        return self._transport.endpoint

    @property
    def process(self) -> Optional[subprocess.Popen[bytes]]:
        return self._process

    def close(self) -> None:
        if self._closed:
            return
        self._closed = True
        if self._finalizer is not None:
            self._finalizer.detach()
        proc = self._process
        files = list(self._cleanup_files)
        self._process = None
        self._cleanup_files.clear()
        _cleanup_spawned_session(proc, self._transport, files)

    @property
    def usable(self) -> bool:
        """False once the session was closed or its connection was invalidated."""
        return not self._closed and self._broken_reason is None

    def reconnect(self, timeout: Optional[float] = None) -> "Session":
        """Open a fresh connection to the same endpoint after a timeout or a lost connection.

        Works for sessions made by :func:`connect` / :func:`connect_or_launch` /
        :func:`launch` (the launched process must still be running).  Windows, tables
        and graphs in ToriGraph are untouched -- only the transport is replaced, so
        existing proxies keep working.  A request that timed out may still be running
        in ToriGraph; its late answer is dropped.  Raises :class:`ToriGraphDisconnectedError`
        when the endpoint cannot be reached.  Returns ``self``.
        """
        if self._closed:
            raise ToriGraphDisconnectedError("Session is already closed; connect or launch again.")
        if self._reconnect_info is None:
            raise ToriGraphDisconnectedError(
                "This session was built from a custom transport and cannot reconnect; "
                "connect or launch again."
            )
        proc = self._process
        if proc is not None and proc.poll() is not None:
            raise ToriGraphDisconnectedError(
                f"The launched ToriGraph process has exited (code {proc.returncode}); "
                "launch a new session."
            )
        endpoint, connect_timeout, token = self._reconnect_info
        if timeout is not None:
            connect_timeout = _validate_timeout(timeout)
        self._broken_reason = f"Reconnect to {endpoint} in progress or interrupted."
        try:
            self._transport.close()
        except Exception:
            pass
        try:
            transport = _parse_and_connect_transport(endpoint, timeout=connect_timeout, token=token)
        except TransportError as exc:
            self._broken_reason = f"Reconnect to {endpoint} failed: {exc}"
            if isinstance(exc, ToriGraphDisconnectedError):
                raise
            raise ToriGraphDisconnectedError(self._broken_reason) from exc
        except BaseException as exc:
            self._broken_reason = f"Reconnect to {endpoint} failed: {exc}"
            raise
        if self._finalizer is not None:
            self._finalizer.detach()
        self._transport = transport
        self._broken_reason = None
        self._active_batch = None
        self._finalizer = self._make_finalizer()
        self.call("ping", rpc_timeout=max(1.0, connect_timeout))
        return self

    def _invalidate(self, reason: str) -> None:
        """Mark the connection unusable (the request/response stream can no longer be trusted)."""
        if self._broken_reason is None:
            self._broken_reason = reason
        try:
            self._transport.close()
        except Exception:
            pass

    def call(
        self,
        _method: Optional[str] = None,
        _params: Optional[Mapping[str, Any]] = None,
        /,
        *,
        rpc_timeout: Optional[float] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Invoke any ToriGraph JSON-RPC 2.0 method and return its result dictionary.

        ``rpc_timeout`` (seconds) overrides :attr:`rpc_timeout` for this call only;
        it is not sent to ToriGraph.  Responses are matched by JSON-RPC ``id``: an
        answer to an earlier request (e.g. one that arrived after that request
        timed out) is discarded.  If the answer does not arrive in time, or the
        stream is out of sync, the session is invalidated and later calls raise
        :class:`TransportError` -- reconnect (or relaunch) to continue.
        """
        if self._closed:
            raise ToriGraphDisconnectedError("Session is already closed.")
        if self._broken_reason is not None:
            raise ToriGraphDisconnectedError(
                f"Session is no longer usable ({self._broken_reason}). "
                "Call session.reconnect() or connect / launch again."
            )

        if _method is None:
            kw_method = kwargs.pop("method", None)
            if not kw_method:
                raise ValueError("Specify JSON-RPC 'method' name.")
            _method = str(kw_method)

        merged: Dict[str, Any] = {}
        if _params is not None:
            merged.update(_sanitize_for_json(dict(_params)))
        if kwargs:
            merged.update(_clean_kwargs(kwargs))

        if self._active_batch is not None and _method != "app.batch":
            if _is_read_only_rpc(_method):
                raise BatchReadError(
                    f"'{_method}' reads data from ToriGraph, but inside `with app.batch():` calls are "
                    "only recorded and run together when the block exits, so there is no value to "
                    "return yet. Do the read before or after the `with` block (or reference a "
                    "previous step with BatchStepRef / `$steps[i].field`)."
                )
            return self._active_batch._record_raw(_method, merged)

        for attempt in range(4):
            with self._call_lock:
                req_id = self._next_id
                self._next_id += 1
                req_obj = {
                    "jsonrpc": "2.0",
                    "id": req_id,
                    "method": str(_method),
                    "params": merged,
                }
                raw_req = json.dumps(req_obj, ensure_ascii=False, allow_nan=False).encode("utf-8")
                resp = self._exchange(raw_req, req_id, str(_method), rpc_timeout)

            if "error" in resp and resp["error"] is not None:
                err = resp["error"]
                if isinstance(err, Mapping):
                    code = int(err.get("code", -32000))
                    if code == -32003 and attempt < 3:
                        time.sleep(0.05 * (attempt + 1))
                        continue
                    raise RpcError(
                        code,
                        str(err.get("message", "Unknown RPC error")),
                        err.get("data"),
                    )
                raise RpcError(-32000, str(err))
            break

        result = resp.get("result")
        _warn_ignored_params(result)
        if _method == "graph.apply_style_preset":
            gname = (
                (result.get("graph") if isinstance(result, Mapping) else None)
                or merged.get("graph")
            )
            preset_nm = str(merged.get("preset") or "").strip().lower()
            if isinstance(gname, str) and gname:
                if preset_nm in ("lab_slide_83mm", "lab_slide"):
                    self._slide_preset_graphs.add(gname)
                else:
                    self._slide_preset_graphs.discard(gname)
        elif _method == "app.close_window":
            closed_nm = (
                merged.get("name")
                or (result.get("name") if isinstance(result, Mapping) else None)
            )
            if isinstance(closed_nm, str) and closed_nm:
                self._slide_preset_graphs.discard(closed_nm)
        elif _method == "app.new_project" or (
            _method == "app.open_project" and not merged.get("append")
        ):
            self._slide_preset_graphs.clear()
        return result if isinstance(result, dict) else {"value": result}

    def _exchange(
        self, raw_req: bytes, req_id: int, method: str, rpc_timeout: Optional[float]
    ) -> Dict[str, Any]:
        """Send one request and return the response object whose ``id`` equals ``req_id``."""
        timeout = _validate_timeout(
            self.rpc_timeout if rpc_timeout is None else rpc_timeout,
            label="rpc_timeout",
        )
        deadline = time.monotonic() + timeout
        try:
            self._transport.send_line(raw_req, timeout)
        except TransportError as exc:
            self._invalidate(f"sending '{method}' failed: {exc}")
            if isinstance(exc, (ToriGraphTimeoutError, ToriGraphDisconnectedError)):
                raise
            if "timed out" in str(exc).lower():
                raise ToriGraphTimeoutError(str(exc)) from exc
            raise ToriGraphDisconnectedError(str(exc)) from exc
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                self._invalidate(f"no answer to '{method}' within {timeout:.1f}s")
                raise ToriGraphTimeoutError(
                    f"Timed out after {timeout:.1f}s waiting for the answer to '{method}'. "
                    "Pass rpc_timeout=... (per call) or set session.rpc_timeout for long operations; "
                    "session.reconnect() restores the connection."
                )
            try:
                raw_resp = self._transport.recv_line(remaining)
            except TransportError as exc:
                self._invalidate(f"no answer to '{method}': {exc}")
                # TCP says "Timed out ...", the named pipe "... timed out after ..."
                if "timed out" in str(exc).lower():
                    raise ToriGraphTimeoutError(
                        f"Timed out after {timeout:.1f}s waiting for the answer to '{method}'. "
                        "Pass rpc_timeout=... (per call) or set session.rpc_timeout for long "
                        "operations. This session can no longer be used; call "
                        "session.reconnect() to continue."
                    ) from exc
                if isinstance(exc, (ToriGraphTimeoutError, ToriGraphDisconnectedError)):
                    raise
                raise ToriGraphDisconnectedError(str(exc)) from exc
            try:
                resp = json.loads(raw_resp.decode("utf-8"))
            except Exception as exc:
                self._invalidate("malformed response")
                raise TransportError(f"Malformed JSON response from ToriGraph: {exc}") from exc
            if not isinstance(resp, dict):
                self._invalidate("unexpected response type")
                raise TransportError(
                    f"Unexpected JSON-RPC response (expected an object): {type(resp).__name__}"
                )
            resp_id = resp.get("id")
            if isinstance(resp_id, bool):
                resp_id = None
            if isinstance(resp_id, (int, float)) and resp_id == req_id:
                return resp
            if resp_id is None and resp.get("error") is not None:
                # Server could not read our request id (parse error / invalid request):
                # by JSON-RPC 2.0 the error carries id null and answers this request.
                return resp
            if isinstance(resp_id, (int, float)) and resp_id < req_id:
                # Late answer to an earlier request: never hand it to this caller.
                self.discarded_responses += 1
                continue
            self._invalidate(f"response id {resp_id!r} does not match request id {req_id}")
            raise TransportError(
                f"ToriGraph answered with id {resp_id!r} while waiting for id {req_id} "
                f"('{method}'); the session was invalidated."
            )

    def batch(
        self,
        commands: Optional[Sequence[Mapping[str, Any]]] = None,
        *,
        stop_on_error: bool = True,
        atomic: bool = True,
        defer_replot: bool = True,
        raise_on_error: bool = True,
    ) -> Any:
        """Execute a command list via ``app.batch`` OR enter a recording ``with app.batch() as b:`` block.

        When an atomic batch fails and the workspace is rebuilt from its pre-batch snapshot, the
        result has ``rolled_back=True`` and ``undo_history_cleared=True``: the data is back, but the
        Undo history from before the batch is gone. Otherwise each command is one undo step.
        """
        if commands is not None:
            res = self.call(
                "app.batch",
                commands=[dict(c) for c in commands],
                stop_on_error=bool(stop_on_error),
                atomic=bool(atomic),
                defer_replot=bool(defer_replot),
            )
            if raise_on_error and isinstance(res, Mapping) and res.get("ok") is False:
                err_info = res.get("error")
                if isinstance(err_info, Mapping):
                    code = int(err_info.get("code", -32000))
                    msg = str(err_info.get("message", "Batch step failed"))
                else:
                    code = -32000
                    msg = str(err_info or "Batch execution failed")
                raise RpcError(code, msg, data=res)
            return res
        return BatchContext(
            self,
            stop_on_error=stop_on_error,
            atomic=atomic,
            defer_replot=defer_replot,
            raise_on_error=raise_on_error,
        )

    def _ensure_table_ref(
        self,
        obj: Any,
        *,
        name: Optional[str] = None,
    ) -> Optional[str]:
        """Resolve a table name/proxy OR materialize an inline DataFrame/ndarray/dict into a worksheet."""
        if obj is None:
            return None
        if isinstance(obj, BatchStepRef):
            return obj.to_token()
        if isinstance(obj, (str, TableProxy)):
            return _name_of(obj)
        if _is_dataframe_like(obj) or isinstance(obj, Mapping) or _is_ndarray_like(obj):
            return self.create_table(obj, name=name).name
        return _name_of(obj)

    def _ensure_samples_ref(self, obj: Any) -> Optional[str]:
        """``_ensure_table_ref()`` for a plot of every column as a sample of its own.

        The first column of inline data is a sample as well, not the X column (a named pandas
        index stays X).
        """
        ref = self._ensure_table_ref(obj)
        if ref is None or isinstance(obj, (str, TableProxy, BatchStepRef)):
            return ref
        if getattr(getattr(obj, "index", None), "name", None) is None:
            tbl = TableProxy(self, ref)
            first = tbl.info()["columns"][0]
            if first["plot_designation"] == "X" and first["mode"] == "numeric":
                tbl.set_meta(0, plot_designation="Y")
        return ref

    # ------------------------------------------------------------------
    # 1. App / Project / Window / Action / Sample Datasets / Batch
    # ------------------------------------------------------------------
    def ping(self) -> Dict[str, Any]:
        return self.call("ping")

    def info(self) -> Dict[str, Any]:
        return self.call("app.info")

    def supported_methods(self) -> List[str]:
        res = self.call("app.supported_methods")
        return list(res.get("methods", []))

    def describe_api(
        self,
        method: Optional[str] = None,
        *,
        domain: Optional[str] = None,
    ) -> Dict[str, Any]:
        """Return structured JSON-RPC 2.0 self-discovery catalog (all methods, by domain, or single method).

        ``aliases`` of a method lists the other parameter names it accepts. Parameters that are
        neither listed nor aliases are ignored with a ``UserWarning``.
        """
        return self.call("app.describe_api", method=method, domain=domain)

    def list_sample_datasets(
        self, category: Optional[str] = None
    ) -> List[Dict[str, Any]]:
        """List built-in self-contained materials science sample datasets."""
        res = self.call("app.list_sample_datasets", category=category)
        return list(res.get("datasets", res.get("samples", [])))

    def load_sample_dataset(
        self,
        dataset_id: Optional[str] = None,
        *,
        id: Optional[str] = None,  # noqa: A002
        name: Optional[str] = None,
        auto_plot: bool = True,
        plot: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Load a built-in materials science sample dataset (and optionally auto-plot it)."""
        resolved_id = dataset_id or id or name
        if not resolved_id:
            raise ValueError("Specify sample dataset 'dataset_id' (or 'id').")
        do_plot = auto_plot if plot is None else bool(plot)
        return self.call(
            "app.load_sample_dataset",
            id=str(resolved_id),
            auto_plot=bool(do_plot),
            **kwargs,
        )

    def new_project(self, *, force: Optional[bool] = None) -> Dict[str, Any]:
        return self.call("app.new_project", force=force)

    def open_project(
        self,
        path: Union[str, os.PathLike[str]],
        append: bool = False,
        *,
        force: Optional[bool] = None,
    ) -> Dict[str, Any]:
        return self.call(
            "app.open_project", path=_abs_path(path), append=append, force=force
        )

    def save_project(
        self,
        path: Optional[Union[str, os.PathLike[str]]] = None,
        compress: bool = False,
        *,
        snapshot: bool = False,
    ) -> Dict[str, Any]:
        """Save the project.  Raises :class:`RpcError` for a read-only file and for a
        worksheet of more than 25,000,000 cells, which could not be opened again.
        """
        return self.call(
            "app.save_project",
            path=_abs_path(path),
            compress=compress,
            snapshot=(True if snapshot else None),
        )

    def import_csv(
        self,
        path: Union[str, os.PathLike[str]],
        separator: Optional[str] = None,
        skip_lines: int = 0,
        header: Optional[bool] = None,
        with_comments: bool = False,
        name: Optional[str] = None,
        *,
        encoding: str = "auto",
        units_row: Optional[Union[int, bool, str]] = None,
        numeric: bool = True,
        **kwargs: Any,
    ) -> TableProxy:
        """Read a text file into a new table (RPC ``app.import_csv``).

        Without ``header``, the file decides whether the first row holds names: a row that
        starts with a date or time is data.  ``header=True`` always takes it as names.
        A comment line right above the numbers (``# x,y``, as ``numpy.savetxt`` writes it)
        names the columns; ``header=False`` leaves it out.
        """
        res = self.call(
            "app.import_csv",
            path=_abs_path(path),
            separator=separator,
            skip_lines=skip_lines,
            header=header,
            with_comments=with_comments,
            name=name,
            encoding=encoding,
            units_row=units_row,
            numeric=numeric,
            **kwargs,
        )
        _emit_warnings(res)
        return TableProxy(self, res["name"])

    def paste_tsv(
        self,
        text: Optional[str] = None,
        *,
        table: Optional[Union[str, TableProxy]] = None,
        name: Optional[str] = None,
        header: Optional[bool] = None,
        separator: Optional[str] = None,
        encoding: str = "auto",
        units_row: Optional[Union[int, bool, str]] = None,
        numeric: bool = True,
        start_row: int = 0,
        start_col: int = 0,
        **kwargs: Any,
    ) -> TableProxy:
        res = self.call(
            "table.paste_tsv",
            text=text,
            table=_name_of(table),
            name=name,
            header=header,
            separator=separator,
            encoding=encoding,
            units_row=units_row,
            numeric=numeric,
            start_row=int(start_row),
            start_col=int(start_col),
            **kwargs,
        )
        _emit_warnings(res)
        return TableProxy(self, res["name"])

    def import_opj(
        self, path: Union[str, os.PathLike[str]], codec: Optional[str] = ""
    ) -> Dict[str, Any]:
        """Import an Origin .opj or .opju project into the workspace.

        An .opju file gives its worksheets and matrices only; its result says what was left out:
        ``skipped_graphs``, ``skipped_matrices``, ``skipped_datasets`` and ``warnings``.
        """
        return self.call("app.import_opj", path=_abs_path(path), codec=(codec or ""))

    def import_xlsx(
        self,
        path: Union[str, os.PathLike[str]],
        sheet: Optional[str] = None,
        *,
        workbook: bool = True,
    ) -> List[TableProxy]:
        """Import an Excel workbook (.xlsx/.xlsm); one worksheet per sheet (or only `sheet`).

        With ``workbook=True`` (default) two or more sheets become the sheet tabs of one
        workbook named after the file; ``workbook=False`` keeps separate worksheet windows.
        """
        res = self.call(
            "app.import_xlsx", path=_abs_path(path), sheet=(sheet or ""), workbook=bool(workbook)
        )
        _emit_warnings(res)
        return [TableProxy(self, str(n)) for n in res.get("tables", [])]

    def new_workbook(
        self,
        name: Optional[str] = None,
        sheets: int = 1,
        *,
        tables: Optional[Sequence[Union[str, "TableProxy"]]] = None,
    ) -> "WorkbookProxy":
        """Create a workbook with ``sheets`` new empty sheets, or group existing ``tables``."""
        res = self.call(
            "workbook.create",
            name=(name or ""),
            sheets=int(sheets),
            tables=[_name_of(t) for t in (tables or [])],
        )
        return WorkbookProxy(self, _keep_token_str(res["name"]))

    def list_workbooks(self) -> List[Dict[str, Any]]:
        return list(self.call("workbook.list").get("workbooks", []))

    def list_windows(self, window_type: Optional[str] = None) -> List[Dict[str, Any]]:
        res = self.call("app.list_windows", type=window_type)
        return list(res.get("windows", []))

    def window_info(
        self, name: Union[str, TableProxy, MatrixProxy, GraphProxy]
    ) -> Dict[str, Any]:
        return self.call("app.window_info", name=_name_of(name))

    def activate_window(
        self, name: Union[str, TableProxy, MatrixProxy, GraphProxy]
    ) -> Dict[str, Any]:
        return self.call("app.activate_window", name=_name_of(name))

    def rename_window(
        self,
        name: Optional[Union[str, TableProxy, MatrixProxy, GraphProxy]] = None,
        new_name: Optional[str] = None,
        *,
        old_name: Optional[Union[str, TableProxy, MatrixProxy, GraphProxy]] = None,
    ) -> Dict[str, Any]:
        target = name if name is not None else old_name
        if target is None or new_name is None:
            raise ValueError("Provide window 'name' (or 'old_name') and 'new_name'.")
        res = self.call("app.rename_window", name=_name_of(target), new_name=new_name)
        if isinstance(target, (TableProxy, MatrixProxy, GraphProxy)) and res.get("name"):
            target.name = _keep_token_str(res["name"])
            if self._active_batch is not None and target.name.startswith("$steps["):
                self._active_batch._register_proxy(target, target.name)
        return res

    def close_window(
        self, name: Union[str, TableProxy, MatrixProxy, GraphProxy]
    ) -> Dict[str, Any]:
        return self.call("app.close_window", name=_name_of(name))

    def clone_window(
        self,
        name: Union[str, TableProxy, MatrixProxy, GraphProxy],
        new_name: Optional[str] = None,
    ) -> Dict[str, Any]:
        return self.call("app.clone_window", name=_name_of(name), new_name=new_name)

    def set_language(
        self,
        language: Optional[str] = None,
        *,
        lang: Optional[str] = None,
    ) -> Dict[str, Any]:
        eff_lang = lang if lang is not None else language
        if eff_lang is None:
            raise ValueError("Provide target UI 'language' (e.g. 'ja' or 'en').")
        return self.call("app.set_language", language=str(eff_lang))

    def get_language(self) -> str:
        res = self.call("app.get_language")
        return str(res.get("language", ""))

    def set_recalc_mode(self, mode: str = "auto") -> Dict[str, Any]:
        return self.call("app.set_recalc_mode", mode=mode)

    def recalculate(self) -> Dict[str, Any]:
        return self.call("app.recalculate")

    def undo(
        self,
        window: Optional[Union[str, TableProxy, MatrixProxy, GraphProxy]] = None,
        *,
        graph: Optional[Union[str, GraphProxy]] = None,
        table: Optional[Union[str, TableProxy]] = None,
        matrix: Optional[Union[str, MatrixProxy]] = None,
    ) -> Dict[str, Any]:
        """Undo the last operation. One call of an SDK method is one step.

        With ``window`` / ``graph`` / ``table`` / ``matrix``: on that window's Undo stack.
        Without: the latest step the calls made, across the graphs' stacks and the project
        stack shared by tables and matrices; calls that change nothing, such as reads, do not
        count, and the active window does not decide it (``activate_window`` does). Repeated
        calls go back through the steps in the order they were made, from one graph to another
        (two graphs edited in turn are undone back through both). When no such step is left,
        the active window or the most recently modified stack is used.
        """
        win_name: Optional[str] = None
        if isinstance(window, GraphProxy) and graph is None:
            graph = window
        elif isinstance(window, TableProxy) and table is None:
            table = window
        elif isinstance(window, MatrixProxy) and matrix is None:
            matrix = window
        elif window is not None:
            win_name = _name_of(window)
        return self.call(
            "app.undo",
            window=win_name,
            graph=_name_of(graph),
            table=_name_of(table),
            matrix=_name_of(matrix),
        )

    def redo(
        self,
        window: Optional[Union[str, TableProxy, MatrixProxy, GraphProxy]] = None,
        *,
        graph: Optional[Union[str, GraphProxy]] = None,
        table: Optional[Union[str, TableProxy]] = None,
        matrix: Optional[Union[str, MatrixProxy]] = None,
    ) -> Dict[str, Any]:
        """Redo the last undone operation.

        With ``window`` / ``graph`` / ``table`` / ``matrix``: on that window's Undo stack.
        Without: the steps undone since the last new change, forward in the reverse order of
        the undos (as :meth:`undo`; a new change ends them, as in one Undo stack). When none is
        left, the stack the last call changed or undid, then the active window or the most
        recently modified stack is used.
        """
        win_name: Optional[str] = None
        if isinstance(window, GraphProxy) and graph is None:
            graph = window
        elif isinstance(window, TableProxy) and table is None:
            table = window
        elif isinstance(window, MatrixProxy) and matrix is None:
            matrix = window
        elif window is not None:
            win_name = _name_of(window)
        return self.call(
            "app.redo",
            window=win_name,
            graph=_name_of(graph),
            table=_name_of(table),
            matrix=_name_of(matrix),
        )

    def drop_columns(
        self,
        table: Optional[Union[str, TableProxy, GraphProxy]] = None,
        columns: Optional[Union[str, TableProxy, Sequence[Union[int, str]]]] = None,
        x_column: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        graph: Optional[Union[str, GraphProxy]] = None,
        layer: Optional[int] = None,
        right_y: bool = False,
        replace: bool = False,
        *,
        cols: Optional[Sequence[Union[int, str]]] = None,
    ) -> GraphProxy:
        # Support both (table, columns, ..., graph=g) and describe_api (graph, table, cols)
        if isinstance(table, GraphProxy) or (
            graph is None
            and isinstance(columns, (TableProxy, str))
            and (x_column is not None or cols is not None)
            and not isinstance(columns, (list, tuple))
        ):
            eff_graph: Optional[Union[str, GraphProxy]] = table  # type: ignore[assignment]
            eff_table: Union[str, TableProxy] = columns  # type: ignore[assignment]
            raw_cols = cols if cols is not None else x_column
            eff_x_col: Optional[Union[int, str]] = None
        else:
            eff_graph = graph
            eff_table = table  # type: ignore[assignment]
            raw_cols = cols if cols is not None else columns
            eff_x_col = x_column if isinstance(x_column, (int, str)) else None

        col_list = (
            [raw_cols]
            if isinstance(raw_cols, (str, int))
            else [c for c in (raw_cols or [])]
        )
        res = self.call(
            "graph.drop_columns",
            table=_name_of(eff_table),
            columns=col_list,
            x_column=(eff_x_col if eff_x_col is not None else ""),
            graph=(_name_of(eff_graph) if eff_graph is not None else ""),
            layer=(int(layer) if layer is not None else None),
            right_y=bool(right_y),
            replace=bool(replace),
        )
        g_name = res.get("graph") or res.get("name") or (_name_of(eff_graph) if eff_graph is not None else "")
        return GraphProxy(self, _keep_token_str(g_name))

    def set_focus_hud(self, enabled: Optional[bool] = True) -> Dict[str, Any]:
        return self.call("app.set_focus_hud", enabled=enabled)

    def get_focus_hud(self) -> bool:
        res = self.call("app.get_focus_hud")
        return bool(res.get("enabled", False))

    def set_workspace_mode(self, mode: str) -> Dict[str, Any]:
        return self.call("app.set_workspace_mode", mode=mode)

    def get_ui_style(self) -> Dict[str, Any]:
        """Return the active GUI style ('torigraph' or 'origin')."""
        return self.call("app.get_ui_style")

    def set_ui_style(self, style: str, *, persist: bool = False) -> Dict[str, Any]:
        """Switch GUI style live between 'torigraph' (Ribbon) and 'origin' / 'gui_1_0_0' (GUI 1.0.0)."""
        return self.call("app.set_ui_style", style=style, persist=bool(persist))

    def list_style_presets(self) -> List[Dict[str, Any]]:
        """List all built-in, personal, and shared graph style presets."""
        res = self.call("app.list_style_presets")
        return list(res.get("presets", []))

    def save_style_preset(
        self,
        id: Optional[str] = None,  # noqa: A002
        name: Optional[str] = None,
        *,
        page_width_mm: Optional[float] = None,
        page_height_mm: Optional[float] = None,
        keep_aspect_ratio: Optional[bool] = None,
        target_dpi: Optional[int] = None,
        margin_px: Optional[int] = None,
        frame_preset: Optional[int] = None,
        axis_line_width: Optional[int] = None,
        minor_tick_len: Optional[int] = None,
        major_tick_len: Optional[int] = None,
        font_family: Optional[str] = None,
        axis_title_pt: Optional[float] = None,
        tick_label_pt: Optional[float] = None,
        legend_pt: Optional[float] = None,
        bold_title: Optional[bool] = None,
        bold_tick: Optional[bool] = None,
        bold_legend: Optional[bool] = None,
        curve_width: Optional[float] = None,
        symbol_size: Optional[int] = None,
        legend_frame: Optional[int] = None,
        format_isij_unit_slash: Optional[bool] = None,
        large_slide_layout: Optional[bool] = None,
        slide_paste_percent: Optional[float] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Create or update a personal graph style preset (RPC ``app.save_style_preset``).

        Without ``id``, a personal preset with this ``name`` is updated. The result holds the
        ``id`` of the stored preset.
        """
        return self.call(
            "app.save_style_preset",
            id=id,
            name=name,
            page_width_mm=page_width_mm,
            page_height_mm=page_height_mm,
            keep_aspect_ratio=keep_aspect_ratio,
            target_dpi=target_dpi,
            margin_px=margin_px,
            frame_preset=frame_preset,
            axis_line_width=axis_line_width,
            minor_tick_len=minor_tick_len,
            major_tick_len=major_tick_len,
            font_family=font_family,
            axis_title_pt=axis_title_pt,
            tick_label_pt=tick_label_pt,
            legend_pt=legend_pt,
            bold_title=bold_title,
            bold_tick=bold_tick,
            bold_legend=bold_legend,
            curve_width=curve_width,
            symbol_size=symbol_size,
            legend_frame=legend_frame,
            format_isij_unit_slash=format_isij_unit_slash,
            large_slide_layout=large_slide_layout,
            slide_paste_percent=slide_paste_percent,
            **kwargs,
        )

    def delete_style_preset(
        self,
        id: str,  # noqa: A002
        *,
        reset: bool = False,
    ) -> Dict[str, Any]:
        """Delete a personal style preset, or pass ``reset=True`` to reset a built-in preset."""
        return self.call("app.delete_style_preset", id=id, reset=bool(reset))

    def check_updates(
        self,
        feed_url: Optional[str] = None,
        include_prerelease: bool = False,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "app.check_updates",
            feed_url=feed_url,
            include_prerelease=include_prerelease,
            **kwargs,
        )

    def list_actions(
        self,
        filter: Optional[str] = None,  # noqa: A002
        *,
        filter_text: Optional[str] = None,
    ) -> List[Dict[str, Any]]:
        eff_filter = filter_text if filter_text is not None else filter
        res = self.call("app.list_actions", filter=eff_filter)
        return list(res.get("actions", []))

    def trigger_action(
        self, name: str, checked: Optional[bool] = None, **kwargs: Any
    ) -> Dict[str, Any]:
        return self.call("app.trigger_action", name=name, checked=checked, **kwargs)

    # ------------------------------------------------------------------
    # 2 & 3. Table & Matrix Creation (with NumPy / Pandas / Polars Adapter)
    # ------------------------------------------------------------------
    def create_table(
        self,
        rows: Any = None,
        cols: Optional[int] = None,
        name: Optional[str] = None,
        *,
        col_names: Optional[Sequence[str]] = None,
        columns: Optional[Sequence[str]] = None,
        designations: Optional[Union[Sequence[str], Mapping[str, str]]] = None,
        data: Optional[Any] = None,
        units: Optional[Mapping[str, str]] = None,
        long_names: Optional[Mapping[str, str]] = None,
        comments: Optional[Mapping[str, str]] = None,
        include_index: Optional[bool] = None,
        **kwargs: Any,
    ) -> TableProxy:
        eff_col_names = col_names if col_names is not None else columns
        if isinstance(eff_col_names, Mapping):
            raise TypeError("'columns' takes column names; give the values as data={name: values}")

        rows_explicit = False
        if rows is None:
            rows = 30
        elif not isinstance(rows, (int, str)) or isinstance(rows, bool):
            # Allow passing DataFrame / ndarray / dict directly as first positional argument
            if _is_dataframe_like(rows) or isinstance(rows, Mapping) or _is_ndarray_like(rows):
                if data is not None:
                    raise ValueError("Specify tabular 'data' either positionally or via data=..., not both.")
                data = rows
                rows = 30
            else:
                rows_explicit = True
        elif isinstance(rows, str):
            if name is None:
                name = rows
            rows = 30
        else:
            rows_explicit = True

        coerced_payload: Optional[Dict[str, List[Any]]] = None
        inf_units: Dict[str, str] = {}
        inf_long_names: Dict[str, str] = {}
        inf_comments: Dict[str, str] = {}
        inf_desig: Dict[str, str] = {}

        if data is not None:
            (
                coerced_payload,
                ordered_cols,
                inf_units,
                inf_long_names,
                inf_comments,
                inf_desig,
            ) = _coerce_tabular_input(
                data, col_names=eff_col_names, include_index=include_index
            )
            eff_col_names = ordered_cols
            inferred_rows = max((len(v) for v in coerced_payload.values()), default=1)
            rows = max(int(rows), inferred_rows) if rows_explicit else max(1, inferred_rows)

        resolved_cols = (
            int(cols)
            if cols is not None
            else (max(1, len(eff_col_names)) if eff_col_names is not None else 2)
        )
        if eff_col_names is not None and resolved_cols > 0 and len(eff_col_names) > resolved_cols:
            resolved_cols = len(eff_col_names)

        eff_designations: Any = None
        if designations is not None:
            eff_designations = (
                dict(designations)
                if isinstance(designations, Mapping)
                else list(designations)
            )
        elif inf_desig:
            eff_designations = dict(inf_desig)

        # list/tuple designations ["X", "Y", "yErr"] apply to the columns in order; they
        # must reach table.set_data_dict as a {column: role} dict or the server resets
        # every column to X/Y.  Validated before the table is created.
        desig_order = (
            list(eff_col_names)
            if eff_col_names is not None
            else (list(coerced_payload.keys()) if coerced_payload is not None else [])
        )
        explicit_desig = _coerce_designations_mapping(
            designations, desig_order, total_cols=resolved_cols
        )

        res = self.call(
            "table.create",
            rows=int(rows),
            cols=resolved_cols,
            name=name,
            col_names=(list(eff_col_names) if eff_col_names is not None else None),
            designations=eff_designations,
            **kwargs,
        )
        tbl = TableProxy(self, res["name"])
        if coerced_payload:
            merged_units = {**inf_units, **(dict(units) if units is not None else {})} or None
            merged_long = {**inf_long_names, **(dict(long_names) if long_names is not None else {})} or None
            merged_comm = {**inf_comments, **(dict(comments) if comments is not None else {})} or None
            merged_desig = {**inf_desig, **explicit_desig} or None
            self.call(
                "table.set_data_dict",
                table=tbl.name,
                data=coerced_payload,
                column_order=list(eff_col_names) if eff_col_names is not None else list(coerced_payload.keys()),
                units=merged_units,
                long_names=merged_long,
                comments=merged_comm,
                designations=merged_desig,
            )
        elif units or long_names or comments:
            names_for_meta = list(eff_col_names) if eff_col_names is not None else []
            all_meta_cols = list(
                dict.fromkeys(
                    names_for_meta
                    + list((units or {}).keys())
                    + list((long_names or {}).keys())
                    + list((comments or {}).keys())
                )
            )
            for cname in all_meta_cols:
                tbl.set_meta(
                    cname,
                    units=(units or {}).get(cname),
                    long_name=(long_names or {}).get(cname),
                    comment=(comments or {}).get(cname),
                )
        return tbl

    def create_matrix(
        self,
        rows: Any = 32,
        cols: int = 32,
        name: Optional[str] = None,
        x_min: Optional[float] = 0.0,
        x_max: Optional[float] = 1.0,
        y_min: Optional[float] = 0.0,
        y_max: Optional[float] = 1.0,
        *,
        values: Optional[Any] = None,
        data: Optional[Any] = None,
        **kwargs: Any,
    ) -> MatrixProxy:
        grid_in = values if values is not None else data
        if not isinstance(rows, (int, str)) or isinstance(rows, bool):
            if _is_ndarray_like(rows) or _is_dataframe_like(rows) or isinstance(rows, (list, tuple)):
                grid_in = rows
                rows = 32

        if isinstance(rows, str):
            if name is None:
                name = rows
            rows = 32

        coerced_grid: Optional[List[List[Optional[float]]]] = None
        if grid_in is not None:
            coerced_grid = _coerce_2d_matrix(grid_in)
            if len(coerced_grid) > 0:
                rows = len(coerced_grid)
                cols = len(coerced_grid[0]) if len(coerced_grid[0]) > 0 else 1

        res = self.call(
            "matrix.create",
            rows=int(rows),
            cols=int(cols),
            name=name,
            x_min=(0.0 if x_min is None else x_min),
            x_max=(1.0 if x_max is None else x_max),
            y_min=(0.0 if y_min is None else y_min),
            y_max=(1.0 if y_max is None else y_max),
            **kwargs,
        )
        mat = MatrixProxy(self, res["name"])
        if coerced_grid is not None:
            self.call("matrix.set_data", matrix=mat.name, data=coerced_grid)
        return mat

    # ------------------------------------------------------------------
    # 4. 2D / 3D / Matrix / Specialty Plotting
    # ------------------------------------------------------------------
    def plot_xy(
        self,
        table: Optional[Any] = None,
        x_col: Optional[Any] = None,
        y_cols: Optional[Any] = None,
        y_err_col: Optional[Union[int, str]] = None,
        x_err_col: Optional[Union[int, str]] = None,
        style: str = "line_symbol",
        graph_name: Optional[str] = None,
        *,
        x: Optional[Any] = None,
        y: Optional[Any] = None,
        y_err: Optional[Any] = None,
        y_err_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        title: Optional[str] = None,
        xlabel: Optional[str] = None,
        ylabel: Optional[str] = None,
        xlim: Optional[Sequence[float]] = None,
        ylim: Optional[Sequence[float]] = None,
        color: Optional[str] = None,
        lw: Optional[float] = None,
        ls: Optional[str] = None,
        marker: Optional[str] = None,
        ms: Optional[int] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Create a 2D XY graph (RPC ``plot.xy``).

        Two ways to give the data:

        * Worksheet columns: ``plot_xy(table, x_col, y_cols)`` where ``table`` is a
          :class:`TableProxy`, a worksheet name, a ``pandas``/``polars`` DataFrame,
          a ``dict`` of columns or a 2-D array (DataFrame / dict / array are first
          copied into a new worksheet).  ``y_cols`` may be one column or a list.
        * Plain arrays: ``plot_xy(x=[...], y=[...])`` (or positionally
          ``plot_xy(x_values, y_values)``).  ``y`` may also be a list of arrays for
          several curves sharing ``x``; ``y_err`` gives error-bar values (one array,
          or one per curve).  A new worksheet is created for the arrays.

        Dates are stored as text, and text X values make a category axis with the points at
        1, 2, 3, ...; a ``UserWarning`` says so. For a time axis create the table first and call
        ``table.set_meta(x_col, mode="datetime")`` before plotting.

        Args:
            y_err_col, x_err_col, y_err_cols: error-bar columns (worksheet mode); a text
                column is an error.
            style: ``"line"``, ``"scatter"``, ``"line_symbol"`` (default), ``"spline"``,
                ``"vertical_bars"``, ``"horizontal_bars"``, ``"area"``,
                ``"vertical_steps"``, ``"horizontal_steps"``, ``"drop_lines"``.
            graph_name: name of the new graph window.
            title, xlabel, ylabel, xlim, ylim: graph title, axis titles and ranges.
            color, lw, ls, marker, ms: style of the new curves.
            **kwargs: further RPC parameters (``app.describe_api("plot.xy")``).

        Returns:
            :class:`GraphProxy` of the new graph.
        """
        if graph_name is None and "name" in kwargs:
            graph_name = kwargs.pop("name")
        kwargs.update(
            title=title, xlabel=xlabel, ylabel=ylabel, xlim=xlim, ylim=ylim,
            color=color, lw=lw, ls=ls, marker=marker, ms=ms,
        )

        # Plain-array mode.  Positional ``plot_xy(x_values, y_values)`` is kept for
        # compatibility; the second positional slot is named ``x_col`` for the
        # worksheet mode, so it is re-read here explicitly as the Y values.
        def _is_values(obj: Any) -> bool:
            return obj is not None and not isinstance(obj, (int, str, bool)) and (
                _is_1d_series_or_array(obj)
                or (_is_ndarray_like(obj) and int(obj.ndim) == 2)
                or isinstance(obj, (list, tuple))
            )

        array_mode = x is not None or y is not None
        table_is_flat_values = _is_1d_series_or_array(table) or (
            isinstance(table, (list, tuple))
            and len(table) > 0
            and not isinstance(table[0], (list, tuple))
        )
        if not array_mode and table_is_flat_values:
            if not _is_values(x_col):
                raise TypeError(
                    "plot_xy: X values were given without Y values. Use "
                    "plot_xy(x=[...], y=[...]) or plot_xy(table, x_col, y_cols)."
                )
            x, y = table, x_col
            table, x_col = None, None
            array_mode = True
        if array_mode:
            if table is not None or x_col is not None:
                raise TypeError(
                    "plot_xy: give either worksheet columns (table, x_col, y_cols) or "
                    "arrays (x=..., y=...), not both."
                )
            if y_cols is not None:
                raise TypeError(
                    "plot_xy: the third positional argument (y_cols) is not used with "
                    "array data; pass error bars as y_err=... and the style as style=..."
                )
            if x is None or y is None:
                raise TypeError("plot_xy: array mode needs both x=... and y=....")
            x_attrs = _extract_series_attrs(x)
            xn = x_attrs.get("name", "X")
            if _is_ndarray_like(y) and int(y.ndim) == 2:
                y_list = [y[:, i] for i in range(int(y.shape[1]))]
            elif isinstance(y, (list, tuple)) and len(y) > 0 and _is_values(y[0]):
                y_list = list(y)
            else:
                y_list = [y]
            if y_err is None:
                err_list: List[Any] = []
            elif isinstance(y_err, (list, tuple)) and len(y_err) > 0 and _is_values(y_err[0]):
                err_list = list(y_err)
            else:
                err_list = [y_err]
            if err_list and len(err_list) != len(y_list):
                raise ValueError(
                    f"plot_xy: {len(err_list)} y_err arrays for {len(y_list)} y arrays."
                )
            cols: Dict[str, Any] = {xn: x}
            designations: Dict[str, str] = {xn: "X"}
            y_names: List[str] = []
            err_names: List[str] = []
            for i, ys in enumerate(y_list):
                base = _extract_series_attrs(ys).get("name") or ("Y" if len(y_list) == 1 else f"Y{i + 1}")
                yn = base
                k = 2
                while yn in cols:
                    yn = f"{base}_{k}"
                    k += 1
                cols[yn] = ys
                designations[yn] = "Y"
                y_names.append(yn)
                if err_list:
                    en = f"{yn}_err"
                    while en in cols:
                        en += "_"
                    cols[en] = err_list[i]
                    designations[en] = "yErr"
                    err_names.append(en)
            tbl_auto = self.create_table(cols, designations=designations)
            eff_table_ref: Optional[str] = tbl_auto.name
            eff_x_col: Optional[Any] = xn
            eff_y_cols: Optional[Any] = y_names
            if err_names:
                y_err_cols = err_names
        elif _is_dataframe_like(table) or isinstance(table, Mapping) or _is_ndarray_like(table):
            tbl_auto = self.create_table(table)
            eff_table_ref = tbl_auto.name
            eff_x_col = x_col
            eff_y_cols = y_cols
        else:
            eff_table_ref = _name_of(table)
            eff_x_col = x_col
            eff_y_cols = y_cols

        norm_y_errs: Optional[List[Union[int, str]]] = (
            None
            if y_err_cols is None
            else ([y_err_cols] if isinstance(y_err_cols, (int, str)) else list(y_err_cols))
        )
        res = self.call(
            "plot.xy",
            table=eff_table_ref,
            x_col=eff_x_col,
            y_cols=eff_y_cols,
            y_err_col=y_err_col,
            y_err_cols=norm_y_errs,
            x_err_col=x_err_col,
            style=style,
            graph_name=graph_name,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_bars(
        self,
        table: Union[str, TableProxy, Any],
        x_col: Optional[Union[int, str]] = None,
        y_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        y_err_col: Optional[Union[int, str]] = None,
        *,
        y_err_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        horizontal: bool = False,
        stacked: bool = False,
        percent_100: bool = False,
        bar_gap: Optional[int] = None,
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Create a single, grouped, stacked, or 100%-normalized categorical/numeric bar chart."""
        if stacked or percent_100:
            norm_y: Optional[Sequence[Union[int, str]]] = (
                None
                if y_cols is None
                else ([y_cols] if isinstance(y_cols, (int, str)) else list(y_cols))
            )
            return self.plot_stacked_bars(
                table,
                x_col=x_col,
                y_cols=norm_y,
                horizontal=horizontal,
                bar_gap=(25 if bar_gap is None else int(bar_gap)),
                graph_name=graph_name,
                percent_100=percent_100,
                y_err_col=y_err_col,
                y_err_cols=y_err_cols,
                **kwargs,
            )
        bar_style = "horizontal_bars" if horizontal else "vertical_bars"
        return self.plot_xy(
            table,
            x_col=x_col,
            y_cols=y_cols,
            y_err_col=y_err_col,
            y_err_cols=y_err_cols,
            style=bar_style,
            bar_gap=bar_gap,
            graph_name=graph_name,
            **kwargs,
        )

    def plot_stacked_bars(
        self,
        table: Union[str, TableProxy, Any],
        x_col: Optional[Union[int, str]] = None,
        y_cols: Optional[Sequence[Union[int, str]]] = None,
        horizontal: bool = False,
        bar_gap: int = 25,
        graph_name: Optional[str] = None,
        *,
        percent_100: bool = False,
        y_err_col: Optional[Union[int, str]] = None,
        y_err_cols: Optional[Union[int, str, Sequence[Optional[Union[int, str]]]]] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Create a stacked bar chart, vertical or horizontal.

        ``percent_100=True`` draws the shares on an axis of exactly 0 to 100 % and puts the
        legend outside the frame.  Without it, a legend that would take too much of the graph
        goes there as well.  ``legend=False`` hides the legend.

        ``y_err_cols`` has one error column (or ``None``) per series, ``y_err_col`` one for all.
        The error bars stand at the end of the part of their series; with ``percent_100`` they are
        scaled like the values.
        """
        tbl_ref = self._ensure_table_ref(table)
        res = self.call(
            "plot.stacked_bars",
            table=tbl_ref,
            x_col=x_col,
            y_cols=(
                [y_cols]
                if isinstance(y_cols, (int, str))
                else (list(y_cols) if y_cols is not None else None)
            ),
            horizontal=bool(horizontal),
            percent_100=bool(percent_100),
            bar_gap=bar_gap,
            graph_name=graph_name,
            y_err_col=y_err_col,
            y_err_cols=[y_err_cols] if isinstance(y_err_cols, (int, str)) else y_err_cols,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_polar(
        self,
        table: Union[str, TableProxy, Any],
        theta_col: Union[int, str] = 0,
        r_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        *,
        theta_in_radians: bool = False,
        degrees: Optional[bool] = None,
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Create a 2D polar / radar coordinate plot (`plot.polar`)."""
        tbl_ref = self._ensure_table_ref(table)
        in_rad = (not bool(degrees)) if degrees is not None else bool(theta_in_radians)
        norm_r: Optional[List[Union[int, str]]] = None
        if r_cols is not None:
            norm_r = [r_cols] if isinstance(r_cols, (int, str)) else list(r_cols)
        res = self.call(
            "plot.polar",
            table=tbl_ref,
            theta_col=theta_col,
            r_cols=norm_r,
            theta_in_radians=in_rad,
            graph_name=graph_name,
            **kwargs,
        )
        return GraphProxy(self, res["name"])

    def plot_double_y(
        self,
        table: Union[str, TableProxy, Any],
        x_col: Optional[Union[int, str]] = None,
        y1_col: Optional[Union[int, str]] = None,
        y2_col: Optional[Union[int, str]] = None,
        graph_name: Optional[str] = None,
        *,
        y_left_col: Optional[Union[int, str]] = None,
        y_right_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = self._ensure_table_ref(table)
        eff_y1 = y1_col if y1_col is not None else y_left_col
        eff_y2 = y2_col if y2_col is not None else y_right_col
        res = self.call(
            "plot.double_y",
            table=tbl_ref,
            x_col=x_col,
            y1_col=eff_y1,
            y2_col=eff_y2,
            graph_name=graph_name,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_waterfall(
        self,
        table: Union[str, TableProxy, Any],
        x_col: Optional[Union[int, str]] = None,
        y_cols: Optional[Sequence[Union[int, str]]] = None,
        y_offset_pct: float = 15.0,
        x_offset_pct: float = 0.0,
        normalize: bool = False,
        graph_name: Optional[str] = None,
        *,
        offset_x: Optional[float] = None,
        offset_y: Optional[float] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = self._ensure_table_ref(table)
        eff_x_off = offset_x if offset_x is not None else x_offset_pct
        eff_y_off = offset_y if offset_y is not None else y_offset_pct
        res = self.call(
            "plot.waterfall",
            table=tbl_ref,
            x_col=x_col,
            y_cols=y_cols,
            y_offset_pct=eff_y_off,
            x_offset_pct=eff_x_off,
            normalize=normalize,
            graph_name=graph_name,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_histogram(
        self,
        table: Union[str, TableProxy, Any],
        cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        graph_name: Optional[str] = None,
        *,
        stacked: Optional[bool] = None,
        bins: Optional[int] = None,
        bin_size: Optional[float] = None,
        bin_min: Optional[float] = None,
        bin_max: Optional[float] = None,
        overlay_pdf: Optional[Union[bool, str]] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = (
            self._ensure_samples_ref(table) if cols is None else self._ensure_table_ref(table)
        )
        key = "cols" if isinstance(cols, (list, tuple)) else "col"
        params: Dict[str, Any] = {"table": tbl_ref, **kwargs}
        if graph_name is not None:
            params["graph_name"] = graph_name
        if cols is not None:
            params[key] = cols
        if stacked is not None:
            params["stacked"] = stacked
        if bins is not None:
            params["bins"] = bins
        if bin_size is not None:
            params["bin_size"] = bin_size
        if bin_min is not None:
            params["bin_min"] = bin_min
        if bin_max is not None:
            params["bin_max"] = bin_max
        if overlay_pdf is not None:
            params["overlay_pdf"] = overlay_pdf
        res = self.call("plot.histogram", params)
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_box(
        self,
        table: Union[str, TableProxy, Any],
        cols: Optional[Sequence[Union[int, str]]] = None,
        graph_name: Optional[str] = None,
        *,
        notched: Optional[bool] = None,
        whisker_mode: Optional[str] = None,
        show_points: Optional[bool] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = (
            self._ensure_samples_ref(table) if cols is None else self._ensure_table_ref(table)
        )
        res = self.call(
            "plot.box",
            table=tbl_ref,
            cols=cols,
            notched=notched,
            whisker_mode=whisker_mode,
            show_points=show_points,
            graph_name=graph_name,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_violin(
        self,
        table: Union[str, TableProxy, Any],
        cols: Optional[Sequence[Union[int, str]]] = None,
        show_points: bool = True,
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = (
            self._ensure_samples_ref(table) if cols is None else self._ensure_table_ref(table)
        )
        res = self.call(
            "plot.violin",
            table=tbl_ref,
            cols=cols,
            show_points=show_points,
            graph_name=graph_name,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_pareto(
        self,
        table: Union[str, TableProxy, Any],
        col: Optional[Union[int, str]] = None,
        value_col: Optional[Union[int, str]] = None,
        *,
        category_col: Optional[Union[int, str]] = None,
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = self._ensure_table_ref(table)
        if value_col is not None:
            eff_cat = category_col if category_col is not None else col
            eff_val: Optional[Union[int, str]] = value_col
        else:
            eff_cat = category_col
            eff_val = col
        res = self.call(
            "plot.pareto",
            table=tbl_ref,
            col=eff_val,
            value_col=eff_val,
            category_col=eff_cat,
            graph_name=graph_name,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_qq(
        self,
        table: Union[str, TableProxy, Any],
        col: Optional[Union[int, str]] = None,
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = self._ensure_table_ref(table)
        res = self.call(
            "plot.qq",
            table=tbl_ref,
            col=col,
            graph_name=graph_name,
            **kwargs,
        )
        return GraphProxy(self, res["name"])

    def plot_pie(
        self,
        table: Union[str, TableProxy, Any],
        col: Optional[Union[int, str]] = None,
        graph_name: Optional[str] = None,
        *,
        label_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = self._ensure_table_ref(table)
        res = self.call(
            "plot.pie",
            table=tbl_ref,
            col=col,
            label_col=label_col,
            graph_name=graph_name,
            **kwargs,
        )
        return GraphProxy(self, res["name"])

    def plot_vectors(
        self,
        table: Union[str, TableProxy, Any],
        cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        y_col: Optional[Union[int, str]] = None,
        u_col: Optional[Union[int, str]] = None,
        v_col: Optional[Union[int, str]] = None,
        *,
        x_col: Optional[Union[int, str]] = None,
        mode: str = "xyxy",
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = self._ensure_table_ref(table)
        eff_mode = mode
        resolved_cols: Optional[List[Union[int, str]]] = None
        if isinstance(cols, (list, tuple)):
            resolved_cols = list(cols)
            if isinstance(y_col, str) and u_col is None and v_col is None and y_col.lower() in ("xyxy", "xyam"):
                eff_mode = y_col
        elif cols is not None and y_col is not None and u_col is not None and v_col is not None:
            resolved_cols = [cols, y_col, u_col, v_col]
        elif x_col is not None and y_col is not None and u_col is not None and v_col is not None:
            resolved_cols = [x_col, y_col, u_col, v_col]

        res = self.call(
            "plot.vectors",
            table=tbl_ref,
            cols=resolved_cols,
            mode=eff_mode,
            graph_name=graph_name,
            **kwargs,
        )
        return GraphProxy(self, res["name"])

    def plot_ternary(
        self,
        table: Union[str, TableProxy, Any],
        a_col: Union[int, str] = 0,
        b_col: Union[int, str] = 1,
        c_col: Union[int, str] = 2,
        *,
        cols: Optional[Sequence[Union[int, str]]] = None,
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        tbl_ref = self._ensure_table_ref(table)
        chosen_cols = list(cols) if cols is not None else [a_col, b_col, c_col]
        res = self.call(
            "plot.ternary",
            table=tbl_ref,
            cols=chosen_cols,
            graph_name=graph_name,
            **kwargs,
        )
        return GraphProxy(self, res["name"])

    def plot_function(
        self,
        formula: Union[str, Sequence[str]],
        x_min: float = 0.0,
        x_max: float = 10.0,
        points: int = 200,
        graph_name: Optional[str] = None,
        *,
        type: Optional[str] = None,  # noqa: A002
        variable: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        res = self.call(
            "plot.function",
            formula=(list(formula) if isinstance(formula, (list, tuple)) else formula),
            x_min=x_min,
            x_max=x_max,
            points=points,
            type=type,
            variable=variable,
            graph_name=graph_name,
            **kwargs,
        )
        return GraphProxy(self, res["name"])

    def plot_matrix(
        self,
        matrix: Any,
        style: str = "colormap",
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Heat map, contour map or grayscale image of a matrix (RPC ``plot.matrix``).

        ``matrix`` is a :class:`MatrixProxy`, a matrix name, or a 2D array / nested list /
        DataFrame, which is first copied into a new matrix.
        """
        if not isinstance(matrix, (str, MatrixProxy, BatchStepRef)) and (
            _is_ndarray_like(matrix) or _is_dataframe_like(matrix) or isinstance(matrix, (list, tuple))
        ):
            matrix = self.create_matrix(matrix)
        res = self.call(
            "plot.matrix",
            matrix=_name_of(matrix),
            style=style,
            graph_name=graph_name,
            **kwargs,
        )
        return GraphProxy(self, res["name"])

    def plot_heatmap(
        self,
        matrix: Any,
        style: str = "colormap",
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        return self.plot_matrix(matrix, style=style, graph_name=graph_name, **kwargs)

    def plot_3d_matrix(
        self,
        matrix: Union[str, MatrixProxy],
        style: str = "surface",
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        res = self.call(
            "plot.3d_matrix",
            matrix=_name_of(matrix),
            style=style,
            graph_name=graph_name,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_3d_xyz(
        self,
        table: Union[str, TableProxy, Any],
        x_col: Union[int, str] = 0,
        y_col: Union[int, str] = 1,
        z_col: Union[int, str] = 2,
        style: str = "scatter",
        graph_name: Optional[str] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Create a 3D plot of three worksheet columns.

        ``style`` is ``scatter``, ``trajectory``, ``bars`` or ``ribbon``. A ribbon is a band of
        constant width that shows ``z_col`` against ``x_col``; ``y_col`` is not used, and a
        ``UserWarning`` says so when that column has varying data.
        """
        tbl_ref = self._ensure_table_ref(table)
        res = self.call(
            "plot.3d_xyz",
            table=tbl_ref,
            x_col=x_col,
            y_col=y_col,
            z_col=z_col,
            style=style,
            graph_name=graph_name,
            **kwargs,
        )
        _emit_warnings(res)
        return GraphProxy(self, res["name"])

    def plot_3d_function(
        self,
        formula: str,
        x_min: float = -5.0,
        x_max: float = 5.0,
        y_min: float = -5.0,
        y_max: float = 5.0,
        graph_name: Optional[str] = None,
        *,
        z_min: Optional[float] = None,
        z_max: Optional[float] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Create a 3D surface ``z = f(x, y)`` over ``[x_min, x_max] x [y_min, y_max]``.

        ``z_min`` / ``z_max`` set the Z range; the surface is clipped there. A bound left at
        ``None`` is the range of the function on the surface grid (widened a little when the
        function is constant), so e.g. ``50*x*y`` on ``[0, 1]^2`` gets Z ``0..50`` instead of
        being cut flat.
        """
        res = self.call(
            "plot.3d_function",
            formula=formula,
            x_min=x_min,
            x_max=x_max,
            y_min=y_min,
            y_max=y_max,
            z_min=z_min,
            z_max=z_max,
            graph_name=graph_name,
            **kwargs,
        )
        return GraphProxy(self, res["name"])

    # ------------------------------------------------------------------
    # 5. Graph Layout, Code Export & PowerPoint Native OLE Deck (`to_pptx`)
    # ------------------------------------------------------------------
    def auto_layout(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        *,
        pad_fraction: float = 0.05,
        allow_outside_legend: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "graph.auto_layout",
            graph=_name_of(graph),
            pad_fraction=float(pad_fraction),
            allow_outside_legend=bool(allow_outside_legend),
            **kwargs,
        )

    fix_layout = _deprecated_alias("auto_layout", "fix_layout")

    def set_category_labels(
        self,
        graph: Union[str, GraphProxy],
        axis_or_labels: Union[str, Sequence[Any]] = "x",
        labels: Optional[Sequence[Any]] = None,
        *,
        layer: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return GraphProxy(self, str(_name_of(graph))).set_category_labels(
            axis_or_labels, labels, layer=layer, **kwargs
        )

    def export_ole(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        emf_path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        dpi: int = 300,
        include_base64: Optional[bool] = None,
        skip_project_stream: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "graph.export_ole",
            graph=_name_of(graph),
            emf_path=_abs_path(emf_path),
            dpi=int(dpi),
            include_base64=include_base64,
            skip_project_stream=skip_project_stream,
            **kwargs,
        )

    def to_python(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        output_path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        standalone: bool = True,
        embed_data: str = "inline",
        path: Optional[Union[str, os.PathLike[str]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        out_p = output_path if output_path is not None else path
        out_str = _abs_path(out_p)
        res = self.call(
            "graph.to_python",
            graph=_name_of(graph),
            standalone=bool(standalone),
            embed_data=str(embed_data),
            output_path=out_str,
            **kwargs,
        )
        script_txt = str(res.get("script") or res.get("code") or "")
        if out_str and script_txt and not os.path.isfile(out_str):
            Path(out_str).parent.mkdir(parents=True, exist_ok=True)
            Path(out_str).write_text(script_txt, encoding="utf-8")
        return res

    def to_python_script(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        output_path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        standalone: bool = True,
        embed_data: str = "inline",
        path: Optional[Union[str, os.PathLike[str]]] = None,
        **kwargs: Any,
    ) -> str:
        res = self.to_python(
            graph=graph,
            output_path=output_path,
            standalone=standalone,
            embed_data=embed_data,
            path=path,
            **kwargs,
        )
        return str(res.get("script") or res.get("code") or "")

    export_python_script = _deprecated_alias("to_python_script", "export_python_script")

    def to_pptx(
        self,
        path: Union[str, os.PathLike[str]],
        graphs: Optional[Union[str, GraphProxy, Sequence[Union[str, GraphProxy]]]] = None,
        *,
        per_slide: int = 1,
        deck: Optional[Union[str, os.PathLike[str]]] = None,
        slide: Optional[int] = None,
        box: Optional[Union[Sequence[float], Sequence[Sequence[float]]]] = None,
        replace: Optional[Union[bool, str, Sequence[Any], Mapping[str, Any]]] = None,
        dpi: int = 300,
        overwrite: bool = False,
        titles: Optional[Union[str, Sequence[str]]] = None,
        preset: Optional[str] = None,
        widescreen: bool = True,
        scale: Optional[Union[float, int, str]] = None,
        embed_scope: str = "graph",
        allow_whole_project: bool = False,
    ) -> Dict[str, Any]:
        """Export graphs into a PowerPoint ``.pptx`` deck as editable native ``ToriGraph.Graph.1`` OLE objects.

        ``scale`` (e.g. ``1.4`` or ``"140%"``) places each graph at its natural size x scale;
        the result reports ``effective_scale`` and the effective axis-title / tick-label pt of
        every placement. ``embed_scope="graph"`` (default) embeds only the graph and the tables
        it plots; ``"project"`` embeds the whole project. Unless ``allow_whole_project=True``,
        failing to obtain a per-graph project raises :class:`ToriGraphError` instead of silently
        embedding the whole project. An existing ``path`` is never overwritten unless
        ``overwrite=True``.

        Uses OpenXML (``python-pptx``) + Win32 ``ole32.dll`` ``StgCreateDocfile`` with zero COM
        process activation (``POWERPNT.EXE`` is never spawned or touched) and zero clipboard use.
        """
        from .pptx import export_graphs_to_pptx

        return export_graphs_to_pptx(
            self,
            path=path,
            graphs=graphs,
            per_slide=per_slide,
            deck=deck,
            slide=slide,
            box=box,
            replace=replace,
            dpi=dpi,
            overwrite=overwrite,
            titles=titles,
            preset=preset,
            widescreen=widescreen,
            scale=scale,
            embed_scope=embed_scope,
            allow_whole_project=allow_whole_project,
        )

    # ------------------------------------------------------------------
    # 6. Curve Fitting & Peak Analysis
    # ------------------------------------------------------------------
    def list_fit_models(self, category: Optional[str] = None) -> List[Dict[str, Any]]:
        res = self.call("analysis.list_fit_models", category=category)
        return list(res.get("models", []))

    def fit_linear(
        self,
        *,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        table: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_col: Optional[Union[int, str]] = None,
        x_min: Optional[float] = None,
        x_max: Optional[float] = None,
        plot_curve: Optional[bool] = None,
        fit_label: Optional[str] = None,
        weighting: Optional[str] = None,
        scale_errors: Optional[bool] = None,
        apparent: Optional[bool] = None,
        weight_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Straight-line least-squares fit ``y = a + b x`` (RPC ``analysis.fit_linear``).

        Give the data either as a plotted curve (``graph`` + optional ``curve`` index or
        title; the active graph when omitted) or as worksheet columns (``table`` +
        ``x_col`` + ``y_col``; a graph is created when needed).

        Args:
            x_min, x_max: fit only the points with ``x_min <= x <= x_max``; a side that is
                not given is the end of the data.
            plot_curve: draw the fitted line on the graph (default ``True``).
            fit_label: name of the fit curve / result entry.
            weighting: how the points are weighted. Not given: ``"instrumental"``
                (1/sigma^2 from the curve's Y error bars) when the fitted curve has Y error
                bars, otherwise ``"none"`` (unweighted). An explicit value always applies
                (``"none"`` fits unweighted even with error bars); one of ``"none"``,
                ``"instrumental"``, ``"direct"``, ``"statistical"``, ``"proportional"``,
                ``"variance"`` or ``"dataset"`` (an unknown value is an invalid-params error).
            weight_col: the column for ``"dataset"`` / ``"direct"`` / ``"variance"`` (and,
                optionally, the error column for ``"instrumental"``). Needs ``weighting``.
            scale_errors: scale the parameter standard errors by sqrt(reduced chi^2). Not
                given: ``False`` for a weighted fit (errors from the weights alone, like
                ``scipy.optimize.curve_fit(..., absolute_sigma=True)``). An unweighted fit is
                always scaled, whatever this says.
            apparent: report the "apparent" fit statistics.
            **kwargs: further RPC parameters (see ``app.describe_api("analysis.fit_linear")``).

        Returns:
            dict with ``slope``, ``intercept``, ``slope_se``, ``intercept_se``, ``r2``,
            ``adj_r2``, ``pearson_r``, ``p_value``, ``n`` (points used), ``notes`` (tells
            when points were left out), ``weighting`` (the weighting actually used, e.g. ``"instrumental"`` when error bars
            were picked up on their own) and ``errors_scaled`` (whether the standard errors
            were scaled by sqrt(reduced chi^2)).
        """
        return self.call(
            "analysis.fit_linear",
            graph=_name_of(graph),
            curve=curve,
            table=_name_of(table),
            x_col=x_col,
            y_col=y_col,
            x_min=x_min,
            x_max=x_max,
            plot_curve=plot_curve,
            fit_label=fit_label,
            weighting=weighting,
            scale_errors=scale_errors,
            apparent=apparent,
            weight_col=weight_col,
            **kwargs,
        )

    def fit_york(
        self,
        table: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_col: Optional[Union[int, str]] = None,
        x_err_col: Optional[Union[int, str]] = None,
        y_err_col: Optional[Union[int, str]] = None,
        *,
        graph: Optional[Union[str, GraphProxy]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "analysis.fit_york",
            table=_name_of(table),
            x_col=x_col,
            y_col=y_col,
            x_err_col=x_err_col,
            y_err_col=y_err_col,
            graph=_name_of(graph),
            **kwargs,
        )

    def fit_polynomial(
        self,
        order: int = 2,
        *,
        weighting: Optional[str] = None,
        weight_col: Optional[Union[int, str]] = None,
        scale_errors: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Polynomial least-squares fit of degree ``order`` (RPC ``analysis.fit_polynomial``).

        Give the data as for :meth:`fit_linear` (``graph`` / ``curve`` or ``table`` /
        ``x_col`` / ``y_col`` in ``kwargs``).

        Args:
            order: polynomial degree, 1..9 (default 2).
            weighting: how the points are weighted. Not given: ``"instrumental"``
                (1/sigma^2 from the curve's Y error bars) when the fitted curve has Y error
                bars, otherwise ``"none"`` (unweighted). An explicit value always applies
                (``"none"`` fits unweighted even with error bars); one of ``"none"``,
                ``"instrumental"``, ``"direct"``, ``"statistical"``, ``"proportional"``,
                ``"variance"`` or ``"dataset"`` (an unknown value is an invalid-params error).
            weight_col: the column for ``"dataset"`` / ``"direct"`` / ``"variance"`` (and,
                optionally, the error column for ``"instrumental"``). Needs ``weighting``.
            scale_errors: scale the parameter standard errors by sqrt(reduced chi^2). Not
                given: ``False`` for a weighted fit (errors from the weights alone, like
                ``scipy.optimize.curve_fit(..., absolute_sigma=True)``). An unweighted fit is
                always scaled, whatever this says.
            **kwargs: further RPC parameters (``app.describe_api("analysis.fit_polynomial")``),
                e.g. ``show_legend=True`` to put a text box with the equation on the graph.

        Returns:
            dict with ``params`` (coefficients a0, a1, ...), ``errors``, ``param_names``,
            ``r2``, ``adj_r2``, ``chi2_dof``, ``aic``, ``aicc``, ``bic``, ``notes`` (tells when
            points were left out), ``weighting`` (the weighting actually used, e.g. ``"instrumental"`` when error bars
            were picked up on their own) and ``errors_scaled`` (whether the standard errors
            were scaled by sqrt(reduced chi^2)).
        """
        return self.call(
            "analysis.fit_polynomial",
            order=order,
            weighting=weighting,
            weight_col=weight_col,
            scale_errors=scale_errors,
            **kwargs,
        )

    def fit_nonlinear(
        self,
        model: Optional[str] = None,
        *,
        formula: Optional[str] = None,
        param_names: Optional[Sequence[str]] = None,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        table: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_col: Optional[Union[int, str]] = None,
        init_params: Optional[Mapping[str, float]] = None,
        bounds: Optional[Mapping[str, Sequence[Optional[float]]]] = None,
        fixed: Optional[Union[str, Sequence[Any], Mapping[str, bool]]] = None,
        x_min: Optional[float] = None,
        x_max: Optional[float] = None,
        max_iter: Optional[int] = None,
        tolerance: Optional[float] = None,
        points: Optional[int] = None,
        weighting: Optional[str] = None,
        weight_col: Optional[Union[int, str]] = None,
        scale_errors: Optional[bool] = None,
        algorithm: Optional[str] = None,
        conf_band: Optional[bool] = None,
        plot_curve: Optional[bool] = None,
        fit_label: Optional[str] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Nonlinear least-squares fit (RPC ``analysis.fit_nonlinear``).

        Give exactly one of ``model`` (built-in: ``"Gauss"``, ``"GaussAmp"``,
        ``"Lorentz"``, ``"PseudoVoigt1"``, ``"Boltzmann"``, ``"Arrhenius"``,
        ``"Hollomon"``, ``"Voce"``, ...; ``app.list_fit_models()`` lists them) or
        ``formula`` (muParser expression in ``x``, e.g. ``"a*exp(-x/t)+c"``, with
        ``param_names``, which is then required).

        Args:
            graph, curve: plotted curve to fit (active graph when omitted).
            table, x_col, y_col: fit worksheet columns instead of a plotted curve.
            init_params: initial values ``{"a": 1.0, ...}``.
            bounds: ``{"a": [lower, upper], ...}`` (``None`` for an open side).
            fixed: names of parameters held at their initial value, or ``{name: True}``; the
                value itself goes into ``init_params``.
            x_min, x_max: fit range in x; a side that is not given is the end of the data.
            max_iter: iteration limit (default 1000); tolerance: default 1e-7.
            points: number of points of the drawn fit curve (default 100); more are used where
                a feature of the fitted function, such as a narrow peak, needs them.
            weighting: how the points are weighted. Not given: ``"instrumental"``
                (1/sigma^2 from the curve's Y error bars) when the fitted curve has Y error
                bars, otherwise ``"none"`` (unweighted). An explicit value always applies
                (``"none"`` fits unweighted even with error bars); one of ``"none"``,
                ``"instrumental"``, ``"direct"``, ``"statistical"``, ``"proportional"``,
                ``"variance"`` or ``"dataset"`` (an unknown value is an invalid-params error).
            weight_col: the column for ``"dataset"`` / ``"direct"`` / ``"variance"`` (and,
                optionally, the error column for ``"instrumental"``). Needs ``weighting``.
            scale_errors: scale the parameter standard errors by sqrt(reduced chi^2). Not
                given: ``False`` for a weighted fit (errors from the weights alone, like
                ``scipy.optimize.curve_fit(..., absolute_sigma=True)``). An unweighted fit is
                always scaled, whatever this says.
            algorithm: Levenberg-Marquardt (default), ``"lm_unscaled"`` or ``"simplex"``.
            conf_band: also draw the confidence band.
            plot_curve: draw the fitted curve (default ``True``).
            **kwargs: further RPC parameters (``app.describe_api("analysis.fit_nonlinear")``).

        Returns:
            dict with ``params`` / ``param_names`` / ``param_values``, ``errors``, ``chi2``,
            ``chi2_dof``, ``r2``, ``adj_r2``, ``aic``, ``bic``, ``converged``,
            ``convergence_message``, ``weighting`` (the weighting actually used, e.g.
            ``"instrumental"`` when error bars were picked up on their own) and
            ``errors_scaled`` (whether the standard errors were scaled by sqrt(reduced chi^2));
            statistics that are not defined (e.g. ``adj_r2`` without residual degrees of
            freedom) are ``None``. If the data do not determine a parameter, its error is ``None``,
            ``converged`` and ``ok`` are ``False`` and ``convergence_message`` names it. Also ``notes``
            when there is something to report (e.g. a parameter that ended on its bound). Unknown
            parameter names in ``init_params`` / ``bounds`` / ``fixed`` raise an invalid-params error.
        """
        eff_fixed: Optional[Union[List[Any], Dict[str, Any]]] = None
        if fixed is not None:
            if isinstance(fixed, Mapping):
                eff_fixed = {str(k): v for k, v in fixed.items()}
            elif isinstance(fixed, str):
                eff_fixed = [fixed]
            else:
                eff_fixed = list(fixed)
        return self.call(
            "analysis.fit_nonlinear",
            model=model,
            formula=formula,
            param_names=(list(param_names) if param_names is not None else None),
            graph=_name_of(graph),
            curve=curve,
            table=_name_of(table),
            x_col=x_col,
            y_col=y_col,
            init_params=init_params,
            bounds=bounds,
            fixed=eff_fixed,
            x_min=x_min,
            x_max=x_max,
            max_iter=max_iter,
            tolerance=tolerance,
            points=points,
            weighting=weighting,
            weight_col=weight_col,
            scale_errors=scale_errors,
            algorithm=algorithm,
            conf_band=conf_band,
            plot_curve=plot_curve,
            fit_label=fit_label,
            **kwargs,
        )

    def fit_global(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("analysis.fit_global", **kwargs)

    def fit_piecewise(self, segments: int = 2, **kwargs: Any) -> Dict[str, Any]:
        return self.call("analysis.fit_piecewise", segments=segments, **kwargs)

    def fit_robust(self, method: str = "bisquare", **kwargs: Any) -> Dict[str, Any]:
        return self.call("analysis.fit_robust", method=method, **kwargs)

    def fit_quantile(self, tau: float = 0.5, **kwargs: Any) -> Dict[str, Any]:
        return self.call("analysis.fit_quantile", tau=tau, **kwargs)

    def fit_logistic(
        self,
        table: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_col: Optional[Union[int, str]] = None,
        *,
        x_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        eff_x_cols = (
            _coerce_col_list(x_cols)
            if x_cols is not None
            else ([x_col] if x_col is not None else None)
        )
        return self.call(
            "analysis.fit_logistic",
            table=_name_of(table),
            x_col=x_col,
            x_cols=eff_x_cols,
            y_col=y_col,
            **kwargs,
        )

    def fit_mlr(
        self,
        table: Optional[Union[str, TableProxy]] = None,
        x_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        y_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "analysis.fit_mlr",
            table=_name_of(table),
            x_cols=_coerce_col_list(x_cols),
            y_col=y_col,
            **kwargs,
        )

    def fit_implicit_odr(
        self,
        shape: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_col: Optional[Union[int, str]] = None,
        *,
        table: Optional[Union[str, TableProxy]] = None,
        model: Optional[str] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        # Support both (shape="ellipse", graph=...) and (table, x_col, y_col, *, model="circle")
        eff_table = table
        eff_shape: Optional[str] = None
        if isinstance(shape, TableProxy) or (x_col is not None and y_col is not None and table is None):
            eff_table = shape
        elif isinstance(shape, str):
            eff_shape = shape
        chosen_model = (
            model
            if model is not None
            else (
                eff_shape
                if eff_shape is not None
                else ("custom" if kwargs.get("formula") else "circle")
            )
        )
        return self.call(
            "analysis.fit_implicit_odr",
            table=_name_of(eff_table),
            x_col=x_col,
            y_col=y_col,
            model=chosen_model,
            **kwargs,
        )

    def fit_surface_3d(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("analysis.fit_surface_3d", **kwargs)

    def compare_models(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("analysis.compare_models", **kwargs)

    def compare_datasets(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("analysis.compare_datasets", **kwargs)

    def analyze_peaks(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("analysis.analyze_peaks", **kwargs)

    def batch_peaks(
        self,
        table: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        res = self.call(
            "analysis.batch_peaks",
            table=_name_of(table),
            x_col=x_col,
            y_cols=_coerce_col_list(y_cols),
            **kwargs,
        )
        _emit_warnings(res)
        return res

    # ------------------------------------------------------------------
    # 7. Gadgets, Signal Processing, Curve Math, MatSci, Statistics & Digitizer
    # ------------------------------------------------------------------
    def attach_gadget(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        gadget_type: Optional[str] = None,
        *,
        type: Optional[str] = None,  # noqa: A002
        **kwargs: Any,
    ) -> Dict[str, Any]:
        eff_type = type if type is not None else (gadget_type if gadget_type is not None else "roi_stats")
        return self.call("gadget.attach", graph=_name_of(graph), type=eff_type, **kwargs)

    def set_gadget_roi(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call("gadget.set_roi", graph=_name_of(graph), **kwargs)

    def query_gadget(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call("gadget.query", graph=_name_of(graph), **kwargs)

    def clear_gadgets(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call("gadget.clear", graph=_name_of(graph), **kwargs)

    clear_gadget = _deprecated_alias("clear_gadgets", "clear_gadget")

    def smooth(
        self,
        method: str = "savgol",
        *,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        table: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_col: Optional[Union[int, str]] = None,
        window: Optional[int] = None,
        poly_order: Optional[int] = None,
        span: Optional[float] = None,
        lambda_: Optional[float] = None,
        sigma: Optional[float] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Smooth a curve and add the smoothed curve (RPC ``signal.smooth``).

        Args:
            method: ``"savgol"`` (Savitzky-Golay, default), ``"average"`` (moving
                average), ``"median"``, ``"fft"``, ``"lowess"``, ``"whittaker"`` or
                ``"gaussian"``.
            graph, curve: curve to smooth (active graph when omitted).
            table, x_col, y_col: smooth worksheet columns instead.
            window: window length in points (default ``min(7, n)``; for ``"gaussian"`` with
                ``sigma``: 4 sigma to each side). A window that cuts the Gaussian off is
                told in ``notice``.
            poly_order: Savitzky-Golay polynomial order (default 2).
            span: LOWESS span as a fraction of the points (default 0.2).
            lambda_: Whittaker smoothing parameter (sent as ``lambda``; default 100).
            sigma: Gaussian kernel width in points.
            **kwargs: further RPC parameters (``app.describe_api("signal.smooth")``).
        """
        if lambda_ is not None and "lambda" not in kwargs:
            kwargs["lambda"] = lambda_
        return self.call(
            "signal.smooth",
            method=method,
            graph=_name_of(graph),
            curve=curve,
            table=_name_of(table),
            x_col=x_col,
            y_col=y_col,
            window=window,
            poly_order=poly_order,
            span=span,
            sigma=sigma,
            **kwargs,
        )

    def savgol_derivative(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.savgol_derivative", **kwargs)

    def fft(
        self,
        *,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        table: Optional[Union[str, TableProxy]] = None,
        real_col: Optional[Union[int, str]] = None,
        imag_col: Optional[Union[int, str]] = None,
        sampling: Optional[float] = None,
        inverse: Optional[bool] = None,
        normalize: Optional[bool] = None,
        shift: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """1-D forward or inverse FFT (RPC ``signal.fft``).

        Args:
            graph, curve: transform a plotted curve (active graph when omitted).
            table, real_col, imag_col: transform worksheet columns instead (``curve`` then names
                a Y column, like ``real_col``).
            sampling: sampling interval (``dt``); taken from the X spacing when omitted
                (with ``table``: of ``x_col``, or of the X column of ``real_col``).
            inverse: inverse transform (default ``False``).
            normalize: normalise the amplitudes (default ``True``).
            shift: put zero frequency in the centre (default ``False``).
            **kwargs: further RPC parameters (``app.describe_api("signal.fft")``).
        """
        return self.call(
            "signal.fft",
            graph=_name_of(graph),
            curve=curve,
            table=_name_of(table),
            real_col=real_col,
            imag_col=imag_col,
            sampling=sampling,
            inverse=inverse,
            normalize=normalize,
            shift=shift,
            **kwargs,
        )

    def fft_filter(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.fft_filter", **kwargs)

    def iir_filter(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.iir_filter", **kwargs)

    def stft(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.stft", **kwargs)

    def envelope(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.envelope", **kwargs)

    hilbert_envelope = _deprecated_alias("envelope", "hilbert_envelope")

    def wavelet_cwt(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.wavelet_cwt", **kwargs)

    def wavelet_denoise(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.wavelet_denoise", **kwargs)

    def welch_psd(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.welch_psd", **kwargs)

    def coherence(
        self,
        table: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y1_col: Optional[Union[int, str]] = None,
        y2_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "signal.coherence",
            table=_name_of(table),
            x_col=x_col,
            y1_col=y1_col,
            y2_col=y2_col,
            **kwargs,
        )

    def decimate(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("signal.decimate", **kwargs)

    def fsd(self, **kwargs: Any) -> Dict[str, Any]:
        """Fourier self-deconvolution (peak sharpening, RPC ``signal.fsd``).

        ``gamma`` (alias ``fwhm``, default 5.0) is the Lorentzian FWHM to remove: > 0, in units
        of X. ``k`` (default 1.8) is the narrowing factor, 1 to 4; other values are an
        invalid-params error. ``smoothing`` (0 to 1) sets ``k = 1 / smoothing`` (at most 4)
        instead. The result returns the ``gamma`` and ``k`` that were used.
        """
        return self.call("signal.fsd", **kwargs)

    fourier_self_deconvolution = _deprecated_alias("fsd", "fourier_self_deconvolution")

    def curve_eval(
        self,
        graph_or_op: Optional[Union[str, GraphProxy]] = None,
        curve_a: Optional[Union[int, str]] = None,
        curve_b: Optional[Union[int, str]] = None,
        *,
        graph: Optional[Union[str, GraphProxy]] = None,
        op: Optional[str] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        # curve_eval(g, 'Sample', 'Blank', op='sub'), curve_eval('sub', 'Sample', 'Blank', graph=g)
        # and curve_eval('sub') for the active graph
        eff_graph, eff_op = graph, op
        if graph is not None and isinstance(graph_or_op, str):
            if op is not None:
                raise TypeError("curve_eval(): the operation is given twice (first argument and op=)")
            eff_op = graph_or_op
        elif graph is None and op is None and isinstance(graph_or_op, str) and (
            graph_or_op.strip().lower()
            in ("+", "-", "*", "/", "add", "plus", "sub", "subtract", "minus", "mul", "multiply", "div", "divide")
        ):
            eff_op = graph_or_op
        elif graph is None:
            eff_graph = graph_or_op
        return self.call(
            "curvemath.eval",
            graph=_name_of(eff_graph),
            curve_a=curve_a,
            curve_b=curve_b,
            op=(eff_op if eff_op is not None else "-"),
            **kwargs,
        )

    curve_math = _deprecated_alias("curve_eval", "curve_math")
    eval_curves = _deprecated_alias("curve_eval", "eval_curves")

    def average_curves(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        *,
        curves: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        points: Optional[int] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "curvemath.average_curves",
            graph=_name_of(graph),
            curves=_coerce_col_list(curves),
            points=points,
            **kwargs,
        )

    def normalize_curve(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("curvemath.normalize", **kwargs)

    def integrate_curve(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        *,
        plot_curve: bool = False,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "curvemath.integrate",
            graph=_name_of(graph),
            curve=curve,
            plot_curve=bool(plot_curve),
            **kwargs,
        )

    def differentiate_curve(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("curvemath.differentiate", **kwargs)

    def interpolate_curve(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("curvemath.interpolate", **kwargs)

    def subtract_line(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("curvemath.subtract_line", **kwargs)

    subtract_straight_line = _deprecated_alias("subtract_line", "subtract_straight_line")

    def intersections(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve_a: Optional[Union[int, str]] = None,
        curve_b: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "curvemath.intersections",
            graph=_name_of(graph),
            curve_a=curve_a,
            curve_b=curve_b,
            **kwargs,
        )

    curve_intersections = _deprecated_alias("intersections", "curve_intersections")
    find_intersections = _deprecated_alias("intersections", "find_intersections")

    def lookup_xy(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("curvemath.lookup_xy", **kwargs)

    def polygon_area(self, **kwargs: Any) -> Dict[str, Any]:
        return self.call("curvemath.polygon_area", **kwargs)

    def fill_between(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve_a: Optional[Union[int, str]] = None,
        curve_b: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "curvemath.fill_between",
            graph=_name_of(graph),
            curve_a=curve_a,
            curve_b=curve_b,
            **kwargs,
        )

    # ------------------------------------------------------------------
    # Materials Science & Electronic Structure Workbench (`curvemath.*`)
    # ------------------------------------------------------------------
    def analyze_tensile(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        *,
        table: Optional[Union[str, TableProxy]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_col: Optional[Union[int, str]] = None,
        offset: float = 0.002,
        strain_in_percent: Optional[bool] = None,
        elastic_min: Optional[float] = None,
        elastic_max: Optional[float] = None,
        plot_construction: bool = True,
        add_callout: bool = True,
        create_true_stress_table: bool = False,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call(
            "curvemath.offset_yield",
            graph=_name_of(graph),
            curve=curve,
            table=_name_of(table),
            x_col=x_col,
            y_col=y_col,
            offset=float(offset),
            strain_in_percent=strain_in_percent,
            elastic_min=elastic_min,
            elastic_max=elastic_max,
            plot_construction=bool(plot_construction),
            add_callout=bool(add_callout),
            create_true_stress_table=bool(create_true_stress_table),
            **kwargs,
        )

    offset_yield = _deprecated_alias("analyze_tensile", "offset_yield")

    def analyze_work_hardening(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        *,
        table: Optional[Union[str, TableProxy]] = None,
        smooth_window: int = 11,
        create_plot: bool = True,
        plot_mode: Optional[str] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Compute Kocks-Mecking work-hardening rate (d sigma_t / d eps_t) & Considere necking criterion."""
        return self.call(
            "curvemath.kocks_mecking",
            graph=_name_of(graph),
            curve=curve,
            table=_name_of(table),
            smooth_window=int(smooth_window),
            create_plot=bool(create_plot),
            plot_mode=plot_mode,
            **kwargs,
        )

    kocks_mecking = _deprecated_alias("analyze_work_hardening", "kocks_mecking")

    def analyze_kissinger(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        rate_col: Optional[Union[int, str]] = None,
        temp_col: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        *,
        heating_rates: Optional[Sequence[Any]] = None,
        peak_temps: Optional[Sequence[float]] = None,
        rate_in_k_per_hour: bool = False,
        temp_in_celsius: Optional[bool] = None,
        top_axis_in_celsius: bool = True,
        temp_min: Optional[float] = None,
        temp_max: Optional[float] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Run Kissinger thermal desorption / DSC activation energy analysis (`curvemath.kissinger`).

        ``temp_in_celsius=None`` takes the unit of the temperature column (degrees Celsius if it
        has none, and for ``peak_temps``).
        """
        eff_rates = heating_rates
        eff_table_ref: Optional[str] = None
        if isinstance(table, (list, tuple)) and eff_rates is None:
            eff_rates = table
        elif table is not None:
            eff_table_ref = self._ensure_table_ref(table)

        return self.call(
            "curvemath.kissinger",
            table=eff_table_ref,
            rate_col=rate_col,
            temp_col=temp_col,
            heating_rates=(list(eff_rates) if eff_rates is not None else None),
            peak_temps=(list(peak_temps) if peak_temps is not None else None),
            rate_in_k_per_hour=bool(rate_in_k_per_hour),
            temp_in_celsius=(bool(temp_in_celsius) if temp_in_celsius is not None else None),
            top_axis_in_celsius=bool(top_axis_in_celsius),
            temp_min=temp_min,
            temp_max=temp_max,
            **kwargs,
        )

    kissinger = _deprecated_alias("analyze_kissinger", "kissinger")
    kissinger_plot = _deprecated_alias("analyze_kissinger", "kissinger_plot")

    def analyze_xrd(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        curve: Optional[Union[int, str]] = None,
        *,
        wavelength: float = 1.540598,
        xray_energy_kev: Optional[float] = None,
        instr_fwhm: float = 0.05,
        scherrer_k: float = 0.90,
        crystal_system: str = "fcc",
        c_over_a: Optional[float] = None,
        strip_kalpha2: bool = False,
        add_top_d_axis: bool = True,
        create_wh_plot: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Run XRD Bragg d-spacing, Scherrer crystallite size, and Williamson-Hall microstrain analysis."""
        return self.call(
            "curvemath.xrd_analyze",
            graph=_name_of(graph),
            curve=curve,
            wavelength=float(wavelength),
            xray_energy_kev=xray_energy_kev,
            instr_fwhm=float(instr_fwhm),
            scherrer_k=float(scherrer_k),
            crystal_system=str(crystal_system),
            c_over_a=c_over_a,
            strip_kalpha2=bool(strip_kalpha2),
            add_top_d_axis=bool(add_top_d_axis),
            create_wh_plot=bool(create_wh_plot),
            **kwargs,
        )

    xrd_analyze = _deprecated_alias("analyze_xrd", "xrd_analyze")

    def bragg_convert(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        *,
        wavelength: float = 1.540598,
        xray_energy_kev: Optional[float] = None,
        mode: str = "d_spacing",
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Convert XRD 2-theta axis/curve to Bragg d-spacing (`mode='d_spacing'`) or Q (`mode='q'`)."""
        return self.call(
            "curvemath.bragg_convert",
            graph=_name_of(graph),
            wavelength=float(wavelength),
            xray_energy_kev=xray_energy_kev,
            mode=str(mode),
            **kwargs,
        )

    def plot_vasp_dos(
        self,
        table: Optional[Union[str, TableProxy, os.PathLike[str], Any]] = None,
        energy_col: Optional[Union[int, str]] = None,
        dos_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        *,
        doscar_path: Optional[Union[str, os.PathLike[str]]] = None,
        down_dos_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        fermi_energy: float = 0.0,
        vertical_energy: bool = False,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Plot VASP / DFT total or projected Density of States (`curvemath.vasp_dos`)."""
        eff_doscar: Optional[str] = _abs_path(doscar_path)
        eff_table: Optional[str] = None
        if table is not None:
            if eff_doscar is None and (
                isinstance(table, os.PathLike)
                or (
                    isinstance(table, str)
                    and (os.path.isfile(table) or "/" in table or "\\" in table)
                )
            ):
                eff_doscar = _abs_path(table)
            else:
                eff_table = self._ensure_table_ref(table)

        norm_dos: Optional[List[Union[int, str]]] = None
        if dos_cols is not None:
            norm_dos = [dos_cols] if isinstance(dos_cols, (int, str)) else list(dos_cols)
        norm_down: Optional[List[Union[int, str]]] = None
        if down_dos_cols is not None:
            norm_down = [down_dos_cols] if isinstance(down_dos_cols, (int, str)) else list(down_dos_cols)

        return self.call(
            "curvemath.vasp_dos",
            table=eff_table,
            doscar_path=eff_doscar,
            energy_col=energy_col,
            dos_cols=norm_dos,
            down_dos_cols=norm_down,
            fermi_energy=float(fermi_energy),
            vertical_energy=bool(vertical_energy),
            **kwargs,
        )

    vasp_dos = _deprecated_alias("plot_vasp_dos", "vasp_dos")
    plot_dos = _deprecated_alias("plot_vasp_dos", "plot_dos")

    def plot_vasp_bands(
        self,
        table: Optional[Union[str, TableProxy, os.PathLike[str], Any]] = None,
        k_col: Optional[Union[int, str]] = None,
        band_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        *,
        eigenval_path: Optional[Union[str, os.PathLike[str]]] = None,
        k_ticks: Optional[Sequence[Any]] = None,
        k_labels: Optional[Sequence[str]] = None,
        fermi_energy: float = 0.0,
        e_min: float = -6.0,
        e_max: float = 6.0,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Plot VASP / DFT electronic band structure with high-symmetry k-ticks (`curvemath.vasp_bands`)."""
        eff_eigenval: Optional[str] = _abs_path(eigenval_path)
        eff_table: Optional[str] = None
        if table is not None:
            if eff_eigenval is None and (
                isinstance(table, os.PathLike)
                or (
                    isinstance(table, str)
                    and (os.path.isfile(table) or "/" in table or "\\" in table)
                )
            ):
                eff_eigenval = _abs_path(table)
            else:
                eff_table = self._ensure_table_ref(table)

        norm_bands: Optional[List[Union[int, str]]] = None
        if band_cols is not None:
            norm_bands = [band_cols] if isinstance(band_cols, (int, str)) else list(band_cols)

        eff_kticks: Optional[List[float]] = None
        eff_klabels: Optional[List[str]] = [str(lbl) for lbl in k_labels] if k_labels is not None else None
        if k_ticks is not None:
            kt_list = list(k_ticks)
            if kt_list and isinstance(kt_list[0], (list, tuple)) and len(kt_list[0]) >= 2:
                eff_kticks = [float(pair[0]) for pair in kt_list]
                if eff_klabels is None:
                    eff_klabels = [str(pair[1]) for pair in kt_list]
            else:
                eff_kticks = [float(x) for x in _coerce_1d_sequence(kt_list)]

        return self.call(
            "curvemath.vasp_bands",
            table=eff_table,
            eigenval_path=eff_eigenval,
            k_col=k_col,
            band_cols=norm_bands,
            k_ticks=eff_kticks,
            k_labels=eff_klabels,
            fermi_energy=float(fermi_energy),
            e_min=float(e_min),
            e_max=float(e_max),
            **kwargs,
        )

    vasp_bands = _deprecated_alias("plot_vasp_bands", "vasp_bands")
    plot_bands = _deprecated_alias("plot_vasp_bands", "plot_bands")

    def plot_vasp_band_dos(
        self,
        band_table: Optional[Union[str, TableProxy, Any]] = None,
        dos_table: Optional[Union[str, TableProxy, Any]] = None,
        *,
        eigenval_path: Optional[Union[str, Path]] = None,
        doscar_path: Optional[Union[str, Path]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Plot coupled 2-panel Band Structure + vertical-energy DOS figure."""
        params: Dict[str, Any] = dict(kwargs)
        if band_table is not None:
            params["band_table"] = self._ensure_table_ref(band_table)
        elif "table" in params and params["table"] is not None:
            params["table"] = self._ensure_table_ref(params["table"])
        if dos_table is not None:
            params["dos_table"] = self._ensure_table_ref(dos_table)
        if eigenval_path is not None:
            params["eigenval_path"] = _abs_path(eigenval_path)
        if doscar_path is not None:
            params["doscar_path"] = _abs_path(doscar_path)
        return self.call("curvemath.vasp_band_dos", **params)

    vasp_band_dos = _deprecated_alias("plot_vasp_band_dos", "vasp_band_dos")
    plot_band_dos = _deprecated_alias("plot_vasp_band_dos", "plot_band_dos")

    def arrhenius(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        temp_col: Optional[Union[int, str]] = None,
        rate_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "curvemath.arrhenius",
            table=tbl_ref,
            temp_col=temp_col,
            rate_col=rate_col,
            **kwargs,
        )

    arrhenius_plot = _deprecated_alias("arrhenius", "arrhenius_plot")

    def tauc(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        x_col: Optional[Union[int, str]] = None,
        alpha_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "curvemath.tauc",
            table=tbl_ref,
            x_col=x_col,
            alpha_col=alpha_col,
            **kwargs,
        )

    tauc_bandgap = _deprecated_alias("tauc", "tauc_bandgap")

    def eis_fit(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        freq_col: Optional[Union[int, str]] = None,
        z_re_col: Optional[Union[int, str]] = None,
        z_im_col: Optional[Union[int, str]] = None,
        *,
        z_real_col: Optional[Union[int, str]] = None,
        z_imag_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        eff_re = z_real_col if z_real_col is not None else z_re_col
        eff_im = z_imag_col if z_imag_col is not None else z_im_col
        return self.call(
            "curvemath.eis_fit",
            table=tbl_ref,
            freq_col=freq_col,
            z_real_col=eff_re,
            z_imag_col=eff_im,
            **kwargs,
        )

    # ------------------------------------------------------------------
    # Statistics (`stats.*`) & Digitizer
    # ------------------------------------------------------------------
    def normality(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call("stats.normality", table=tbl_ref, col=col, **kwargs)

    normality_test = _deprecated_alias("normality", "normality_test")

    def outlier(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call("stats.outlier", table=tbl_ref, col=col, **kwargs)

    outlier_test = _deprecated_alias("outlier", "outlier_test")

    def anova_oneway(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.anova_oneway",
            table=tbl_ref,
            cols=_coerce_col_list(cols),
            **kwargs,
        )

    anova_one_way = _deprecated_alias("anova_oneway", "anova_one_way")

    def anova_twoway(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        factor_a: Optional[Union[int, str]] = None,
        factor_b: Optional[Union[int, str]] = None,
        response: Optional[Union[int, str]] = None,
        *,
        factor_a_col: Optional[Union[int, str]] = None,
        factor_b_col: Optional[Union[int, str]] = None,
        response_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        eff_a = factor_a if factor_a is not None else factor_a_col
        eff_b = factor_b if factor_b is not None else factor_b_col
        eff_r = response if response is not None else response_col
        return self.call(
            "stats.anova_twoway",
            table=tbl_ref,
            factor_a=eff_a,
            factor_b=eff_b,
            response=eff_r,
            **kwargs,
        )

    anova_two_way = _deprecated_alias("anova_twoway", "anova_two_way")

    def nonparametric(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        *,
        test: Optional[str] = None,
        graph: Optional[Union[str, GraphProxy]] = None,
        add_brackets: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.nonparametric",
            table=tbl_ref,
            cols=_coerce_col_list(cols),
            test=test,
            graph=_name_of(graph),
            add_brackets=add_brackets,
            **kwargs,
        )

    nonparametric_test = _deprecated_alias("nonparametric", "nonparametric_test")

    def paired_plot(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        col_a: Optional[Union[int, str]] = None,
        col_b: Optional[Union[int, str]] = None,
        *,
        before_col: Optional[Union[int, str]] = None,
        after_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        eff_a = before_col if before_col is not None else col_a
        eff_b = after_col if after_col is not None else col_b
        return self.call(
            "stats.paired_plot",
            table=tbl_ref,
            before_col=eff_a,
            after_col=eff_b,
            col_a=eff_a,
            col_b=eff_b,
            **kwargs,
        )

    paired_estimation_plot = _deprecated_alias("paired_plot", "paired_estimation_plot")

    def bland_altman(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        col_a: Optional[Union[int, str]] = None,
        col_b: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.bland_altman",
            table=tbl_ref,
            col_a=col_a,
            col_b=col_b,
            **kwargs,
        )

    def passing_bablok(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        x_col: Optional[Union[int, str]] = None,
        y_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.passing_bablok",
            table=tbl_ref,
            x_col=x_col,
            y_col=y_col,
            **kwargs,
        )

    def weibull(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        col: Optional[Union[int, str]] = None,
        *,
        censor_col: Optional[Union[int, str]] = None,
        three_param: Optional[bool] = None,
        mle: Optional[bool] = None,
        plot: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Weibull analysis (RPC ``stats.weibull``).

        ``censor_col`` holds 1 = failed and 0 = censored, or the reverse (0 = failed,
        1 = censored) with ``censor_coding=1``.  Words such as ``failed`` and ``censored`` mean
        the same with either coding.  Rows with an empty, masked or unknown status are left
        out; ``notes`` in the result says how many.  Check ``censored_count``.
        """
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.weibull",
            table=tbl_ref,
            col=col,
            censor_col=censor_col,
            three_param=three_param,
            mle=mle,
            plot=plot,
            **kwargs,
        )

    weibull_fit = _deprecated_alias("weibull", "weibull_fit")

    def probability_plot(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        col: Optional[Union[int, str]] = None,
        *,
        distribution: str = "lognormal",
        position: Optional[str] = None,
        return_period: Optional[float] = None,
        plot: Optional[bool] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Lognormal or Gumbel (extreme value) probability plot with a straight-line fit."""
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.probability_plot",
            table=tbl_ref,
            col=col,
            distribution=distribution,
            position=position,
            return_period=return_period,
            plot=plot,
            **kwargs,
        )

    def plot_color_scatter(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        x: Optional[Union[int, str]] = None,
        y: Optional[Union[int, str]] = None,
        z: Optional[Union[int, str]] = None,
        *,
        size: Optional[Union[int, str]] = None,
        palette: Optional[str] = None,
        reverse: Optional[bool] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Scatter plot coloured by a Z column (Viridis by default) with a colour bar.

        ``z_min`` / ``z_max`` set the colour range; a limit not given comes from the data.
        """
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        res = self.call(
            "plot.color_scatter",
            table=tbl_ref,
            x=x,
            y=y,
            z=z,
            size=size,
            palette=palette,
            reverse=reverse,
            **kwargs,
        )
        return GraphProxy(self, res["graph"])

    def _graph_or_result(self, res: Dict[str, Any], *, always_graph: bool = False) -> Any:
        """Wrap a plot reply into a :class:`GraphProxy` (``proxy.result`` keeps the full reply).

        Analysis-only replies (``plot=False``) have no graph window; they stay a ``dict``
        unless ``always_graph`` is set.
        """
        gname = res.get("graph") if hasattr(res, "get") else None
        if not (isinstance(gname, str) and gname):
            gname = res.get("name") if (always_graph and hasattr(res, "get")) else None
        if isinstance(gname, str) and gname:
            proxy = GraphProxy(self, gname)
            proxy.result = res  # type: ignore[attr-defined]
            return proxy
        return res

    def plot_histogram_cumulative(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        col: Optional[Union[int, str]] = None,
        *,
        bin_width: Optional[float] = None,
        begin: Optional[float] = None,
        **kwargs: Any,
    ) -> GraphProxy:
        """Histogram with the cumulative percentage on the right axis.

        Returns a :class:`GraphProxy` like every other ``plot_*``; the server reply
        (bin table, ...) is available as ``proxy.result``.
        """
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        res = self.call(
            "plot.histogram_cumulative",
            table=tbl_ref,
            col=col,
            bin_width=bin_width,
            begin=begin,
            **kwargs,
        )
        return self._graph_or_result(res, always_graph=True)

    def plot_density2d(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        x: Optional[Union[int, str]] = None,
        y: Optional[Union[int, str]] = None,
        *,
        bins_x: Optional[int] = None,
        bins_y: Optional[int] = None,
        width_x: Optional[float] = None,
        width_y: Optional[float] = None,
        log: Optional[bool] = None,
        palette: Optional[str] = None,
        plot: Optional[bool] = None,
        **kwargs: Any,
    ) -> Any:
        """2D density (2D histogram) of two columns as a heat map; the count matrix is kept.

        Returns a :class:`GraphProxy` when a graph is plotted (``proxy.result`` holds the
        server reply); with ``plot=False`` only the analysis ``dict`` is returned.
        """
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        res = self.call(
            "plot.density2d",
            table=tbl_ref,
            x=x,
            y=y,
            bins_x=bins_x,
            bins_y=bins_y,
            width_x=width_x,
            width_y=width_y,
            log=log,
            palette=palette,
            plot=plot,
            **kwargs,
        )
        return self._graph_or_result(res)

    def plot_pole_figure(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        alpha: Optional[Union[int, str]] = None,
        beta: Optional[Union[int, str]] = None,
        intensity: Optional[Union[int, str]] = None,
        *,
        matrix: Optional[str] = None,
        projection: Optional[str] = None,
        mrd: Optional[bool] = None,
        alpha_from_rim: Optional[bool] = None,
        beta_zero_top: Optional[bool] = None,
        clockwise: Optional[bool] = None,
        rd: Optional[str] = None,
        grid: Optional[int] = None,
        levels: Optional[int] = None,
        palette: Optional[str] = None,
        label: Optional[str] = None,
        plot: Optional[bool] = None,
        **kwargs: Any,
    ) -> Any:
        """XRD pole figure (Schmidt equal-area or Wulff equal-angle) with contours and MRD.

        Returns a :class:`GraphProxy` when a graph is plotted (``proxy.result`` holds the
        server reply); with ``plot=False`` only the analysis ``dict`` is returned.
        """
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        res = self.call(
            "plot.pole_figure",
            table=tbl_ref,
            alpha=alpha,
            beta=beta,
            intensity=intensity,
            matrix=matrix,
            projection=projection,
            mrd=mrd,
            alpha_from_rim=alpha_from_rim,
            beta_zero_top=beta_zero_top,
            clockwise=clockwise,
            rd=rd,
            grid=grid,
            levels=levels,
            palette=palette,
            label=label,
            plot=plot,
            **kwargs,
        )
        return self._graph_or_result(res)

    def kaplan_meier(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        time_col: Optional[Union[int, str]] = None,
        event_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Kaplan-Meier curves and log-rank test (RPC ``stats.kaplan_meier``).

        ``event_col`` holds 1 (event) and 0 (censored), or words such as ``failed`` and
        ``censored``.  Rows with an empty, masked or unknown status are left out; ``notice`` in the
        result says how many had an unknown word.  ``log_rank_p`` is None when there is only one group to compare.
        """
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.kaplan_meier",
            table=tbl_ref,
            time_col=time_col,
            event_col=event_col,
            **kwargs,
        )

    def roc(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        state_col: Optional[Union[int, str]] = None,
        score_cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        *,
        score_col: Optional[Union[int, str]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        eff_score_col = score_col
        eff_score_cols: Optional[List[Union[int, str]]] = None
        if score_cols is not None:
            if isinstance(score_cols, (int, str)):
                eff_score_col = eff_score_col if eff_score_col is not None else score_cols
            else:
                eff_score_cols = list(score_cols)
                if eff_score_col is None and len(eff_score_cols) == 1:
                    eff_score_col = eff_score_cols[0]
        return self.call(
            "stats.roc",
            table=tbl_ref,
            state_col=state_col,
            score_col=eff_score_col,
            score_cols=eff_score_cols,
            **kwargs,
        )

    roc_analysis = _deprecated_alias("roc", "roc_analysis")
    roc_curve = _deprecated_alias("roc", "roc_curve")

    def pca(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.pca",
            table=tbl_ref,
            cols=_coerce_col_list(cols),
            **kwargs,
        )

    def correlation(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.correlation",
            table=tbl_ref,
            cols=_coerce_col_list(cols),
            **kwargs,
        )

    correlation_matrix = _deprecated_alias("correlation", "correlation_matrix")

    def clustering(
        self,
        table: Optional[Union[str, TableProxy, Any]] = None,
        cols: Optional[Union[int, str, Sequence[Union[int, str]]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        tbl_ref = self._ensure_table_ref(table) if table is not None else None
        return self.call(
            "stats.clustering",
            table=tbl_ref,
            cols=_coerce_col_list(cols),
            **kwargs,
        )

    def confidence_ellipse(
        self,
        graph: Optional[Union[str, GraphProxy]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        return self.call("stats.confidence_ellipse", graph=_name_of(graph), **kwargs)

    add_confidence_ellipse = _deprecated_alias("confidence_ellipse", "add_confidence_ellipse")

    def digitize(
        self,
        path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        image_path: Optional[Union[str, os.PathLike[str]]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        eff_path = path if path is not None else image_path
        if eff_path is None:
            raise ValueError("Provide 'path' (or 'image_path') to image file.")
        return self.call("digitizer.extract", path=_abs_path(eff_path), **kwargs)

    extract_digitizer = _deprecated_alias("digitize", "extract_digitizer")
    digitize_image = _deprecated_alias("digitize", "digitize_image")

    def merge_graphs(
        self,
        graphs: Sequence[Union[str, GraphProxy]],
        rows: int = 0,
        cols: int = 0,
        **kwargs: Any,
    ) -> GraphProxy:
        """Combine graphs into one figure; ``rows`` or ``cols`` alone is enough."""
        g_names = [_name_of(g) for g in graphs if g is not None]
        res = self.call(
            "graph.merge_graphs",
            graphs=g_names,
            rows=(int(rows) if rows and rows > 0 else None),
            cols=(int(cols) if cols and cols > 0 else None),
            **kwargs,
        )
        return GraphProxy(self, _keep_token_str(res["name"]))

    def grab_gui_diagnostic(
        self, path: Optional[Union[str, os.PathLike[str]]] = None, **kwargs: Any
    ) -> Dict[str, Any]:
        return self.call(
            "app.grab_gui_diagnostic",
            path=(_abs_path(path) if path is not None else ""),
            **kwargs,
        )

    # ------------------------------------------------------------------
    # GUI operation recording / replay (gui.*)
    # ------------------------------------------------------------------
    def gui_record_start(
        self,
        path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        record_hover: bool = False,
        move_interval_ms: int = 15,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Start recording the user's mouse, wheel and key operations in ToriGraph.

        Recording runs only until :meth:`gui_record_stop`; keys typed into password
        fields are never recorded.  ``path`` (a local file) is where
        :meth:`gui_record_stop` saves the recording unless it is given another path.
        """
        return self.call(
            "gui.record_start",
            path=_abs_path(path),
            record_hover=record_hover,
            move_interval_ms=move_interval_ms,
            **kwargs,
        )

    def gui_record_stop(
        self,
        path: Optional[Union[str, os.PathLike[str]]] = None,
        *,
        include_recording: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Stop recording.  The result holds ``events`` (count), the saved ``path``
        and, unless ``include_recording=False``, the ``recording`` itself (a dict that
        :meth:`gui_replay` accepts)."""
        return self.call(
            "gui.record_stop",
            path=_abs_path(path),
            include_recording=include_recording,
            **kwargs,
        )

    def gui_record_status(self) -> Dict[str, Any]:
        """Whether a recording (or replay) is running, and the number of recorded events."""
        return self.call("gui.record_status")

    def gui_replay(
        self,
        recording: Optional[Union[str, os.PathLike[str], Mapping[str, Any]]] = None,
        *,
        path: Optional[Union[str, os.PathLike[str]]] = None,
        speed: float = 1.0,
        max_gap_ms: int = 2000,
        settle_ms: int = 100,
        timeout_ms: int = 120000,
        coords: str = "auto",
        shortcuts: bool = True,
        screenshot: Optional[Union[str, os.PathLike[str]]] = None,
        screenshot_target: str = "main",
        check: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Replay recorded operations as real mouse / key events.

        ``recording`` is the dict from :meth:`gui_record_stop` or a recording file
        (``path=`` works too).  ``speed=0`` replays without waiting, ``speed=2`` twice
        as fast.  ``screenshot`` saves a PNG of ``screenshot_target`` ('main',
        'screen', 'active' or a window name such as 'Graph1') when the replay ends.
        A widget that cannot be found stops the replay with :class:`RpcError`
        (``check=False`` returns ``{"ok": False, "error": ...}`` instead).
        """
        rec_obj: Optional[Dict[str, Any]] = None
        if isinstance(recording, Mapping):
            rec_obj = dict(recording)
        elif recording is not None:
            if path is not None:
                raise ValueError("Give the recording file either positionally or as path=, not both.")
            path = recording
        if rec_obj is None and path is None:
            raise ValueError("gui_replay needs a recording dict or a recording file path.")
        kwargs.setdefault("rpc_timeout", max(30.0, timeout_ms / 1000.0 + 30.0))
        return self.call(
            "gui.replay",
            recording=rec_obj,
            path=_abs_path(path),
            speed=speed,
            max_gap_ms=max_gap_ms,
            settle_ms=settle_ms,
            timeout_ms=timeout_ms,
            coords=coords,
            shortcuts=shortcuts,
            screenshot=_abs_path(screenshot),
            screenshot_target=screenshot_target,
            check=check,
            **kwargs,
        )

    def gui_tree(
        self,
        *,
        target: Optional[Mapping[str, Any]] = None,
        window: Optional[str] = None,
        visible_only: bool = True,
        max_depth: int = 8,
        max_nodes: int = 400,
        text_contains: Optional[str] = None,
        name_contains: Optional[str] = None,
        class_name: Optional[str] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Inspect Qt windows and widget hierarchy, rects, texts, and GuiEventRecorder targets."""
        return self.call(
            "gui.tree",
            target=(dict(target) if target is not None else None),
            window=window,
            visible_only=visible_only,
            max_depth=max_depth,
            max_nodes=max_nodes,
            text_contains=text_contains,
            name_contains=name_contains,
            class_name=class_name,
            **kwargs,
        )

    def gui_click(
        self,
        *,
        target: Optional[Mapping[str, Any]] = None,
        object_name: Optional[str] = None,
        text: Optional[str] = None,
        window: Optional[str] = None,
        button: str = "left",
        double_click: bool = False,
        mods: Optional[Sequence[str]] = None,
        x: Optional[float] = None,
        y: Optional[float] = None,
        settle_ms: int = 80,
        timeout_ms: int = 10000,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Click or double-click a Qt widget resolved by target descriptor, object_name, or text."""
        return self.call(
            "gui.click",
            target=(dict(target) if target is not None else None),
            object_name=object_name,
            text=text,
            window=window,
            button=button,
            double_click=double_click,
            mods=(list(mods) if mods is not None else None),
            x=x,
            y=y,
            settle_ms=settle_ms,
            timeout_ms=timeout_ms,
            **kwargs,
        )

    def gui_key(
        self,
        *,
        key: Optional[str] = None,
        shortcut: Optional[str] = None,
        text: Optional[str] = None,
        mods: Optional[Sequence[str]] = None,
        target: Optional[Mapping[str, Any]] = None,
        object_name: Optional[str] = None,
        window: Optional[str] = None,
        settle_ms: int = 50,
        timeout_ms: int = 10000,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Send a key, shortcut (e.g. 'Ctrl+Z'), or typed text to a Qt widget."""
        return self.call(
            "gui.key",
            key=key,
            shortcut=shortcut,
            text=text,
            mods=(list(mods) if mods is not None else None),
            target=(dict(target) if target is not None else None),
            object_name=object_name,
            window=window,
            settle_ms=settle_ms,
            timeout_ms=timeout_ms,
            **kwargs,
        )

    def gui_screenshot(
        self,
        path: Union[str, os.PathLike[str]],
        *,
        target: str = "main",
        widget_target: Optional[Mapping[str, Any]] = None,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Save a PNG screenshot of 'main', 'active', 'screen', window/objectName, or widget_target."""
        return self.call(
            "gui.screenshot",
            path=_abs_path(path),
            target=target,
            widget_target=(dict(widget_target) if widget_target is not None else None),
            **kwargs,
        )

    def gui_layout_lint(
        self,
        graph: Optional[str] = None,
        *,
        auto_adjust: bool = False,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Check a graph page with LayoutLint and optionally auto-adjust margins."""
        return self.call(
            "gui.layout_lint",
            graph=graph,
            auto_adjust=auto_adjust,
            **kwargs,
        )

    def gui_ui_lint(
        self,
        window: Optional[str] = None,
        *,
        check_mnemonics: bool = True,
        **kwargs: Any,
    ) -> Dict[str, Any]:
        """Audit visible Qt widgets for toolbar overflow, clipped text, and duplicate menu mnemonics."""
        return self.call(
            "gui.ui_lint",
            window=window,
            check_mnemonics=check_mnemonics,
            **kwargs,
        )


def _discover_torigraph_executable(
    exe_path: Optional[Union[str, os.PathLike[str]]] = None
) -> Path:
    if exe_path is not None:
        p = Path(exe_path).expanduser().resolve()
        if p.is_file():
            return p
        raise ToriGraphError(f"Specified ToriGraph executable does not exist: {p}")

    env_exe = os.environ.get("TORIGRAPH_EXE", "").strip()
    if env_exe:
        p = Path(env_exe).expanduser().resolve()
        if p.is_file():
            return p

    sdk_root = Path(__file__).resolve().parent.parent  # .../python
    repo_root = sdk_root.parent
    rel_candidates = [
        "build/scidavis/Release/ToriGraph.exe",
        "build/scidavis/ToriGraph.exe",
        "build/Release/ToriGraph.exe",
        "build/ToriGraph.exe",
        "build/scidavis/Release/scidavis.exe",
        "build/scidavis/scidavis.exe",
        "build/scidavis/ToriGraph",
        "build/scidavis/scidavis",
        "ToriGraph.exe",
    ]
    for rel in rel_candidates:
        cand = (repo_root / rel).resolve()
        if cand.is_file():
            return cand

    for bin_name in ("ToriGraph.exe", "ToriGraph", "scidavis.exe", "scidavis"):
        which = shutil.which(bin_name)
        if which:
            return Path(which).resolve()

    if sys.platform == "win32":
        # Check Windows OLE ServerExecutable registry entry (written by installer & ToriGraph)
        try:
            import winreg

            for root in (winreg.HKEY_CURRENT_USER, winreg.HKEY_LOCAL_MACHINE):
                subkey = (
                    r"Software\Classes\CLSID"
                    r"\{8E6B9541-3C74-4D28-A915-7D84E5A12001}\LocalServer32"
                )
                try:
                    with winreg.OpenKey(root, subkey) as k:
                        val, _ = winreg.QueryValueEx(k, "ServerExecutable")
                        if val:
                            p = Path(str(val).strip('"')).resolve()
                            if p.is_file():
                                return p
                except OSError:
                    continue
        except Exception:
            pass

        # Check standard Windows installer locations (per-user and per-machine)
        win_dirs = [
            os.environ.get("LOCALAPPDATA", ""),
            os.environ.get("ProgramFiles", ""),
            os.environ.get("ProgramFiles(x86)", ""),
        ]
        for base in win_dirs:
            if not base:
                continue
            for rel in (
                "Programs/ToriGraph/ToriGraph.exe",
                "ToriGraph/ToriGraph.exe",
            ):
                cand = (Path(base) / rel).resolve()
                if cand.is_file():
                    return cand

    raise ToriGraphError(
        "Could not find ToriGraph executable. Pass exe_path=... or set TORIGRAPH_EXE."
    )


def _sdk_version() -> str:
    try:
        from . import __version__ as sdk_version  # local import: avoids a circular import

        return str(sdk_version)
    except Exception:
        return ""


def _version_tuple(text: str) -> Tuple[int, ...]:
    parts: List[int] = []
    for tok in str(text).strip().lstrip("vV").split("-")[0].split("."):
        if not _is_ascii_digits(tok):
            break
        if len(tok) > _MAX_INT_DIGITS:
            raise ValueError(f"Version component exceeds {_MAX_INT_DIGITS} digits.")
        parts.append(int(tok))
    return tuple(parts)


def check_app_version(session: "Session", *, warn: bool = True) -> Dict[str, Any]:
    """Compare the connected ToriGraph version with this SDK's ``__version__``.

    Returns ``{"app_version", "sdk_version", "match"}``.  When the versions differ
    (or the application does not report one) a :class:`ToriGraphVersionWarning`
    is emitted if ``warn`` is true.  An RPC error from ``app.info`` is not raised.
    """
    sdk_ver = _sdk_version()
    app_ver = ""
    try:
        info = session.call("app.info", rpc_timeout=min(30.0, session.rpc_timeout))
        app_ver = str(info.get("version", ""))
    except RpcError:
        app_ver = ""
    try:
        app_vt = _version_tuple(app_ver)
    except ValueError:
        app_vt = ()
    match = bool(app_ver) and bool(app_vt) and app_vt == _version_tuple(sdk_ver)
    if warn and not match:
        import warnings

        if app_ver:
            msg = (
                f"ToriGraph application version {app_ver} differs from the torigraph Python SDK "
                f"version {sdk_ver}. Some methods may be missing or behave differently; install "
                "the SDK that ships with the application (scripts/install-python-sdk.ps1)."
            )
        else:
            msg = (
                f"Could not read the ToriGraph application version (SDK {sdk_ver}); "
                "the application may be older than this SDK."
            )
        warnings.warn(msg, ToriGraphVersionWarning, stacklevel=3)
    return {"app_version": app_ver, "sdk_version": sdk_ver, "match": match}


def connect(
    endpoint: Optional[str] = None,
    timeout: float = 30.0,
    *,
    token: Optional[str] = None,
    rpc_timeout: Optional[float] = None,
    check_version: bool = True,
) -> Session:
    """Connect to a running ToriGraph JSON-RPC 2.0 server.

    ``timeout`` bounds opening the connection; ``rpc_timeout`` is the default wait
    for each RPC answer (``None`` -> :data:`DEFAULT_RPC_TIMEOUT`).  With
    ``check_version`` a :class:`ToriGraphVersionWarning` is issued when the
    application version differs from the SDK version.
    """
    resolved = (endpoint or os.environ.get("TORIGRAPH_RPC_ENDPOINT", "")).strip()
    if not resolved:
        raise TransportError(
            "No ToriGraph RPC endpoint specified and TORIGRAPH_RPC_ENDPOINT is not set. "
            "Pass the pipe://... / tcp://... endpoint shown in ToriGraph's Python console, "
            "or use tg.connect_or_launch() to start a headless ToriGraph."
        )
    timeout = _validate_timeout(timeout)
    if rpc_timeout is not None:
        rpc_timeout = _validate_timeout(rpc_timeout, label="rpc_timeout")
    transport = _parse_and_connect_transport(resolved, timeout=timeout, token=token)
    session: Optional[Session] = None
    try:
        session = Session(transport, rpc_timeout=rpc_timeout)
        session._reconnect_info = (resolved, timeout, token)
        session.call("ping", rpc_timeout=max(1.0, timeout))
        if check_version:
            check_app_version(session)
    except BaseException:
        if session is not None:
            try:
                session.close()
            except Exception:
                pass
        else:
            try:
                transport.close()
            except Exception:
                pass
        raise
    return session


def connect_or_launch(
    endpoint: Optional[str] = None,
    *,
    token: Optional[str] = None,
    exe_path: Optional[Union[str, os.PathLike[str]]] = None,
    headless: bool = True,
    language: Optional[str] = None,
    timeout: float = 30.0,
    extra_args: Optional[Sequence[str]] = None,
    rpc_timeout: Optional[float] = None,
    check_version: bool = True,
) -> Session:
    """Connect to ``endpoint`` / ``TORIGRAPH_RPC_ENDPOINT`` if available, else launch headless ``ToriGraph``.

    ``language`` is used only when a new process is launched (see :func:`launch`);
    an existing session's UI language is never changed.
    """
    resolved = (endpoint or os.environ.get("TORIGRAPH_RPC_ENDPOINT", "")).strip()
    if resolved:
        return connect(
            resolved,
            timeout=timeout,
            token=token,
            rpc_timeout=rpc_timeout,
            check_version=check_version,
        )
    return launch(
        exe_path=exe_path,
        headless=headless,
        language=language,
        timeout=timeout,
        extra_args=extra_args,
        rpc_timeout=rpc_timeout,
        check_version=check_version,
    )


def launch(
    exe_path: Optional[Union[str, os.PathLike[str]]] = None,
    headless: bool = True,
    language: Optional[str] = None,
    timeout: float = 30.0,
    extra_args: Optional[Sequence[str]] = None,
    rpc_timeout: Optional[float] = None,
    check_version: bool = True,
) -> Session:
    """Launch a ToriGraph child process with loopback RPC enabled and connect a Session.

    ``timeout`` is the start-up wait (process start until the RPC endpoint answers);
    ``rpc_timeout`` is the default wait for each later RPC answer (``None`` ->
    :data:`DEFAULT_RPC_TIMEOUT`; override per call with ``call(..., rpc_timeout=)``).

    ``language`` (``"ja"`` / ``"en"``) switches the UI language of the launched
    process.  The default ``None`` leaves it as the user's ToriGraph setting
    (Japanese on a fresh install).  Pass it explicitly when the script depends on
    the language of generated labels.  In a headless session (the default) the
    language applies to that session only and is not stored, so it does not
    change the language of the next GUI start; with ``headless=False`` ToriGraph
    stores it like a language chosen in the GUI.
    """
    timeout = _validate_timeout(timeout)
    if rpc_timeout is not None:
        rpc_timeout = _validate_timeout(rpc_timeout, label="rpc_timeout")
    exe = _discover_torigraph_executable(exe_path)

    port_dir = tempfile.mkdtemp(prefix="torigraph_rpc_port_")
    err_fd: Optional[int] = None
    err_file = ""
    err_stream: Optional[Any] = None
    try:
        try:
            os.chmod(port_dir, 0o700)
        except OSError:
            pass
        port_file = os.path.join(port_dir, "endpoint.txt")

        err_fd, err_file = tempfile.mkstemp(prefix="torigraph_rpc_stderr_", suffix=".log")
        err_stream = os.fdopen(err_fd, "wb")
        err_fd = None

        cmd: List[str] = [os.fspath(exe)]
        if headless:
            cmd.append("--headless")
        cmd.extend(["--rpc-port", "0", "--rpc-port-file", port_file])
        if extra_args:
            cmd.extend(str(a) for a in extra_args)

        env = os.environ.copy()
        path_entries: List[str] = [os.fspath(exe.parent)]
        for anc in exe.parents:
            cand_deps = anc / ".deps" / "Library" / "bin"
            if cand_deps.is_dir():
                path_entries.append(os.fspath(cand_deps))
                break
        existing_path = env.get("PATH", "")
        if existing_path:
            path_entries.append(existing_path)
        env["PATH"] = os.pathsep.join(path_entries)

        try:
            proc = subprocess.Popen(
                cmd,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=err_stream,
                cwd=os.fspath(exe.parent),
                env=env,
            )
        except OSError as exc:
            raise ToriGraphError(f"Failed to spawn '{exe}': {exc}") from exc
    except BaseException:
        if err_stream is not None:
            try:
                err_stream.close()
            except Exception:
                pass
            err_stream = None
        if err_fd is not None:
            try:
                os.close(err_fd)
            except OSError:
                pass
        shutil.rmtree(port_dir, ignore_errors=True)
        if err_file:
            try:
                os.remove(err_file)
            except OSError:
                pass
        raise
    finally:
        if err_stream is not None:
            try:
                err_stream.close()
            except Exception:
                pass

    discovered_endpoint = ""
    try:
        deadline = time.monotonic() + max(1.0, float(timeout))
        while time.monotonic() <= deadline:
            if os.path.isfile(port_file):
                try:
                    with open(port_file, "r", encoding="utf-8") as fh:
                        txt = fh.read().strip()
                    if txt:
                        discovered_endpoint = txt.splitlines()[0].strip()
                        break
                except OSError:
                    pass
            if proc.poll() is not None:
                stderr_tail = ""
                try:
                    with open(err_file, "r", encoding="utf-8", errors="replace") as ef:
                        stderr_tail = ef.read().strip()
                except OSError:
                    pass
                raise ToriGraphError(
                    f"ToriGraph exited prematurely (code {proc.returncode}) before writing RPC port file."
                    + (f"\nstderr:\n{stderr_tail}" if stderr_tail else "")
                )
            time.sleep(0.025)
    except BaseException:
        if proc.poll() is None:
            try:
                proc.kill()
            except Exception:
                pass
            try:
                proc.wait(timeout=2.0)
            except Exception:
                pass
        shutil.rmtree(port_dir, ignore_errors=True)
        try:
            os.remove(err_file)
        except OSError:
            pass
        raise

    if not discovered_endpoint:
        try:
            proc.kill()
        except Exception:
            pass
        try:
            proc.wait(timeout=2.0)
        except Exception:
            pass
        shutil.rmtree(port_dir, ignore_errors=True)
        try:
            os.remove(err_file)
        except OSError:
            pass
        raise ToriGraphError(
            f"Timed out after {timeout:.1f}s waiting for ToriGraph RPC endpoint from '{exe}'."
        )

    spawned_token_files: List[str] = []
    transport: Optional[Any] = None
    session: Optional[Session] = None
    try:
        spawned_token: Optional[str] = None
        ep_clean = discovered_endpoint.split("?", 1)[0].strip()
        if ep_clean.startswith("tcp://") and ":" in ep_clean[6:]:
            host_part, _, port_part = ep_clean[6:].rpartition(":")
            if _is_loopback_host(host_part or "127.0.0.1") and _is_ascii_digits(port_part):
                port_num = _parse_tcp_port(port_part, discovered_endpoint)
                spawned_token = _read_local_tcp_token_file(port_num)
                spawned_token_files = [
                    os.fspath(p) for p in _find_local_tcp_token_files(port_num)
                ]
        transport = _parse_and_connect_transport(
            discovered_endpoint, timeout=timeout, token=spawned_token
        )
        session = Session(
            transport,
            process=proc,
            cleanup_files=[port_file, port_dir, err_file, *spawned_token_files],
            rpc_timeout=rpc_timeout,
        )
        session._reconnect_info = (discovered_endpoint, float(timeout), spawned_token)
        session.call("ping", rpc_timeout=max(1.0, float(timeout)))
        if check_version:
            check_app_version(session)
        if language:
            session.set_language(language)
        return session
    except BaseException:
        if session is not None:
            try:
                session.close()
            except Exception:
                pass
        elif transport is not None:
            try:
                transport.close()
            except Exception:
                pass
        try:
            proc.kill()
        except Exception:
            pass
        try:
            proc.wait(timeout=2.0)
        except Exception:
            pass
        shutil.rmtree(port_dir, ignore_errors=True)
        for f in (err_file, *spawned_token_files):
            try:
                os.remove(f)
            except OSError:
                pass
        raise
