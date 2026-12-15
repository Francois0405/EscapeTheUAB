"""V7.5: la cabeza de las flechas de sangre apunta hacia ARRIBA en la imagen.

El modelo NavSignModel (src/rendering/NavSigns.h) asume `kArrowHeadLocal = (0,-1)`: la UV del quad mapea la fila 0 de la
imagen a y=-1, asi que la cabeza dibujada arriba en la imagen queda en -Y local. Si alguien cambia las texturas por otras
con la flecha en otra orientacion, este test avisa antes de que las flechas del laberinto apunten mal.
"""
import pathlib
import unittest

import numpy as np
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[1]
TEXTURES = sorted((ROOT / "assets" / "textures" / "navigation").glob("blood_arrow_0?.png"))


def ink_mask(path):
    img = Image.open(path).convert("RGBA")
    rgba = np.asarray(img).astype(float)
    alpha = rgba[..., 3] / 255.0
    if alpha.min() < 0.99:
        return alpha > 0.35
    luminance = rgba[..., :3].mean(axis=2)
    return luminance < luminance.max() - 40


class ArrowTextureOrientation(unittest.TestCase):
    def test_four_variants_exist(self):
        self.assertEqual(len(TEXTURES), 4)

    def test_head_points_up_in_image(self):
        for path in TEXTURES:
            mask = ink_mask(path)
            rows = np.where(mask.any(axis=1))[0]
            self.assertGreater(len(rows), 10, path.name)
            widths = mask.sum(axis=1)
            top, bottom = rows[0], rows[-1]
            mid = (top + bottom) // 2
            upper = widths[top:mid].sum()
            lower = widths[mid:bottom + 1].sum()
            self.assertGreater(upper, lower, f"{path.name}: la cabeza debe estar en la mitad superior")


if __name__ == "__main__":
    unittest.main()
