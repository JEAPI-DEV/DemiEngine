#!/usr/bin/env bash
set -euo pipefail
project=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cert_dir=${1:-"$project/certs"}
mkdir -p "$cert_dir"
chmod 700 "$cert_dir"
if [[ -e "$cert_dir/server.key" || -e "$cert_dir/server.crt" ]]; then
    echo "Certificate already exists; choose an empty directory to create a different identity." >&2
    exit 1
fi
openssl req -x509 -newkey rsa:2048 -sha256 -nodes -days 30 \
    -subj '/CN=localhost' -addext 'subjectAltName=DNS:localhost,IP:127.0.0.1' \
    -keyout "$cert_dir/server.key" -out "$cert_dir/server.crt" 2>/dev/null
chmod 600 "$cert_dir/server.key"
echo "Local development certificate created in $cert_dir (30 days)."
