#!/usr/bin/env python3
import json
from pathlib import Path


root = Path(__file__).resolve().parents[1]
manifest = json.loads((root / "legacy" / "module.json").read_text())
capabilities = manifest["capabilities"]
params = {param["key"]: param for param in capabilities["chain_params"]}

# The hierarchy is selected-effect-specific at runtime. Keeping a static copy
# here would make Schwung cache it and hide Scatter's menu after selection.
assert "ui_hierarchy" not in capabilities
assert params["effect"]["options"] == ["Ko-Da-Ma", "Scatter", "Ha-Dou", "Slicer"]
assert params["mode"]["options"] == ["SINGLE", "PAN"]
assert params["slicer_pattern"]["type"] == "enum"
assert params["slicer_pattern"]["options"] == [str(value) for value in range(1, 33)]
assert params["slicer_mode"]["options"] == ["LEGATO", "SLASH"]
assert params["slicer_sync"]["options"] == ["OFF", "ON"]
print("Esspee Airwindows-style selector manifest checks passed")
