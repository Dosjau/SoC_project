from pathlib import Path
import sys

repo = Path(sys.argv[1]).resolve()
sys.path.insert(0, str(repo / "results/arty_z7_20/benchmark"))
from mixed_joint_vectors import D8_WINDOWS, fixture, float_bits, nominal_coefficients

windows = D8_WINDOWS + tuple(k for k in range(250, 9000, 350) if k not in D8_WINDOWS)[:25]
assert len(windows) == 33 and len(set(windows)) == 33
seeds, frames = fixture(repo / "traces/maxon_repeat.csv", windows, 4)
params, weights = nominal_coefficients()
with Path(sys.argv[2]).open("w", encoding="ascii", newline="\n") as out:
    print(*(hex(float_bits(value)) for value in params), file=out)
    print(*(hex(float_bits(value)) for value in weights), file=out)
    print(*seeds.to_bytes(33, "little"), file=out)
    for _, indices, costs, inputs in frames:
        print(*(hex(word) for word in inputs), *indices.to_bytes(33, "little"),
              *(hex(word) for word in costs), file=out)

