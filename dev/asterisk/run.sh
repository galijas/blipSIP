#!/usr/bin/env bash
# Runs a throwaway Asterisk as the current user, listening on 127.0.0.1 only.
#   run.sh          start in the foreground (Ctrl+C to stop)
#   run.sh start    start in the background
#   run.sh stop     stop it
#   run.sh reload   apply changed settings while it runs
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
  sed "s#@KEYS@#$run/keys#" "$here/pjsip.conf.in"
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
else
  exec "$asterisk" -C "$conf" -f -vvv
fi
