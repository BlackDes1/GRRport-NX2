# SPDX-License-Identifier: GPL-2.0-or-later
"""The page without arguments, the build alone with them (--help)."""
import pathlib, sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
for stream in (sys.stdout, sys.stderr):
    stream.reconfigure(errors='replace')  # a console that cannot show a folder's name
if len(sys.argv) > 1 and sys.argv[1] != '--no-browser':
    import build
    build.main()
else:
    import app
    app.main()
