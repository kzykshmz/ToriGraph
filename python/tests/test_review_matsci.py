"""Regression tests of the review: VASP files, XRD, tensile, Kissinger and survival analyses."""

from __future__ import annotations

import math

import pytest

pytestmark = pytest.mark.app


def _table(t):
    return {c["name"]: t.get_column(c["index"]) for c in t.info()["columns"]}


# --- VASP: band structure and density of states ------------------------------------------------

EF, VBM, CBM = 5.6, 5.0, 6.2  # a semiconductor: E_F of DOSCAR lies in the gap
HEAD = "  1  1  1  %d\n 0.1 0.2E-9 0.2E-9 0.2E-9 0.5E-15\n 1.0E-4\n CAR\n Test\n"


def _eigenval(path):
    out = [HEAD % 1, "  4  11  2\n"]
    for k in range(11):
        c = math.cos(math.pi * k / 10)
        out.append("\n %.7E 0.0 0.0 0.1\n" % (0.05 * k))
        out.append("  1  %.6f  1.0\n  2  %.6f  0.0\n" % (VBM - 0.5 + 0.5 * c, CBM + 0.5 + 0.5 * c))
    path.write_text("".join(out), encoding="ascii")
    return str(path)


def _doscar(path, energies, total, orbitals=None, ef=EF):
    line = "%16.8f%16.8f%5d%16.8f%16.8f\n" % (energies[-1], energies[0], len(energies), ef, 1.0)
    out = [HEAD % 1, line]
    out += ["%11.3f %s\n" % (e, " ".join("%.4E" % v for v in total(e))) for e in energies]
    if orbitals:
        out.append(line)
        out += ["%11.3f %s\n" % (e, " ".join("%.4E" % v for v in orbitals(e))) for e in energies]
    path.write_text("".join(out), encoding="ascii")
    return str(path)


def _gap_doscar(path):
    energies = [round(0.1 * i, 3) for i in range(0, 121)]
    return _doscar(path, energies, lambda e: [0.0 if VBM < e < CBM else 1.0, 0.0])


@pytest.mark.parametrize("bands_from", ["table", "file"])
@pytest.mark.parametrize("dos_from", ["table", "file"])
@pytest.mark.parametrize("given", [{}, {"fermi_energy": 0.0}])
def test_bands_and_dos_share_the_fermi_energy_of_the_doscar(tg_app, tmp_path, bands_from, dos_from, given):
    # with an imported DOS table the bands were shifted by the top of the valence band instead
    eigenval, doscar = _eigenval(tmp_path / "EIGENVAL"), _gap_doscar(tmp_path / "DOSCAR")
    args = {"eigenval_path": eigenval} if bands_from == "file" else {"band_table": tg_app.import_csv(eigenval)}
    args.update({"doscar_path": doscar} if dos_from == "file" else {"dos_table": tg_app.import_csv(doscar)})
    r = tg_app.plot_vasp_band_dos(**args, **given)
    assert r["fermi_energy_ev"] == pytest.approx(EF)
    bands = list(_table(tg_app.table(r["band_table"])).values())
    assert max(bands[1]) == pytest.approx(VBM - EF)
    assert min(bands[2]) == pytest.approx(CBM - EF)
    energy, dos = list(_table(tg_app.table(r["dos_table"])).values())[:2]
    gap = [e for e, d in zip(energy, dos) if d == 0]
    assert (min(gap), max(gap)) == pytest.approx((VBM + 0.1 - EF, CBM - 0.1 - EF))


def test_bands_and_dos_keep_the_energies_of_a_table_without_fermi_energy(tg_app, tmp_path):
    # the result table of an earlier plot is relative to E_F already
    eigenval, doscar = _eigenval(tmp_path / "EIGENVAL"), _gap_doscar(tmp_path / "DOSCAR")
    bands = tg_app.plot_vasp_bands(eigenval_path=eigenval, fermi_energy=EF)["table"]
    r = tg_app.plot_vasp_band_dos(tg_app.table(bands), tg_app.import_csv(doscar))
    assert max(list(_table(tg_app.table(r["band_table"])).values())[1]) == pytest.approx(VBM - EF)
    energy, dos = list(_table(tg_app.table(r["dos_table"])).values())[:2]
    assert min(e for e, d in zip(energy, dos) if d == 0) == pytest.approx(VBM + 0.1 - EF)


