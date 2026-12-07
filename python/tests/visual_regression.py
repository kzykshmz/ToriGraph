"""Reusable visual regression & perceptual diff utilities for ToriGraph exports (PNG / PDF).

Supports:
  - Rasterizing vector PDF exports via PyMuPDF (`fitz`) at arbitrary DPI
  - Computing pixel RMSE, channel max delta, non-white ink coverage, and diff ratio
  - Generating red-highlighted diff heatmap PNGs for rapid visual triage
  - Golden baseline comparison (`TORIGRAPH_UPDATE_GOLDENS=1` refreshes baselines)
  - numpy-based, shift-tolerant comparison for golden galleries (`compare_shift_tolerant`):
    a pixel only counts when no pixel within `shift_px` in the other image explains it, so
    sub-pixel font placement does not fail a test while a missing label or line does.
    Needs numpy plus Pillow *or* PyMuPDF (the Pillow-based helpers above need Pillow).
"""
from __future__ import annotations

import math
import os
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Optional, Tuple

try:
    from PIL import Image, ImageChops
except ImportError:  # the numpy helpers at the end fall back to PyMuPDF
    Image = ImageChops = None  # type: ignore[assignment]


@dataclass(frozen=True)
class ImageDiffMetrics:
    width: int
    height: int
    rmse: float
    max_channel_delta: int
    differing_pixel_ratio: float
    ink_ratio_actual: float
    ink_ratio_reference: float
    diff_heatmap_path: Optional[Path] = None


def load_rgb_image(path: Path, pdf_dpi: int = 300) -> Image.Image:
    """Load a PNG/BMP/TIFF or rasterize page 0 of a PDF as a white-composited RGB image."""
    suffix = path.suffix.lower()
    if suffix == ".pdf":
        try:
            import pymupdf
        except ImportError:
            import fitz as pymupdf  # type: ignore[no-redef]

        doc = pymupdf.open(str(path))
        try:
            page = doc.load_page(0)
            pix = page.get_pixmap(dpi=pdf_dpi, alpha=False)
            return Image.frombytes("RGB", (pix.width, pix.height), pix.samples)
        finally:
            doc.close()

    with Image.open(path) as raw:
        if raw.mode in ("RGBA", "LA") or (raw.mode == "P" and "transparency" in raw.info):
            rgba = raw.convert("RGBA")
            bg = Image.new("RGBA", rgba.size, (255, 255, 255, 255))
            return Image.alpha_composite(bg, rgba).convert("RGB")
        return raw.convert("RGB")


def compute_ink_ratio(img: Image.Image, white_threshold: int = 248) -> float:
    """Fraction of pixels whose minimum RGB channel is darker than `white_threshold`."""
    rgb = img.convert("RGB")
    total = rgb.width * rgb.height
    if total == 0:
        return 0.0
    raw = rgb.tobytes()
    ink = 0
    for i in range(0, len(raw), 3):
        if raw[i] < white_threshold or raw[i + 1] < white_threshold or raw[i + 2] < white_threshold:
            ink += 1
    return ink / float(total)


