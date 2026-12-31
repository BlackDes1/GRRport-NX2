#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
here=$(cd "$(dirname "$0")" && pwd) || exit 1
py=$here/builder/tools/python/bin/python3
if [ ! -x "$py" ]; then
    echo "This folder is not complete. Unpack the whole download first."
    exit 1
fi
exec "$py" -E -s -B "$here/builder/start.py" "$@"