def test_k_distance_of_an_eigenval_comes_with_a_notice(tg_app, tmp_path):
    # EIGENVAL has no lattice vectors: the distances are those of the fractional coordinates
    eigenval, doscar = _eigenval(tmp_path / "EIGENVAL"), _gap_doscar(tmp_path / "DOSCAR")
    imported = tg_app.import_csv(eigenval)
    for r in (
        tg_app.plot_vasp_bands(eigenval_path=eigenval),
        tg_app.plot_vasp_bands(imported),
        tg_app.plot_vasp_band_dos(eigenval_path=eigenval, doscar_path=doscar),
    ):
        assert "EIGENVAL" in r["notice"]
    own = tg_app.create_table({"k": [0, 1, 2], "b1": [-1, -2, -1], "b2": [1, 2, 1]})
    assert "notice" not in tg_app.plot_vasp_bands(own)


# --- VASP: orbitals of an f element --------------------------------------------------------------

ENERGIES = [round(-10 + 0.1 * i, 3) for i in range(201)]
PEAKS = {"s": (1.0, -8.0, 0.5), "p": (3.0, -5.0, 0.8), "d": (5.0, -2.0, 0.6), "f": (7.0, -1.0, 0.3)}


def _orbital(o, e):
    height, centre, width = PEAKS[o]
    return height * math.exp(-(((e - centre) / width) ** 2))


def _split(o, e):  # s, 3 p, 5 d, 7 f: LORBIT = 11
    n = {"s": 1, "p": 3, "d": 5, "f": 7}[o]
    return [_orbital(o, e) / n] * n


def _spinor(m):  # total, mx, my, mz: spin-orbit coupling
    return [m, 0.3 * m, 0.0, -0.6 * m]


LAYOUTS = {
    "LORBIT10": (False, lambda e, oo: [_orbital(o, e) for o in oo]),
    "LORBIT10 spin": (True, lambda e, oo: [x for o in oo for x in [_orbital(o, e) / 2] * 2]),
    "LORBIT11": (False, lambda e, oo: [x for o in oo for x in _split(o, e)]),
    "LORBIT11 spin": (True, lambda e, oo: [y for o in oo for x in _split(o, e) for y in [x / 2] * 2]),
    "LORBIT10 spin-orbit": (False, lambda e, oo: [x for o in oo for x in _spinor(_orbital(o, e))]),
    "LORBIT10 spin-orbit not magnetic": (
        False,
        lambda e, oo: [x for o in oo for x in (_orbital(o, e), 0.0, 0.0, 0.0)],
    ),
    "LORBIT11 spin-orbit": (False, lambda e, oo: [y for o in oo for x in _split(o, e) for y in _spinor(x)]),
}


@pytest.mark.parametrize("orbitals", ["spd", "spdf"])
@pytest.mark.parametrize("layout", LAYOUTS)
def test_doscar_orbitals_of_every_layout(tg_app, tmp_path, layout, orbitals):
    # 5 and 9 columns were dropped, f was never read, 17 columns with spin-orbit were taken for LORBIT = 11
    spin, columns = LAYOUTS[layout]

    def total(e):
        t = sum(_orbital(o, e) for o in orbitals)
        return [t / 2, t / 2, 0.0, 0.0] if spin else [t, 0.0]

    path = _doscar(tmp_path / "DOSCAR", ENERGIES, total, lambda e: columns(e, orbitals), ef=0.5)
    t = _table(tg_app.import_csv(path))
    ends = ("_up", "_dw") if spin else ("",)
    assert [c for c in t if c.startswith("PDOS_")][: 3 * len(ends)] == [
        "PDOS_" + o + end for end in ends for o in "spd"
    ]
    assert sum(c.startswith("PDOS_") for c in t) == len(orbitals) * len(ends)
    for o in orbitals:
        for end in ends:
            want = [_orbital(o, e) / len(ends) for e in ENERGIES]
            assert t["PDOS_" + o + end] == pytest.approx(want, abs=2e-3), o + end
    r = tg_app.plot_vasp_dos(doscar_path=path)
    assert r["d_band_center_ev"] == pytest.approx(-2.5, abs=1e-3)


