"""Live regressions for SVG files, copied graphs, tick numbers and Excel texts (round 11)."""

from __future__ import annotations

import re
import warnings
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path
from typing import Any, Dict, Iterator, List

import pytest

import torigraph as tg

SVG = "{http://www.w3.org/2000/svg}"


@pytest.fixture()
def app(tg_app: tg.Session) -> Iterator[tg.Session]:
    tg_app.new_project(force=True)
    yield tg_app
    tg_app.new_project(force=True)


def _svg(graph: Any, path: Path) -> ET.Element:
    graph.export(str(path))
    return ET.parse(path).getroot()


def _shapes_outside_clips(node: ET.Element, color: str, fill: str = "") -> int:
    """Number of shapes filled with ``color`` that no clip path cuts."""
    if "clip-path" in node.attrib:
        return 0
    fill = node.get("fill", fill)
    shape = node.tag in {SVG + t for t in ("path", "ellipse", "circle", "rect", "polygon")}
    inside = sum(_shapes_outside_clips(child, color, fill) for child in node)
    return inside + (shape and fill.lower() == color)


def _axis_numbers(graph: Any, path: Path) -> List[str]:
    """The numbers written in the figure, from left to right along the X axis."""
    root = _svg(graph, path)
    found = []
    for group in root.iter(SVG + "g"):
        m = re.match(r"matrix\(1,0,0,1,([\d.-]+),([\d.-]+)\)", group.get("transform", ""))
        for text in group.findall(SVG + "text") if m else []:
            if m and re.fullmatch(r"\s*-?\d[\d.]*(e[+-]\d+)?\s*", text.text or ""):
                found.append((float(m.group(2)), float(m.group(1)), (text.text or "").strip()))
    low = max(y for y, _, _ in found)
    return [t for y, x, t in sorted(found, key=lambda f: f[1]) if y > low - 6]


# -- R11-interop-3: symbols on the frame -------------------------------------------------------


def test_symbols_on_the_frame_are_whole_in_svg(app: tg.Session, tmp_path: Path) -> None:
    app.create_table("T", data={"x": [0, 2, 5, 10, 14], "y": [5, 10, 0, 4, 5]})
    g = app.plot_xy("T", "x", ["y"], style="scatter")
    g.set_curve_style(0, symbol_size=16, color="#12ab34")
    g.set_axis("x", min=0, max=10)
    g.set_axis("y", min=0, max=10)
    # the four points on the frame, none for the one at x = 14
    assert _shapes_outside_clips(_svg(g, tmp_path / "s.svg"), "#12ab34") == 4


# -- R11-interop-4: fonts of Japanese texts in SVG ---------------------------------------------


def test_svg_names_the_font_of_the_kana(app: tg.Session, tmp_path: Path) -> None:
    app.create_table("T", data={"x": [0, 1, 2], "y": [0, 1, 2]})
    g = app.plot_xy("T", "x", ["y"])
    g.set_axis("x", title="ひずみ & 応力 <i>ε</i>")
    g.set_axis("y", title="Stress / MPa")
    fonts: Dict[str, List[str]] = {}
    for text in _svg(g, tmp_path / "f.svg").iter(SVG + "text"):
        names = [n.strip().strip("'") for n in text.get("font-family", "").split(",")]
        fonts[(text.text or "").strip()] = names
    kana = [names for t, names in fonts.items() if "ひずみ" in t]
    assert kana and all(n[0] == "Arial" and len(n) > 1 for n in kana), fonts
    assert all("Arial" not in n[1:] for n in kana)
    # a text that Arial can write stays as it was
    assert fonts["Stress / MPa"] == ["Arial"] and fonts["1.0"] == ["Arial"]


# -- R11-regr10-2: fits in an inset ------------------------------------------------------------


