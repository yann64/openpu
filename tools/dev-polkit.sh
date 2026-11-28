#!/bin/sh
# SPDX-License-Identifier: MIT
# DEVELOPMENT ONLY (WSL / test VM): lets the invoking user run UDisks2 operations
# (loop-setup, format, mount, power-off) without a polkit agent, so that the end-to-end
# USB tests can run headless. Never install this on a real desktop machine.
#
# usage: sudo tools/dev-polkit.sh install | remove
set -eu

RULE=/etc/polkit-1/rules.d/49-openpu-dev.rules
USER_NAME=${SUDO_USER:-}

case "${1:-}" in
install)
    [ -n "$USER_NAME" ] || { echo "run with sudo from your user account" >&2; exit 1; }
    cat > "$RULE" <<EOF
// Installed by openpu tools/dev-polkit.sh — remove with: sudo tools/dev-polkit.sh remove
polkit.addRule(function(action, subject) {
    if (subject.user == "$USER_NAME" && action.id.indexOf("org.freedesktop.udisks2.") == 0)
        return polkit.Result.YES;
});
EOF
    chmod 644 "$RULE"
    systemctl restart polkit 2>/dev/null || true
    echo "installed $RULE for user $USER_NAME"
    ;;
remove)
    rm -f "$RULE"
    systemctl restart polkit 2>/dev/null || true
    echo "removed $RULE"
    ;;
*)
    echo "usage: sudo $0 install|remove" >&2
    exit 2
    ;;
esac