# --- XRD -------------------------------------------------------------------------------------------


def _pattern(app, lines, lo=20.0, hi=95.0, step=0.02, background=200.0):
    """Gaussian lines (2 theta, height, FWHM) without noise."""
    x = [lo + step * i for i in range(int(round((hi - lo) / step)) + 1)]
    y = [background + sum(h * math.exp(-4 * math.log(2) * ((v - c) / w) ** 2) for c, h, w in lines) for v in x]
    return app.plot_xy(app.create_table({"2theta": x, "I": y}), 0, [1])


def _zinc():
    """Zn, Cu K-alpha1, crystallites of 40 nm and a microstrain of 0.001: (103) and (110) are 0.55 deg apart."""
    a, c, lam = 2.665, 4.947, 1.540598
    lines = []
    for h, k, l, height in (
        (0, 0, 2, 3000), (1, 0, 0, 2500), (1, 0, 1, 10000), (1, 0, 2, 1300), (1, 0, 3, 1100),
        (1, 1, 0, 1100), (1, 1, 2, 900), (2, 0, 1, 600),
    ):  # fmt: skip
        d = 1 / math.sqrt(4 / 3 * (h * h + h * k + k * k) / a**2 + l * l / c**2)
        th = math.asin(lam / 2 / d)
        width = math.degrees(0.9 * lam / 10 / 40 / math.cos(th) + 4 * 0.001 * math.tan(th))
        lines.append((math.degrees(2 * th), height, width))
    return lines


def test_xrd_width_of_neighbours_that_overlap_above_half_height(tg_app):
    # the half maximum was looked for beyond the neighbour: 1.23 deg instead of 0.40
    g = _pattern(tg_app, _zinc())
    r = g.analyze_xrd(crystal_system="hcp", c_over_a=1.856, instr_fwhm=0)
    for centre, _, width in _zinc():
        peak = min(r["peaks"], key=lambda p: abs(p["two_theta_deg"] - centre))
        assert peak["two_theta_deg"] == pytest.approx(centre, abs=0.03)
        assert peak["fwhm_deg"] == pytest.approx(width, rel=0.05), centre
    assert r["wh_size_nm"] == pytest.approx(40, rel=0.1)
    assert r["wh_microstrain"] == pytest.approx(0.001, rel=0.15)


@pytest.mark.parametrize("ratio", [1.0, 0.5])
@pytest.mark.parametrize("separation", [1.3, 1.45, 1.6, 2.0])
def test_xrd_width_of_two_lines(tg_app, ratio, separation):
    lines = [(40.0, 10000, 0.4), (40.0 + 0.4 * separation, 10000 * ratio, 0.4)]
    peaks = _pattern(tg_app, lines, 35, 46).analyze_xrd(crystal_system="none", instr_fwhm=0)["peaks"]
    assert len(peaks) == 2
    for p in peaks:
        assert p["fwhm_deg"] == pytest.approx(0.4, rel=0.12)


def test_xrd_width_of_a_line_between_two_neighbours(tg_app):
    lines = [(40.0, 10000, 0.4), (40.56, 10000, 0.4), (41.12, 10000, 0.4)]
    peaks = _pattern(tg_app, lines, 35, 46).analyze_xrd(crystal_system="none", instr_fwhm=0)["peaks"]
    assert [p["fwhm_deg"] for p in peaks] == pytest.approx([0.4] * 3, rel=0.15)


def test_xrd_says_why_a_value_is_missing(tg_app):
    # one line narrower than the instrument: no size, no Williamson-Hall fit, and no reason was given
    g = _pattern(tg_app, [(40.0, 10000, 0.1)], 35, 46)
    r = g.analyze_xrd(crystal_system="none", instr_fwhm=0.2)
    assert r["wh_size_nm"] is None and r["scherrer_size_nm"] is None
    assert any("Williamson-Hall" in n for n in r["notes"])
    assert any("0.2" in n for n in r["notes"])


# --- tensile test ----------------------------------------------------------------------------------