@pytest.mark.parametrize("fit", ["linear", "polynomial", "nonlinear"])
def test_batch_clone_leaves_the_fit_out_of_the_inset(app: tg.Session, tmp_path: Path, fit: str) -> None:
    x = list(range(1, 21))
    app.create_table("A", data={"x": x, "y": [v * v for v in x]})
    app.create_table("B", data={"x": x, "y": [900 - v for v in x]})
    g = app.plot_xy("A", "x", ["y"], style="scatter")
    if fit == "linear":
        app.fit_linear(graph=g.name, curve=0)
    elif fit == "polynomial":
        app.fit_polynomial(graph=g.name, curve=0, order=2)
    else:
        app.fit_nonlinear(graph=g.name, curve=0, model="ExpDecay1")
    g.add_inset(x_min=2, x_max=5)
    assert [len(layer["curves"]) for layer in g.info()["layers"]] == [2, 2]

    def clone_counts(name: str) -> List[int]:
        with warnings.catch_warnings(record=True) as caught:
            warnings.simplefilter("always")
            made = app.graph(name).batch_clone(["B"])["cloned_graphs"][0]
        assert any("Fit" in str(w.message) for w in caught)
        made = made if isinstance(made, str) else made["name"]
        return [len(layer["curves"]) for layer in app.graph(made).info()["layers"]]

    assert clone_counts(g.name) == [1, 1]
    path = tmp_path / "p.sciprj"
    app.save_project(str(path))
    app.open_project(str(path), force=True)
    assert clone_counts(g.name) == [1, 1]


# -- R11-regr10-3: digits chosen by the program ------------------------------------------------


def test_digits_not_given_follow_the_range(app: tg.Session, tmp_path: Path) -> None:
    app.create_table("T", data={"x": [0.1, 1, 10, 100, 1000], "y": [1, 2, 3, 4, 5]})
    svg = tmp_path / "n.svg"

    def new(**axis: Any) -> Any:
        g = app.plot_xy("T", "x", ["y"], style="scatter")
        g.set_axis("x", **axis)
        g.set_axis("x", tick_format="decimal")
        return g

    decades = ["0.01", "0.10", "1.00", "10.00", "100.00", "1000.00"]
    g = new(scale="log10", min=1, max=1000)
    assert _axis_numbers(g, svg) == ["1", "10", "100", "1000"]
    g.set_axis("x", min=0.01, max=1000)
    assert _axis_numbers(g, svg) == decades
    g.set_axis("x", min=1, max=1000)
    assert _axis_numbers(g, svg) == ["1", "10", "100", "1000"]

    # also after opening the project, in a copy and after Undo
    name = g.name
    path = tmp_path / "p.sciprj"
    app.save_project(str(path))
    app.open_project(str(path), force=True)
    copy = app.clone_window(name)
    copy = getattr(copy, "name", None) or copy["name"]
    app.graph(name).set_title("t")
    app.graph(name).undo()
    for each in (name, copy):
        g = app.graph(each)
        assert _axis_numbers(g, svg) == ["1", "10", "100", "1000"]
        g.set_axis("x", min=0.01, max=1000)
        assert _axis_numbers(g, svg) == decades, each

    g = new(min=0, max=1000)
    g.set_axis("x", min=0, max=1e-6)
    numbers = _axis_numbers(g, svg)
    assert len(numbers) > 2 and len(set(numbers)) == len(numbers), numbers
    g = new(min=0, max=1000)
    g.set_axis("x", tick_format="scientific")
    g.set_axis("x", min=1000, max=1000.05)
    numbers = _axis_numbers(g, svg)
    assert len(numbers) > 2 and len(set(numbers)) == len(numbers), numbers


def test_digits_given_by_the_user_stay(app: tg.Session, tmp_path: Path) -> None:
    app.create_table("T", data={"x": [0.1, 1, 10, 100, 1000], "y": [1, 2, 3, 4, 5]})
    for first in ({}, {"tick_format": "decimal"}):
        g = app.plot_xy("T", "x", ["y"], style="scatter")
        g.set_axis("x", scale="log10", min=1, max=1000)
        if first:
            g.set_axis("x", **first)
        g.set_axis("x", tick_format="decimal", precision=0)
        g.set_axis("x", min=0.01, max=1000)
        assert _axis_numbers(g, tmp_path / "u.svg") == ["0", "0", "1", "10", "100", "1000"]


