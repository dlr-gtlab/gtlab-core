# SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
#
# SPDX-License-Identifier: MPL-2.0+

"""Check the real Blueprint module through GTlabConsole."""

import os
from pathlib import Path
import subprocess


def test_blueprint_module_loads_and_shuts_down(tmp_path):
    console = Path(os.environ["GTLAB_CONSOLE"])
    module = Path(os.environ["GTLAB_BLUEPRINT_MODULE"])
    assert console.is_file()
    assert module.is_file()

    result = subprocess.run(
        [str(console), "load_module", str(module)],
        cwd=tmp_path,
        text=True,
        capture_output=True,
        timeout=30,
        check=False,
    )
    assert result.returncode == 0, result.stdout + result.stderr
