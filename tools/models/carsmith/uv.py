"""Where a paint face finds its colour: one flat cell a colour in a strip the renderer fills (lacquer.py)."""
import numpy as np


class Sheet(object):
    """uv of a named colour. A name the car does not define (hood, roof, flank ...) is the body's lacquer."""

    def __init__(self, car):
        import lacquer
        self.names = lacquer.names(car)

    def __call__(self, name, p, side=None):
        i = self.names.index(name) if name in self.names else 0
        return np.tile([(i + .5) / len(self.names), .5], (np.asarray(p, float).size // 3, 1))