def _tensile(app, name, per_mpa, unit=None, axis=None):
    strain = [0.1 * i / 100 for i in range(101)]
    stress = [71000 * e if e <= 0.004 else 284 + 310 * (1 - math.exp(-18 * (e - 0.004))) for e in strain]
    t = app.create_table({"Strain (%)": [100 * e for e in strain], name: [s * per_mpa for s in stress]})
    if unit:
        t.set_meta(1, units=unit)
    if axis:
        return app.plot_xy(t, 0, [1], xlabel="Strain (%)", ylabel=axis).analyze_tensile()
    return app.analyze_tensile(table=t, x_col=0, y_col=1)


PASCAL = ["N/m^2", "N/m2", "N/m²", "N/m<sup>2</sup>", "N m^-2", "N m<sup>-2</sup>", "Pa"]


@pytest.mark.parametrize("where", ["name", "slash", "unit", "axis"])
@pytest.mark.parametrize("unit", PASCAL)
def test_tensile_pascal_in_every_place(tg_app, unit, where):
    args = {
        "name": ("Stress (%s)" % unit,),
        "slash": ("Stress / %s" % unit,),
        "unit": ("Stress", 1e6, unit),
        "axis": ("s", 1e6, None, "Stress (%s)" % unit),
    }[where]
    r = _tensile(tg_app, *((args + (1e6,)) if len(args) == 1 else args))
    assert r["youngs_modulus_gpa"] == pytest.approx(71, rel=0.02)
    assert r["warnings"] == []


@pytest.mark.parametrize("where", ["name", "bracket", "slash", "unit", "axis"])
@pytest.mark.parametrize("unit,per_mpa", [("kpsi", 0.145038), ("tsi", 0.0647), ("kgf/cm²", 10.19716), ("bar", 10.0)])
def test_tensile_unknown_unit_gives_the_warning(tg_app, unit, per_mpa, where):
    # in the column name or the axis title it was taken for MPa without a word
    args = {
        "name": ("Stress (%s)" % unit, per_mpa),
        "bracket": ("Stress [%s]" % unit, per_mpa),
        "slash": ("Stress / %s" % unit, per_mpa),
        "unit": ("Stress", per_mpa, unit),
        "axis": ("s", per_mpa, None, "Stress (%s)" % unit),
    }[where]
    r = _tensile(tg_app, *args)
    assert r["stress_unit"] == unit
    assert len([w for w in r["warnings"] if "'%s'" % unit in w or "「%s」" % unit in w]) == 1


@pytest.mark.parametrize(
    "name", ["Stress", "Stress (engineering)", "Stress (true)", "Stress [A]", "Stress (sample 2)", "Stress (T6)"]
)
def test_tensile_remark_in_the_name_is_no_unit(tg_app, name):
    r = _tensile(tg_app, name, 1.0)
    assert r["stress_unit"] == "MPa" and r["warnings"] == []
    assert r["youngs_modulus_gpa"] == pytest.approx(71, rel=0.02)


# --- Kissinger and survival ------------------------------------------------------------------------


def test_kissinger_says_that_the_peaks_run_the_wrong_way(tg_app):
    # the peak temperature falls with the heating rate: a negative activation energy without a word
    r = tg_app.analyze_kissinger(heating_rates=[5, 10, 20, 40], peak_temps=[327, 312, 298, 285])
    assert r["ea_kj_mol"] < 0
    assert len(r["notes"]) == 1
    good = tg_app.analyze_kissinger(heating_rates=[5, 10, 20, 40], peak_temps=[285, 298, 312, 327])
    assert good["ea_kj_mol"] > 0 and "notes" not in good


def test_one_survival_curve_says_that_there_is_nothing_to_compare(tg_app):
    t = tg_app.create_table(
        {"t": [1, 2, 3, 4, 5, 6], "e": [1, 1, 0, 1, 0, 1], "one": [1] * 6, "two": [1, 1, 1, 2, 2, 2]}
    )
    for group in ({}, {"group_col": "one"}):
        r = tg_app.kaplan_meier(t, "t", "e", **group)
        assert r["log_rank_p"] is None and "one group" in r["notice"]
    r = tg_app.kaplan_meier(t, "t", "e", group_col="two")
    assert 0 < r["log_rank_p"] < 1 and "notice" not in r
