#!/bin/sh
# Installs build/habb.bar on a rooted BB10 phone through the PPS installer
# (Tengram's docs/install-root-pps.md). The root shell is the v3root one:
# ssh root, key auth only (PasswordAuthentication=no, ssh-rsa).
# Usage: scripts/install.sh <ssh-host> [ssh-port]
set -eu
[ $# -ge 1 ] || { echo "usage: $0 <ssh-host> [ssh-port]" >&2; exit 2; }
HOST=$1
PORT=${2:-22}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BAR="$ROOT/build/habb.bar"
KEY=${V3ROOT_KEY:-$HOME/depot/v3root/id_rsa4x}
SSH_OPTS="-i $KEY -o IdentitiesOnly=yes -o Port=$PORT -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa"
[ -f "$BAR" ] || { echo "$BAR not found: run scripts/build.sh first" >&2; exit 2; }
[ -f "$KEY" ] || { echo "root key $KEY not found" >&2; exit 2; }

scp $SSH_OPTS "$BAR" "root@$HOST:/var/rootdata/habb.bar"

ssh $SSH_OPTS "root@$HOST" '
  chmod 644 /var/rootdata/habb.bar
  J=/pps/system/installer/upd/current/job.habb.bar
  (umask 000; touch $J; chmod 666 $J)
  echo "action::install"                        >> $J
  echo "package_location::/var/rootdata/habb.bar" >> $J
  echo "extras::"                               >> $J
  i=0; while [ $i -lt 60 ]; do grep -q "result::" $J && break; sleep 2; i=$((i+1)); done
  grep -E "result::|actual_version::" $J
  rm -f /var/rootdata/habb.bar $J
'
