#!/bin/sh
# usage: watch_loop.sh HOST SECONDS LOGFILE  (API key from esphome/secrets.yaml; Python with aioesphomeapi in $PYTHON)
here=$(cd "$(dirname "$0")" && pwd)
K=$(grep '^api_key:' "$here/../esphome/secrets.yaml" | sed -E 's/^api_key: *"?([^"]*)"?.*/\1/'); export K
end=$(( $(date +%s) + $2 ))
while [ "$(date +%s)" -lt "$end" ]; do
  "${PYTHON:-python3}" -I "$here/apiwatch.py" "$1" $(( end - $(date +%s) )) 2>&1 | grep -vE "^\s*$|Traceback|File |raise|^\s+"
  echo "$(date +%H:%M:%S) (api disconnected, reconnecting)"
  sleep 3
done >> "$3" 2>&1
