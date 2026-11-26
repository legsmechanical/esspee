#!/usr/bin/env python3
import json
from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[1]
manifest = json.loads((ROOT / "src/module.json").read_text())
help_content = json.loads((ROOT / "src/help.json").read_text())
release = json.loads((ROOT / "release.json").read_text())
entry = json.loads((ROOT / "docs/schwung-catalog-entry.json").read_text())
catalog = (ROOT / "src/models/catalog.inc").read_text()
names = re.findall(r'^    \{\d+, "([^"]+)",', catalog, re.M)
version = manifest["version"]

assert manifest["id"] == entry["id"] == "esspee"
assert manifest["name"] == help_content["title"] == entry["name"] == "Esspee"
assert manifest["dsp"] == "esspee.so"
assert manifest["api_version"] == 2
assert manifest["component_type"] == entry["component_type"] == "audio_fx"
capabilities = manifest["capabilities"]
assert capabilities["chainable"] and capabilities["requires_continuous_processing"]
assert capabilities["supported_sample_rates"] == [44100, 48000]
assert "ui_hierarchy" not in manifest and "ui_hierarchy" not in capabilities
assert len(names) == len(set(names)) == 48
selector = capabilities["chain_params"][0]
assert selector["key"] == "effect" and selector["options"] == names
assert re.fullmatch(r"\d+\.\d+\.\d+", version)
assert release["version"] == version
assert entry["default_branch"] == "main"
assert re.fullmatch(r"\d+\.\d+\.\d+", entry["min_host_version"])
assert entry["asset_name"] == "esspee-module.tar.gz"
assert release["download_url"] == (
    f"https://github.com/{entry['github_repo']}/releases/download/v{version}/{entry['asset_name']}"
)
if len(sys.argv) == 2:
    assert sys.argv[1] == f"v{version}", f"Expected tag v{version}"
print(f"Esspee v{version} release metadata and all 48 selector entries match")
