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
