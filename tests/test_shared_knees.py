"""Run with uv run --with numpy,pillow,scipy python tests/test_shared_knees.py."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
try:
    import numpy as np
    from re6_stockings import positions, shared_knees
except ModuleNotFoundError as exc:
    if exc.name not in ('numpy', 'PIL', 'scipy'):
        raise
    raise unittest.SkipTest('requires numpy, pillow and scipy') from exc


class SharedKnees(unittest.TestCase):
    def test_mirrored_height_is_independent_of_triangle_order(self):
        uv = np.array([[0., 0.], [1., 0.], [0., 1.]])
        left = np.array([[-6., 54., 2.], [-8., 54., 2.], [-6., 46., 2.]])
        right = left * [-1, 1, 1] + [0, 1, .4]
        tris = [(left, uv), (right, uv)]
        for order in (tris, tris[::-1]):
            pos, _, inside = positions(order, 32, 32)
            band, corrected = shared_knees(order, pos, inside)
            np.testing.assert_array_equal(band, inside)
            np.testing.assert_allclose(corrected[:, 1], 54.5 - (np.where(inside)[0]+.5)/4)
            np.testing.assert_allclose(corrected[:, 2], 2.2)
            np.testing.assert_array_equal(np.sign(corrected[:, 0]), np.sign(pos[band][:, 0]))

    def test_unshared_texels_are_preserved(self):
        tris = [(np.array([[-6., 54., 2.], [-8., 54., 2.], [-6., 46., 2.]]),
                 np.array([[0., 0.], [1., 0.], [0., 1.]]))]
        pos, _, inside = positions(tris, 32, 32)
        band, corrected = shared_knees(tris, pos, inside)
        np.testing.assert_array_equal(corrected, pos[band])


if __name__ == '__main__':
    unittest.main()
