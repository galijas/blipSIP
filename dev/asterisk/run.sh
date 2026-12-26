#!/usr/bin/env bash
# Runs a throwaway Asterisk as the current user, listening on 127.0.0.1 only.
#   run.sh          start in the foreground (Ctrl+C to stop)
#   run.sh start    start in the background
#   run.sh stop     stop it
#   run.sh reload   apply changed settings while it runs
#   run.sh start --windows   also accept phones on the Windows PC that hosts this WSL
#   run.sh cli ...  run a console command, e.g. run.sh cli pjsip show contacts
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
run="$here/run"
asterisk="$(command -v asterisk || echo /usr/sbin/asterisk)"
conf="$run/etc/asterisk.conf"

case "${1:-fg}" in
  cli)  shift; exec "$asterisk" -C "$conf" -rx "$*" ;;
  stop) exec "$asterisk" -C "$conf" -rx "core stop now" ;;
esac

modules="$(ls -d /usr/lib/*/asterisk/modules /usr/lib/asterisk/modules 2>/dev/null | head -1 || true)"
if [ "${1:-fg}" != reload ] && "$asterisk" -C "$conf" -rx "core show version" >/dev/null 2>&1; then
  echo "Already running. To restart it: $0 stop, then start again."
  grep -h -A3 '^\[udp-windows\]' "$run/etc/pjsip.conf" | sed -n 's/^bind=\(.*\):5060/Phones on Windows can use the address \1/p'
  exit 0
fi

# WSL's own address. In WSL's default (NAT) network mode only this PC can reach it.
windows_ip=
if [ "${2:-}" = --windows ]; then
  if command -v wslinfo >/dev/null && [ "$(wslinfo --networking-mode)" != nat ]; then
    echo "WSL is not in NAT mode, so this could open the test PBX to your whole network. Not starting." >&2
    exit 1
  fi
  windows_ip="$(ip -4 -o addr show eth0 | awk '{sub("/.*","",$4); print $4; exit}')"
fi

mkdir -p "$run"/{etc,lib,db,keys,spool,log,sock}
cp "$here"/{extensions,modules,rtp,logger}.conf "$run/etc/"

cat > "$conf" <<EOF
[directories]
astetcdir => $run/etc
astmoddir => $modules
astvarlibdir => $run/lib
astdbdir => $run/db
astkeydir => $run/keys
astdatadir => /usr/share/asterisk
astagidir => $run/lib
astspooldir => $run/spool
astrundir => $run/sock
astlogdir => $run/log
[options]
EOF

if [ ! -f "$run/keys/server.pem" ]; then
  openssl req -x509 -newkey rsa:2048 -nodes -days 3650 -subj /CN=localhost \
    -keyout "$run/keys/server.key" -out "$run/keys/server.pem" 2>/dev/null
fi

# 1001-1030 are for trying things by hand, 1101-1130 and 2001-2128 for the automated tests. Secret: "test<extension>".
{
  # Call audio stays on 127.0.0.1 too, unless Windows needs to reach it.
  media='media_address=127.0.0.1\nbind_rtp_to_media_address=yes'
  [ -z "$windows_ip" ] || media=
  sed "s#@KEYS@#$run/keys#; s#@MEDIA@#$media#" "$here/pjsip.conf.in"
  if [ -n "$windows_ip" ]; then
    printf '\n[udp-windows]\ntype=transport\nprotocol=udp\nbind=%s:5060\n' "$windows_ip"
    printf '\n[tcp-windows]\ntype=transport\nprotocol=tcp\nbind=%s:5060\n' "$windows_ip"
    printf '\n[tls-windows]\ntype=transport\nprotocol=tls\nbind=%s:5061\nmethod=tlsv1_2\n' "$windows_ip"
    printf 'cert_file=%s\npriv_key_file=%s\n' "$run/keys/server.pem" "$run/keys/server.key"
  fi
  for ext in $(seq 1001 1030) $(seq 1101 1130) $(seq 2001 2128); do
    printf '\n[%s](phone)\nauth=%s\naors=%s\ncallerid="Test %s" <%s>\n' $ext $ext $ext $ext $ext
    printf '[%s](login)\nusername=%s\npassword=test%s\n' $ext $ext $ext
    printf '[%s](single)\n' $ext
  done
} > "$run/etc/pjsip.conf"

if [ "${1:-fg}" = reload ]; then
  exec "$asterisk" -C "$conf" -rx "core reload"
elif [ "${1:-fg}" = start ]; then
  "$asterisk" -C "$conf"
  for _ in $(seq 50); do [ -S "$run/sock/asterisk.ctl" ] && break; sleep 0.1; done
  "$asterisk" -C "$conf" -rx "core waitfullybooted"
  if [ -n "$windows_ip" ]; then
    sed "s/127\.0\.0\.1/$windows_ip/" "$here/phones.csv" > "$run/phones-windows.csv"
    echo "Address for phones on Windows: $windows_ip (changes when WSL restarts)"
    echo "Phone list to import there: $run/phones-windows.csv"
  fi
else
  exec "$asterisk" -C "$conf" -f -vvv
fi