# -- lead of R11: an inset made while the page is shown small ----------------------------------


@pytest.mark.parametrize("how", [{}, {"rect": [0.5, 0.1, 0.4, 0.4]}, {"rect": [150, 60, 90, 80]}])
def test_inset_does_not_depend_on_the_zoom(app: tg.Session, tmp_path: Path, how: Any) -> None:
    x = list(range(1, 21))
    app.create_table("T", data={"x": x, "y": [v * v for v in x]})

    def frames(g: Any) -> List[float]:
        g.export(str(tmp_path / "i.svg"))
        text = (tmp_path / "i.svg").read_text(encoding="utf-8")
        n = r'="([\d.]+)"'
        found = re.findall(rf"<clipPath[^>]*><rect x{n} y{n} width{n} height{n}", text)
        return [float(v) for rect in found for v in rect]

    places = []
    for zoom in (1.0, 0.5, 0.25):
        g = app.plot_xy("T", "x", ["y"], style="scatter")
        g.set_page_size(85, 85)
        app.call("graph.set_page_size", graph=g.name, width=85, height=85, unit="mm", zoom=zoom)
        g.add_inset(x_min=2, x_max=5, **how)
        places.append(frames(g))
        assert g.info()["page_zoom"] == pytest.approx(zoom)
        g.undo()
        assert len(frames(g)) == 4 and g.info()["page_zoom"] == pytest.approx(zoom)
        app.redo(graph=g.name)
        assert frames(g) == pytest.approx(places[-1], abs=2.5)
    assert len(places[0]) == 8
    for small in places[1:]:
        assert small == pytest.approx(places[0], abs=2.5)


# -- lead of R11: characters that Excel writes as _xHHHH_ --------------------------------------


def _write_xlsx(path: Path, cells: str, strings: str) -> Path:
    main = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
    rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
    pkg = "http://schemas.openxmlformats.org/package/2006/relationships"
    parts = {
        "xl/workbook.xml": f'<workbook xmlns="{main}" xmlns:r="{rel}"><sheets>'
        '<sheet name="S" sheetId="1" r:id="r1"/></sheets></workbook>',
        "xl/_rels/workbook.xml.rels": f'<Relationships xmlns="{pkg}">'
        f'<Relationship Id="r1" Type="{rel}/worksheet" Target="worksheets/sheet1.xml"/>'
        f'<Relationship Id="r2" Type="{rel}/sharedStrings" Target="sharedStrings.xml"/>'
        "</Relationships>",
        "xl/sharedStrings.xml": f'<sst xmlns="{main}">{strings}</sst>',
        "xl/worksheets/sheet1.xml": f'<worksheet xmlns="{main}"><sheetData>{cells}</sheetData></worksheet>',
    }
    with zipfile.ZipFile(path, "w") as z:
        for name, text in parts.items():
            z.writestr(name, text)
    return path


def test_escaped_characters_of_excel_texts(app: tg.Session, tmp_path: Path) -> None:
    texts = ["a_x000D_\nb", "_x005F_x000D_", "x_x00E9_y", "_x12_ _x00G0_"]
    strings = "".join(f'<si><t xml:space="preserve">{t}</t></si>' for t in ["name", *texts])
    cells = "".join(f'<row r="{i + 1}"><c r="A{i + 1}" t="s"><v>{i}</v></c></row>' for i in range(5))
    table = app.import_xlsx(_write_xlsx(tmp_path / "e.xlsx", cells, strings))[0]
    assert table.get_column("A")[1:] == ["a\nb", "_x000D_", "x\u00e9y", "_x12_ _x00G0_"]
