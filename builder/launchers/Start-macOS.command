#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
here=$(cd "$(dirname "$0")" && pwd) || exit 1
# Apple marks each file of a download. The player opened this one, so its own tools may start too.
xattr -dr com.apple.quarantine "$here" 2>/dev/null
py=$here/builder/tools/python/bin/python3
if [ ! -x "$py" ]; then
    echo "This folder is not complete. Unpack the whole download first."
    exit 1
fi
exec "$py" -E -s -B "$here/builder/start.py" "$@"
