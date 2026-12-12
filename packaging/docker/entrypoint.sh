#!/bin/sh
# Run the command as the owner of /src, so that the files the command makes
# belong to you and not to root. If /src belongs to root, or the container
# does not run as root, run the command as it is.
set -e
# Find the owner of /src, and change to that user if we are root.
uid=$(stat -c %u /src) gid=$(stat -c %g /src)
if [ "$(id -u)" = 0 ] && [ "$uid" != 0 ]; then
  exec setpriv --reuid="$uid" --regid="$gid" --clear-groups -- "$@"
fi
exec "$@"
