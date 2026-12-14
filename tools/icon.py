"""Regenerate airVM's native vector icon with airDroid's drawing tools."""
from pathlib import Path
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root.parent / "airDroid/tools/haiku"))
import hvif
from icon_art import Drawing, INK

d = Drawing()
d.shadow([(9, 46), (40, 41), (63, 49), (63, 59), (35, 60)])
# A second screen behind the foreground console.
d.shape([(15, 9), (22, 5), (60, 16), (60, 45), (53, 50), (15, 38)],
        d.gradient('f2f6fc', '7589a1'), INK)
d.shape([(15, 9), (53, 20), (53, 50), (15, 38)], '4788a8', INK)
d.line([(54, 20), (59, 17)], INK)
d.shape([(4, 19), (11, 15), (49, 26), (49, 55), (42, 59), (4, 48)],
        d.gradient('ffffff', '8497aa'), INK)
d.shape([(4, 19), (42, 30), (42, 59), (4, 48)],
        d.gradient('ffffff', 'c2d2df'), INK)
d.line([(43, 30), (48, 27)], INK)
d.shape([(8, 24), (38, 33), (38, 53), (8, 44)],
        d.gradient('5be1e7', '114f81', (9, 25), (23, 49)), INK, 1.5)
d.shape([(18, 29), (31, 41), (18, 45)],
        d.gradient('fff894', 'ffad16', (19, 30), (28, 44)), INK, 1.5)
data = hvif.encode(d.icon)
assert hvif.encode(hvif.decode(data)) == data
(root / "resources/airVM.hvif").write_bytes(data)
