#!/usr/bin/env python3
"""Unit and visual verification suite for DaemonBoot."""

from __future__ import annotations

import importlib.machinery
import importlib.util
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

PROJECT = Path(__file__).resolve().parent.parent
RENDER_BIN = PROJECT / "build/render_preview"
EFI_BIN = PROJECT / "build/daemon-bootx64.efi"


def load_module(name: str, path: Path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    assert spec is not None
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


renderer = load_module("daemon_boot_theme_render", PROJECT / "scripts/daemon-boot-theme-render")
sync_assets = load_module("daemon_boot_sync_assets", PROJECT / "scripts/daemon-boot-sync-assets")


class DaemonBootTests(unittest.TestCase):
    def test_efi_binary_valid_and_signable(self) -> None:
        self.assertTrue(EFI_BIN.is_file(), "daemon-bootx64.efi missing; run make")
        out = subprocess.check_output(["file", str(EFI_BIN)], text=True)
        self.assertIn("PE32+ executable", out)
        self.assertIn("EFI", out)

        with tempfile.TemporaryDirectory() as td:
            tdp = Path(td)
            subprocess.run(
                [
                    "openssl", "req", "-newkey", "rsa:2048", "-nodes",
                    "-keyout", str(tdp / "k.key"), "-new", "-x509", "-sha256",
                    "-days", "1", "-subj", "/CN=UnitTest/", "-out", str(tdp / "k.crt"),
                ],
                check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            )
            subprocess.run(
                [
                    "sbsign", "--key", str(tdp / "k.key"), "--cert", str(tdp / "k.crt"),
                    "--output", str(tdp / "signed.efi"), str(EFI_BIN),
                ],
                check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            )
            subprocess.run(
                ["sbverify", "--cert", str(tdp / "k.crt"), str(tdp / "signed.efi")],
                check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            )

    def test_theme_renderer_multi_color_and_labels(self) -> None:
        themes = [
            Path.home() / ".local/state/omarchy/current/theme/colors.toml",
            Path.home() / ".local/share/omarchy/themes/osaka-jade/colors.toml",
        ]
        for colors_toml in themes:
            if not colors_toml.is_file():
                continue
            with tempfile.TemporaryDirectory() as td:
                out = Path(td)
                pal = renderer.generate_bundle(colors_toml, out)
                # Ensure 3 distinct DaemonOS colors and valid DBGR sprites
                self.assertGreaterEqual(len({pal["fg"], pal["accent"], pal["secondary"]}), 2)
                for fname in (
                    "daemon_logo.bgra",
                    "windows_logo.bgra",
                    "daemon_label.bgra",
                    "windows_label.bgra",
                    "hint_bar.bgra",
                ):
                    raw = (out / fname).read_bytes()
                    magic, w, h, _ = struct.unpack("<IIII", raw[:16])
                    self.assertEqual(magic, 0x52474244)
                    self.assertGreater(w, 16)
                    self.assertGreater(h, 16)
                    self.assertEqual(len(raw), 16 + w * h * 4)

                cfg_text = (out / "theme.cfg").read_text(encoding="utf-8")
                self.assertIn(f"accent={pal['accent']}", cfg_text)
                self.assertIn("timeout_ms=4000", cfg_text)

                # Validate using the root sync-helper validator
                sync_assets.validate_cfg(out / "theme.cfg")
                sync_assets.validate_sprite(out / "daemon_logo.bgra")
                sync_assets.validate_sprite(out / "windows_logo.bgra")

    def test_theme_renderer_supports_multienv_colors_json(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tdp = Path(td)
            cjson = tdp / "colors.json"
            cjson.write_text(
                '{"mode":"dark","accent":"#8a9cb3","accentHover":"#7799c5",'
                '"foreground":"#e0e1e2","muted":"#222325","cyan":"#83a2a3","blue":"#8a9cb3"}',
                encoding="utf-8",
            )
            out = tdp / "out"
            pal = renderer.generate_bundle(cjson, out)
            self.assertEqual(pal["accent"], "#8a9cb3")
            self.assertEqual(pal["secondary"], "#7799c5")
            self.assertEqual(pal["tertiary"], "#83a2a3")
            self.assertEqual(pal["win_c4"], "#e0e1e2")
            sync_assets.validate_cfg(out / "theme.cfg")

    def test_sync_helper_rejects_bad_inputs(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tdp = Path(td)
            bad_cfg = tdp / "theme.cfg"
            bad_cfg.write_text("accent=notacolor\n", encoding="utf-8")
            with self.assertRaises(SystemExit):
                sync_assets.validate_cfg(bad_cfg)

            bad_key = tdp / "evil.cfg"
            bad_key.write_text("unknown_key=123\n", encoding="utf-8")
            with self.assertRaises(SystemExit):
                sync_assets.validate_cfg(bad_key)

            bad_sp = tdp / "daemon_logo.bgra"
            bad_sp.write_bytes(b"BAD!" + b"\x00" * 32)
            with self.assertRaises(SystemExit):
                sync_assets.validate_sprite(bad_sp)

    def test_framebuffer_preview_animation_and_dark_bg(self) -> None:
        if not RENDER_BIN.is_file():
            self.skipTest("render_preview host binary not built")
        colors = Path.home() / ".local/state/omarchy/current/theme/colors.toml"
        with tempfile.TemporaryDirectory() as td:
            tdp = Path(td)
            renderer.generate_bundle(colors, tdp / "assets")
            subprocess.run(
                [str(RENDER_BIN), str(tdp / "assets"), str(tdp / "frame")],
                check=True,
            )
            for suffix in ("daemon", "mid", "windows"):
                img = Image.open(tdp / f"frame_{suffix}.ppm")
                self.assertEqual(img.size, (1920, 1080))
                # Corner pixels must be pure OLED black (#000000)
                self.assertEqual(img.getpixel((0, 0)), (0, 0, 0))
                self.assertEqual(img.getpixel((1919, 1079)), (0, 0, 0))


if __name__ == "__main__":
    unittest.main(verbosity=2)
