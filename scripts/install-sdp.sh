#!/usr/bin/env bash
# install-sdp.sh: unattended QNX SDP 8.0 install via the Software Center CLI.
#
# Usage:
#   1. Create an options file with the myQNX credentials, one argument per
#      line (this is the form the Software Center docs recommend, because a
#      password passed on the command line is written in cleartext to the
#      Software Center log file):
#        -myqnx.user
#        gintamarudy@gmail.com
#        -myqnx.password
#        <your-myqnx-password>
#   2. Run: ./scripts/install-sdp.sh /path/to/options.txt
#
# The script syncs the deployed licence keys from the myQNX account,
# activates them, mirrors the qnx800 baseline metadata and installs the
# baseline into ~/qnx800. It deletes the options file afterwards and
# scrubs the password out of the Software Center logs. NEVER commit the
# options file, NEVER print the password, NEVER paste it in chat.
#
# Needs ~7 GB free disk (SDP 8.0 lists ~6.4 GB installed; the Quick Start
# QEMU image package, ~20 GB, is deliberately NOT installed -- the image
# is built locally with mkqnximage instead).
set -euo pipefail

OPTS="${1:-}"
if [[ -z "$OPTS" || ! -f "$OPTS" ]]; then
  echo "usage: $0 /path/to/options.txt  (see header comments)" >&2
  exit 2
fi

CLT="$HOME/qnx/qnxsoftwarecenter/qnxsoftwarecenter_clt"
[[ -x "$CLT" ]] || { echo "Software Center CLI not found at $CLT" >&2; exit 1; }

# Always shred the options file and scrub logs on exit, even if a step
# fails (set -e would otherwise skip the cleanup at the end of the script).
cleanup() {
  find "$HOME/.qnx" "$HOME/qnx" /root/.qnx -name '*.log' -delete 2>/dev/null || true
  shred -u "$OPTS" 2>/dev/null || rm -f "$OPTS"
}
trap cleanup EXIT

FREE_GB=$(df --output=avail -BG "$HOME" | tail -1 | tr -dc '0-9')
if [[ "$FREE_GB" -lt 7 ]]; then
  echo "need >= 7 GB free in $HOME, have ${FREE_GB} GB" >&2
  exit 1
fi

echo "== syncing licence keys from myQNX =="
"$CLT" "@$OPTS" -syncLicenseKeys
"$CLT" "@$OPTS" -activateAll

# The Software Center runs under Java, whose user.home is /root when this
# script runs as root, so activated keys land in /root/.qnx/license/.
# qcc (native) reads $HOME/.qnx/license/ instead -- copy the activated
# keys there or qcc reports "no valid license" (hit 7 Dec 2026).
for licdir in /root/.qnx/license "$HOME/.qnx/license"; do
  if [[ -s "$licdir/licenses" ]]; then
    mkdir -p "$HOME/.qnx/license"
    cp "$licdir/licenses" "$HOME/.qnx/license/licenses"
    chmod 600 "$HOME/.qnx/license/licenses"
    break
  fi
done

echo "== installing QNX SDP 8.0 baseline into $HOME/qnx800 =="
"$CLT" "@$OPTS" -cleanInstall -mirrorBaseline qnx800 \
  -installBaseline com.qnx.qnx800 -destination "$HOME/qnx800"

echo "== verifying toolchain =="
# shellcheck disable=SC1091
source "$HOME/qnx800/qnxsdp-env.sh"
which qcc mkqnximage
qcc -V | head -5

# The password was passed via an @options file (the form the Software
# Center docs recommend), so it must not appear on any command line or in
# the shell history. Delete the run's log files (the only place the
# password could have been recorded) and shred the options file.
echo "== deleting run logs and the options file =="
find "$HOME/.qnx" "$HOME/qnx" -name '*.log' -delete 2>/dev/null || true
shred -u "$OPTS" 2>/dev/null || rm -f "$OPTS"
echo "SDP 8.0 installed. Next: source ~/qnx800/qnxsdp-env.sh && ./qnx-ipc-kit doctor"
