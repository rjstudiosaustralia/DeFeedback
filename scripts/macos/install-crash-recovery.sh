#!/bin/sh
set -eu
app=${1:-"/Applications/DeFeedback Live Multicore.app"}
app=$(cd "$app" && pwd -P)
source_dir=$(cd "$(dirname "$0")" && pwd -P)
label=au.com.rjstudiosaustralia.defeedback-live.crash-recovery
support="$HOME/Library/Application Support/RJ Studios Australia/DeFeedback Recovery"
agents="$HOME/Library/LaunchAgents"
domain="gui/$(id -u)"
umask 077
mkdir -p "$support" "$agents" "$HOME/Library/Logs"
stage=$(mktemp -d "$support/install.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT
clang -fobjc-arc -mmacosx-version-min=13.0 -framework AppKit "$source_dir/CrashRecovery.m" -o "$stage/CrashRecovery"
codesign --force --sign - "$stage/CrashRecovery"
plist="$stage/$label.plist"
plutil -create xml1 "$plist"
plutil -insert Label -string "$label" "$plist"
plutil -insert ProgramArguments -array "$plist"
plutil -insert ProgramArguments.0 -string "$support/CrashRecovery" "$plist"
plutil -insert ProgramArguments.1 -string "$app" "$plist"
plutil -insert KeepAlive -bool true "$plist"
plutil -insert LimitLoadToSessionType -string Aqua "$plist"
plutil -insert StandardErrorPath -string "$HOME/Library/Logs/DeFeedback-Recovery.log" "$plist"
plutil -lint "$plist"
if launchctl print "$domain/$label" >/dev/null 2>&1; then launchctl bootout "$domain/$label"; fi
mv -f "$stage/CrashRecovery" "$support/CrashRecovery"
mv -f "$plist" "$agents/$label.plist"
launchctl bootstrap "$domain" "$agents/$label.plist"
