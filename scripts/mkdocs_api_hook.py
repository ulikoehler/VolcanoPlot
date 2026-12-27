"""mkdocs hook: build the Doxygen C++ API reference into site/api/.

Runs `doxygen Doxyfile` (when a doxygen binary is available) and copies the
resulting HTML into the built site so it is served both by `mkdocs build`
and `mkdocs serve`. Missing doxygen is not an error — the API section is
simply skipped.
"""
import os
import shutil
import subprocess
from pathlib import Path


def _find_doxygen() -> str | None:
    for cand in (
        os.environ.get("VOLCANO_DOXYGEN"),
        os.environ.get("DOXYGEN"),
        shutil.which("doxygen"),
    ):
        if cand and Path(cand).exists():
            return cand
    return None


def _inputs_newer(root: Path, out: Path) -> bool:
    marker = out / "index.html"
    if not marker.exists():
        return True
    stamp = marker.stat().st_mtime
    doxyfile = root / "Doxyfile"
    if doxyfile.exists() and doxyfile.stat().st_mtime > stamp:
        return True
    include = root / "include" / "volcano"
    if include.is_dir():
        for p in include.rglob("*"):
            if p.is_file() and p.stat().st_mtime > stamp:
                return True
    return False


def on_post_build(config) -> None:
    root = Path(config["config_file_path"]).resolve().parent
    doxygen = _find_doxygen()
    if doxygen is None:
        return
    out = root / "build" / "api_docs" / "html"
    if _inputs_newer(root, out):
        subprocess.run([doxygen, "Doxyfile"], cwd=root, check=False)
    if not (out / "index.html").exists():
        return
    dest = Path(config["site_dir"]) / "api"
    if dest.exists():
        shutil.rmtree(dest)
    shutil.copytree(out, dest)
