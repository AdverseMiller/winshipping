#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
bundle=${PS4_ASSET_BUNDLE:-$repo_root/build/ps4/winshipping-assets.tar}
ps4ctl=${PS4CTL:-/home/andrew/programs/ps4-remote-workflow/ps4ctl}
host=
mode=dry-run
overwrite=0

usage() {
    printf 'Usage: %s [--host CONSOLE_ADDRESS] [--dry-run | --apply] [--overwrite]\n' "$0" >&2
}

while (($#)); do
    case "$1" in
        --host)
            if (($# < 2)); then usage; exit 2; fi
            host=$2
            shift 2
            ;;
        --dry-run)
            mode=dry-run
            shift
            ;;
        --apply)
            mode=apply
            shift
            ;;
        --overwrite)
            overwrite=1
            shift
            ;;
        *)
            usage
            exit 2
            ;;
    esac
done

if [[ ! -f $bundle ]]; then
    printf 'Missing PS4 asset bundle: %s\n' "$bundle" >&2
    exit 1
fi
if [[ $mode == apply && -z $host ]]; then
    printf 'An explicit --host is required for --apply\n' >&2
    exit 2
fi
if [[ $mode == apply && ! -f $(dirname -- "$ps4ctl")/src/ps4ctl/ftp.py ]]; then
    printf 'Missing ps4ctl FTP module beside %s\n' "$ps4ctl" >&2
    exit 1
fi

staging_dir=$(mktemp -d /tmp/winshipping-ps4-assets.XXXXXXXX)
trap 'rm -rf -- "$staging_dir"' EXIT
manifest=$staging_dir/manifest.txt
python3 - "$bundle" "$staging_dir" > "$manifest" <<'PY'
import pathlib
import re
import sys
import tarfile

bundle = pathlib.Path(sys.argv[1])
destination = pathlib.Path(sys.argv[2])
icon_name = re.compile(r"item-icons/[0-9a-f]{16}\.rgba\Z")
icons = set()
catalog = None
with tarfile.open(bundle, "r") as archive:
    members = archive.getmembers()
    if len(members) < 2: raise SystemExit("Expected catalog and at least one icon")
    for member in members:
        name = member.name
        if not member.isfile() or (name != "item-icons/catalog.tsv" and not icon_name.fullmatch(name)): raise SystemExit(f"Invalid archive entry: {name}")
        if name == "item-icons/catalog.tsv" and catalog is not None: raise SystemExit("Duplicate catalog")
        if name in icons: raise SystemExit(f"Duplicate archive entry: {name}")
        stream = archive.extractfile(member)
        if stream is None: raise SystemExit(f"Unreadable archive entry: {name}")
        data = stream.read()
        if name.endswith(".rgba") and len(data) != 40 * 40 * 4: raise SystemExit(f"Wrong icon size: {name}")
        output = destination / name
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_bytes(data)
        if name == "item-icons/catalog.tsv": catalog = data
        else: icons.add(name)
if catalog is None or not icons: raise SystemExit("Catalog or icon set is incomplete")
referenced = set()
for number, line in enumerate(catalog.decode("utf-8").splitlines(), 1):
    if not line or line.startswith("#"): continue
    fields = line.split("\t")
    if len(fields) < 3 or not fields[0] or not icon_name.fullmatch("item-icons/" + fields[1]): raise SystemExit(f"Invalid catalog row {number}")
    referenced.add("item-icons/" + fields[1])
if referenced != icons: raise SystemExit("Catalog references do not match packaged icons")
for name in sorted(icons): print(name)
print("item-icons/catalog.tsv")
PY

bundle_bytes=$(stat -c %s -- "$bundle")
bundle_hash=$(sha256sum -- "$bundle")
bundle_hash=${bundle_hash%% *}
manifest_count=$(wc -l < "$manifest")
icon_count=$((manifest_count - 1))
printf 'PS4 asset staging: %s (%s; %s icons plus catalog; bytes=%s; sha256=%s; overwrite=%s)\n' "$bundle" "$mode" "$icon_count" "$bundle_bytes" "$bundle_hash" "$overwrite"
if [[ $mode == dry-run ]]; then
    while IFS= read -r relative; do
        printf 'stage %s -> /data/GoldHEN/winshipping/%s\n' "$relative" "$relative"
    done < "$manifest"
    exit 0
fi

python3 - "$host" "$ps4ctl" "$staging_dir" "$manifest" "$overwrite" <<'PY'
import ftplib
import hashlib
import pathlib
import sys

host = sys.argv[1]
ps4ctl = pathlib.Path(sys.argv[2]).resolve()
staging = pathlib.Path(sys.argv[3])
paths = pathlib.Path(sys.argv[4]).read_text().splitlines()
overwrite = sys.argv[5] == "1"
sys.path.insert(0, str(ps4ctl.parent / "src"))
from ps4ctl import ftp as ps4ftp

with ps4ftp.connect(host) as connection:
    try:
        connection.cwd("/data/GoldHEN")
    except ftplib.all_errors as error:
        raise SystemExit(f"Required GoldHEN data directory /data/GoldHEN is unavailable: {error}")
    planned = []
    for relative in paths:
        local = staging / relative
        remote = "/data/GoldHEN/winshipping/" + relative
        expected = hashlib.sha256(local.read_bytes()).hexdigest()
        try:
            previous = ps4ftp.read(connection, remote)
        except ftplib.error_perm as error:
            if not str(error).startswith("550"): raise
            previous = None
        backup = None
        previous_hash = hashlib.sha256(previous).hexdigest() if previous is not None else None
        if previous is not None and hashlib.sha256(previous).hexdigest() != expected:
            if not overwrite: raise SystemExit(f"Remote file contains different bytes; rerun with --overwrite to retain it as a backup: {remote}")
            backup = remote + ".winshipping-backup-" + previous_hash[:16]
            try:
                ps4ftp.read(connection, backup)
            except ftplib.error_perm as error:
                if not str(error).startswith("550"): raise
            else:
                raise SystemExit(f"Backup path already exists; refusing to replace it: {backup}")
        planned.append((relative, previous_hash, backup))
    print(f"Preflight passed for {len(planned)} destinations; no files uploaded yet", flush=True)
    for directory in ("/data/GoldHEN/winshipping", "/data/GoldHEN/winshipping/item-icons"):
        try:
            connection.cwd(directory)
        except ftplib.error_perm:
            try:
                connection.mkd(directory)
                connection.cwd(directory)
            except ftplib.all_errors as error:
                raise SystemExit(f"Cannot create required remote directory {directory}; create it with a PS4 file manager before staging: {error}")
    for relative, previous_hash, backup in planned:
        local = staging / relative
        remote = "/data/GoldHEN/winshipping/" + relative
        try:
            current_bytes = ps4ftp.read(connection, remote)
        except ftplib.error_perm as error:
            if not str(error).startswith("550"): raise
            current_bytes = None
        current_hash = hashlib.sha256(current_bytes).hexdigest() if current_bytes is not None else None
        if current_hash != previous_hash: raise SystemExit(f"Remote file changed after preflight; refusing upload: {remote}")
        if backup:
            connection.rename(remote, backup)
        try:
            staged, digest = ps4ftp.stage(connection, local, remote)
        except BaseException:
            if backup:
                try:
                    connection.rename(backup, remote)
                except ftplib.all_errors as error:
                    print(f"Could not restore {remote} from {backup}: {error}", file=sys.stderr)
            raise
        print(f"staged {staged} sha256={digest}" + (f" backup={backup}" if backup else ""), flush=True)
PY
printf 'PS4 item icons staged: %s icons and catalog\n' "$icon_count"
