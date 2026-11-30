#!/bin/sh
# Run once as root inside the Mac OS X 10.4 guest, from the folder that
# holds this script, to install the test runner:  sudo sh install.sh
set -e
# Images made before the project was renamed have the runner under its old
# name (clang-dos). Remove it, so that only one runner starts at boot.
rm -f /usr/local/bin/clangdos-testrunner /Library/LaunchDaemons/org.clang-dos.testrunner.plist
mkdir -p /usr/local/bin
cp clangretro-testrunner /usr/local/bin/
chmod 755 /usr/local/bin/clangretro-testrunner
cp org.clang-retro.testrunner.plist /Library/LaunchDaemons/
chown root:wheel /Library/LaunchDaemons/org.clang-retro.testrunner.plist
chmod 644 /Library/LaunchDaemons/org.clang-retro.testrunner.plist
echo "installed; shut down and keep this disk image as the test image"