def compare_images(
    actual: Image.Image,
    reference: Image.Image,
    *,
    resize_to_reference: bool = True,
    channel_tolerance: int = 16,
    diff_heatmap_path: Optional[Path] = None,
) -> ImageDiffMetrics:
    """Compare two RGB images and optionally write a red-highlighted diff heatmap PNG."""
    ref_rgb = reference.convert("RGB")
    act_rgb = actual.convert("RGB")
    if act_rgb.size != ref_rgb.size:
        if not resize_to_reference:
            raise ValueError(f"Image size mismatch: actual={act_rgb.size} vs reference={ref_rgb.size}")
        act_rgb = act_rgb.resize(ref_rgb.size, Image.Resampling.BOX)

    diff = ImageChops.difference(act_rgb, ref_rgb)
    w, h = ref_rgb.size
    total_px = max(1, w * h)

    diff_raw = diff.tobytes()
    sq_sum = 0.0
    max_delta = 0
    diff_px = 0
    for i in range(0, len(diff_raw), 3):
        dr = diff_raw[i]
        dg = diff_raw[i + 1]
        db = diff_raw[i + 2]
        sq_sum += float(dr * dr + dg * dg + db * db)
        m = dr if dr >= dg else dg
        if db > m:
            m = db
        if m > max_delta:
            max_delta = m
        if m > channel_tolerance:
            diff_px += 1

    rmse = math.sqrt(sq_sum / float(total_px * 3))
    diff_ratio = diff_px / float(total_px)

    if diff_heatmap_path is not None:
        diff_heatmap_path.parent.mkdir(parents=True, exist_ok=True)
        gray_raw = ref_rgb.convert("L").tobytes()
        heat_buf = bytearray(w * h * 3)
        p_idx = 0
        for g_val in gray_raw:
            dr = diff_raw[p_idx]
            dg = diff_raw[p_idx + 1]
            db = diff_raw[p_idx + 2]
            m = max(dr, dg, db)
            if m > channel_tolerance:
                c = max(0, 60 - m // 2)
                heat_buf[p_idx] = 255
                heat_buf[p_idx + 1] = c
                heat_buf[p_idx + 2] = c
            else:
                faded = 180 + (g_val * 75) // 255
                heat_buf[p_idx] = faded
                heat_buf[p_idx + 1] = faded
                heat_buf[p_idx + 2] = faded
            p_idx += 3
        Image.frombytes("RGB", (w, h), bytes(heat_buf)).save(diff_heatmap_path)

    return ImageDiffMetrics(
        width=w,
        height=h,
        rmse=rmse,
        max_channel_delta=max_delta,
        differing_pixel_ratio=diff_ratio,
        ink_ratio_actual=compute_ink_ratio(act_rgb),
        ink_ratio_reference=compute_ink_ratio(ref_rgb),
        diff_heatmap_path=diff_heatmap_path,
    )


def assert_matches_golden(
    actual_path: Path,
    golden_path: Path,
    *,
    diff_dir: Optional[Path] = None,
    max_rmse: float = 4.0,
    max_diff_ratio: float = 0.005,
    channel_tolerance: int = 16,
    pdf_dpi: int = 300,
) -> Tuple[bool, Optional[ImageDiffMetrics]]:
    """Compare `actual_path` against `golden_path` (or write `golden_path` when updating)."""
    actual_img = load_rgb_image(actual_path, pdf_dpi=pdf_dpi)
    if os.environ.get("TORIGRAPH_UPDATE_GOLDENS", "").strip() == "1" or not golden_path.exists():
        if os.environ.get("TORIGRAPH_UPDATE_GOLDENS", "").strip() == "1":
            golden_path.parent.mkdir(parents=True, exist_ok=True)
            actual_img.save(golden_path)
            return True, None
        raise FileNotFoundError(
            f"Golden baseline missing: {golden_path} (re-run with TORIGRAPH_UPDATE_GOLDENS=1 to create)"
        )

    ref_img = load_rgb_image(golden_path, pdf_dpi=pdf_dpi)
    diff_out = (diff_dir / f"{golden_path.stem}_diff.png") if diff_dir else None
    metrics = compare_images(
        actual_img,
        ref_img,
        resize_to_reference=False,
        channel_tolerance=channel_tolerance,
        diff_heatmap_path=diff_out,
    )
    ok = metrics.rmse <= max_rmse and metrics.differing_pixel_ratio <= max_diff_ratio
    if not ok:
        raise AssertionError(
            f"Visual regression vs {golden_path.name}: RMSE={metrics.rmse:.2f} (max {max_rmse}), "
            f"diff_ratio={metrics.differing_pixel_ratio:.4%} (max {max_diff_ratio:.4%}), "
            f"heatmap={metrics.diff_heatmap_path}"
        )
    return True, metrics


# ---------------------------------------------------------------------------
# numpy-based, shift-tolerant comparison (Pillow optional)
# ---------------------------------------------------------------------------


def array_backend_missing() -> Optional[str]:
    """Why :func:`load_rgb_array` cannot work here, or ``None`` when it can."""
    try:
        import numpy  # noqa: F401
    except ImportError:
        return "numpy is not installed"
    if Image is not None:
        return None
    try:
        import pymupdf  # noqa: F401
    except ImportError:
        try:
            import fitz  # noqa: F401
        except ImportError:
            return "neither Pillow nor PyMuPDF is installed"
    return None


def _pymupdf() -> Any:
    try:
        import pymupdf
    except ImportError:
        import fitz as pymupdf  # type: ignore[no-redef]
    return pymupdf


def load_rgb_array(path: Path) -> Any:
    """Read a PNG (or other raster) as an ``(h, w, 3)`` uint8 array, alpha composited on white."""
    import numpy as np

    if Image is not None:
        with Image.open(path) as raw:
            rgba = np.asarray(raw.convert("RGBA"), dtype=np.uint8)
    else:
        pm = _pymupdf()
        pix = pm.Pixmap(str(path))
        if pix.colorspace is None or pix.colorspace.n != 3:
            pix = pm.Pixmap(pm.csRGB, pix)
        flat = np.frombuffer(pix.samples, dtype=np.uint8).reshape(pix.height, pix.stride)
        arr = flat[:, : pix.width * pix.n].reshape(pix.height, pix.width, pix.n)
        if pix.alpha:
            rgba = arr
        else:
            alpha = np.full(arr.shape[:2] + (1,), 255, dtype=np.uint8)
            rgba = np.concatenate([arr[:, :, :3], alpha], axis=2)
    rgb = rgba[:, :, :3].astype(np.float32)
    a = rgba[:, :, 3:4].astype(np.float32) / 255.0
    return np.clip(rgb * a + 255.0 * (1.0 - a) + 0.5, 0, 255).astype(np.uint8)


def save_rgb_array(path: Path, arr: Any) -> Path:
    """Write an ``(h, w, 3)`` uint8 array as PNG with Pillow or PyMuPDF."""
    import numpy as np

    path.parent.mkdir(parents=True, exist_ok=True)
    data = np.ascontiguousarray(arr, dtype=np.uint8)
    if Image is not None:
        Image.fromarray(data, "RGB").save(path)
    else:
        pm = _pymupdf()
        h, w = data.shape[:2]
        pm.Pixmap(pm.csRGB, w, h, data.tobytes(), False).save(str(path))
    return path


def _neighbourhood(arr: Any, radius: int, reducer: Any) -> Any:
    """Per-channel min/max over a (2r+1)x(2r+1) window (edge pixels repeat)."""
    import numpy as np

    if radius <= 0:
        return arr
    h, w = arr.shape[:2]
    padded = np.pad(arr, ((radius, radius), (radius, radius), (0, 0)), mode="edge")
    out = arr.copy()
    for dy in range(2 * radius + 1):
        for dx in range(2 * radius + 1):
            out = reducer(out, padded[dy : dy + h, dx : dx + w])
    return out


@dataclass(frozen=True)
class ShiftTolerantDiff:
    width: int
    height: int
    rmse: float
    max_channel_delta: int
    differing_pixels: int
    differing_pixel_ratio: float
    unexplained_pixels: int
    unexplained_pixel_ratio: float
    ink_ratio_actual: float
    ink_ratio_reference: float

    def summary(self) -> str:
        return (
            f"{self.width}x{self.height}px, unexplained={self.unexplained_pixels}px "
            f"({self.unexplained_pixel_ratio:.4%}), plain diff={self.differing_pixels}px "
            f"({self.differing_pixel_ratio:.4%}), RMSE={self.rmse:.2f}, "
            f"max delta={self.max_channel_delta}, ink {self.ink_ratio_reference:.3%} -> "
            f"{self.ink_ratio_actual:.3%}"
        )


def ink_ratio_array(arr: Any, white_threshold: int = 248) -> float:
    """Fraction of pixels with any channel darker than ``white_threshold``."""
    if arr.size == 0:
        return 0.0
    return float((arr.min(axis=2) < white_threshold).mean())


def compare_shift_tolerant(
    actual: Any,
    reference: Any,
    *,
    channel_tolerance: int = 64,
    shift_px: int = 1,
) -> Tuple[ShiftTolerantDiff, Any, Any]:
    """Compare two same-size RGB arrays, forgiving shifts of up to ``shift_px`` pixels.

    A pixel is *unexplained* when its value lies more than ``channel_tolerance`` outside the
    range spanned by the other image's ``(2*shift_px+1)**2`` neighbourhood, checked both
    ways (ink that appeared and ink that vanished).  Returns the metrics, the unexplained
    mask and the plain-difference mask (both ``(h, w)`` bool arrays).
    """
    import numpy as np

    if actual.shape != reference.shape:
        raise ValueError(f"Image size mismatch: actual={actual.shape} vs reference={reference.shape}")
    act = actual.astype(np.int16)
    ref = reference.astype(np.int16)
    diff = np.abs(act - ref)
    max_delta = diff.max(axis=2)
    plain = max_delta > channel_tolerance

    def outside(x: Any, y: Any) -> Any:
        lo = _neighbourhood(y, shift_px, np.minimum)
        hi = _neighbourhood(y, shift_px, np.maximum)
        excess = np.maximum(lo - x, x - hi)
        return excess.max(axis=2) > channel_tolerance

    unexplained = plain & (outside(act, ref) | outside(ref, act))
    h, w = max_delta.shape
    total = max(1, h * w)
    metrics = ShiftTolerantDiff(
        width=w,
        height=h,
        rmse=float(np.sqrt((diff.astype(np.float64) ** 2).mean())) if diff.size else 0.0,
        max_channel_delta=int(max_delta.max()) if max_delta.size else 0,
        differing_pixels=int(plain.sum()),
        differing_pixel_ratio=float(plain.sum()) / total,
        unexplained_pixels=int(unexplained.sum()),
        unexplained_pixel_ratio=float(unexplained.sum()) / total,
        ink_ratio_actual=ink_ratio_array(actual),
        ink_ratio_reference=ink_ratio_array(reference),
    )
    return metrics, unexplained, plain


def diff_heatmap_array(reference: Any, unexplained: Any, plain: Any) -> Any:
    """Faded reference with plain differences in orange and unexplained ones in red."""
    import numpy as np

    gray = reference.astype(np.float32).mean(axis=2)
    faded = (180.0 + gray * (75.0 / 255.0)).astype(np.uint8)
    heat = np.repeat(faded[:, :, None], 3, axis=2)
    heat[plain] = (255, 170, 0)
    heat[unexplained] = (230, 0, 0)
    return heat


def side_by_side_array(*images: Any, gap: int = 8) -> Any:
    """Place images left to right on white (expected | actual | heatmap)."""
    import numpy as np

    h = max(img.shape[0] for img in images)
    w = sum(img.shape[1] for img in images) + gap * (len(images) - 1)
    canvas = np.full((h, w, 3), 255, dtype=np.uint8)
    x = 0
    for img in images:
        canvas[: img.shape[0], x : x + img.shape[1]] = img
        x += img.shape[1] + gap
    return canvas
