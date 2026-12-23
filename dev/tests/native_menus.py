#!/usr/bin/env python3
"""Exercise real SDL/AppKit menus with the game language different from the host."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

CASES = (
    ("en-US", "Window", "Display", "Language", "Help", "About A-Train III", "Resolution"),
    ("de-DE", "Fenster", "Darstellung", "Sprache", "Hilfe", "Über A-Train III", "Auflösung"),
    ("fr-FR", "Fenêtre", "Affichage", "Langue", "Aide", "À propos de A-Train III", "Résolution"),
    ("es-ES", "Ventana", "Pantalla", "Idioma", "Ayuda", "Acerca de A-Train III", "Resolución"),
    ("ja-JP", "ウインドウ", "表示", "言語", "ヘルプ", "A-Train IIIについて", "解像度"),
    ("zh-Hans", "窗口", "显示", "语言", "帮助", "关于A-Train III", "分辨率"),
    ("nl-NL", "Venster", "Weergave", "Taal", "Help", "Over A-Train III", "Resolutie"),
    ("el-GR", "Παράθυρο", "Προβολή", "Γλώσσα", "Βοήθεια", "Σχετικά με το A-Train III", "Ανάλυση"),
    ("it-IT", "Finestra", "Vista", "Lingua", "Aiuto", "Informazioni su A-Train III", "Risoluzione"),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("media", type=Path)
    parser.add_argument("--arch", choices=("arm64", "x86_64"))
    args = parser.parse_args()
    binaries = args.app.resolve() / "Contents/MacOS"
    game = binaries / "A-Train III"
    editor = binaries / "A-Train Construction Set"
    prefix = ["/usr/bin/arch", "-" + args.arch] if args.arch else []
    base = {k: v for k, v in os.environ.items() if not k.startswith(("MR", "ATRAIN_"))}
    with tempfile.TemporaryDirectory(prefix="atrain-host-menu-") as work:
        root = Path(work)
        base.update(ATRAIN_DATA_ROOT=str(root / "media"), MTL_HUD_ENABLED="1",
                    SDL_AUDIODRIVER="dummy", SDL_RENDER_DRIVER="metal",
                    SDL_VIDEO_MAC_ACTIVATE_WHEN_SHOWN="0", MR_TEST_HIDDEN_WINDOW="1",
                    MR_TEST_NATIVE_MENU_ONLY="1", MR_PREFS_PATH=str(root / "prefs"),
                    MR_DISPLAY_PREFS_PATH=str(root / "display.plist"))
        subprocess.run([*prefix, game, "--import", args.media.resolve()], env=base, check=True)
        for index, (locale, window, display, language, help, about, resolution) in enumerate(CASES):
            for binary in (game, editor):
                # English host uses German game text, all other hosts use English.
                env = dict(base, MR_LANGUAGE="de" if index == 0 else "en")
                result = subprocess.run([*prefix, binary, "--play", "-AppleLanguages", "(" + locale + ")"],
                                        env=env, text=True, capture_output=True, timeout=30, check=True)
                lines = result.stderr.splitlines()
                expected = f"[native-menu] host={index} game={1 if index == 0 else 0}"
                assert expected in lines, result.stderr[-2500:]
                for title in (window, language, help):
                    assert f"[native-menu] depth=0 tag=0 title={title}" in lines, (locale, title)
                assert f"[native-menu] depth=0 tag=0 title={display}" not in lines, locale
                assert f"[native-menu] depth=1 tag=0 title={resolution}" not in lines, locale
                assert not any(line.startswith("[native-menu] depth=1 ") and
                               line.endswith(("title=Construction Set …","title=Construction Set...","title=Settings…","title=Einstellungen…"))
                               for line in lines), locale
                if binary == game:
                    assert f"[native-menu] depth=1 tag=0 title={about}" in lines, locale
                assert not any(line.endswith("title=Window") for line in lines) if index else True
            print(f"{locale}: game and Construction Set native menus OK", flush=True)


if __name__ == "__main__":
    main()
