#!/usr/bin/env bash
#
# Signs a published GitHub release with the maintainer's OpenPGP key.
#
# Downloads every asset of the release, writes a SHA256SUMS manifest and
# uploads it together with a detached, ASCII-armored signature
# (SHA256SUMS.asc). Windows SmartScreen and macOS Gatekeeper only trust
# certificates from a commercial CA, so this does not silence their
# first-launch prompts; it lets anyone confirm that a file is exactly what
# the maintainer published.
#
# Run it once the release workflow has finished and the assets are final —
# an asset replaced afterwards no longer matches the manifest. Signing asks
# for the key's passphrase once.
#
# Usage: scripts/sign_release.sh <tag> [--key FINGERPRINT] [--repo OWNER/NAME] [--dry-run]
set -euo pipefail

usage() {
    cat <<'EOF'
Usage: scripts/sign_release.sh <tag> [--key FINGERPRINT] [--repo OWNER/NAME] [--dry-run]

  <tag>              the published release to sign, for example v0.6.0-alpha
  --key FINGERPRINT  sign with this key (default: gpg's default secret key)
  --repo OWNER/NAME  the repository (default: the one this checkout belongs to)
  --dry-run          download and compute, but sign and upload nothing
EOF
    exit "${1:-0}"
}

tag=
key=
repo=
dry_run=false
while [ "$#" -gt 0 ]; do
    case "$1" in
        --key|--repo)
            [ "$#" -ge 2 ] || { echo "$1 needs a value" >&2; usage 1; }
            case "$1" in --key) key="$2" ;; --repo) repo="$2" ;; esac
            shift 2
            ;;
        --dry-run) dry_run=true; shift ;;
        -h|--help) usage 0 ;;
        -*) echo "unknown option: $1" >&2; usage 1 ;;
        *)
            [ -z "$tag" ] || { echo "unexpected argument: $1" >&2; usage 1; }
            tag="$1"; shift
            ;;
    esac
done
[ -n "$tag" ] || usage 1
[ -n "$repo" ] || repo=$(gh repo view --json nameWithOwner --jq .nameWithOwner)
for tool in gh gpg sha256sum; do
    command -v "$tool" >/dev/null 2>&1 || { echo "$0: needs $tool on PATH" >&2; exit 1; }
done

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# 1. Every asset, and proof that each one arrived whole: the sizes seen on
#    disk must be the sizes GitHub reports for the release.
gh release download "$tag" --repo "$repo" --dir "$work" --clobber
rm -f "$work/SHA256SUMS" "$work/SHA256SUMS.asc"
gh release view "$tag" --repo "$repo" --json assets --jq '
    .assets[] | select(.name != "SHA256SUMS" and .name != "SHA256SUMS.asc")
    | "\(.size) \(.name)"' | LC_ALL=C sort > "$work/.published"
(cd "$work" && find . -maxdepth 1 -type f ! -name '.published' ! -name '.downloaded' \
    -printf '%s %P\n' | LC_ALL=C sort) > "$work/.downloaded"
if ! cmp -s "$work/.published" "$work/.downloaded"; then
    echo "the downloaded assets are not the published ones (size or name):" >&2
    diff "$work/.published" "$work/.downloaded" >&2 || true
    exit 1
fi
rm "$work/.published" "$work/.downloaded"

# 2. The manifest, in the layout `sha256sum -c` reads.
(cd "$work" && find . -maxdepth 1 -type f ! -name 'SHA256SUMS*' -printf '%P\0' \
    | LC_ALL=C sort -z | xargs -0 sha256sum --) > "$work/SHA256SUMS"
(cd "$work" && sha256sum --quiet --check SHA256SUMS)

if [ "$dry_run" = true ]; then
    cat "$work/SHA256SUMS"
    echo "(dry run: nothing was signed or uploaded)"
    exit 0
fi

# 3. The signature, then both files next to the assets.
if [ -n "$key" ]; then
    gpg --detach-sign --armor --local-user "$key" --output "$work/SHA256SUMS.asc" "$work/SHA256SUMS"
else
    gpg --detach-sign --armor --output "$work/SHA256SUMS.asc" "$work/SHA256SUMS"
fi
if ! verify=$(gpg --verify "$work/SHA256SUMS.asc" "$work/SHA256SUMS" 2>&1); then
    echo "$verify" >&2
    echo "the signature did not verify" >&2
    exit 1
fi
echo "$verify" | grep "Good signature"
gh release upload "$tag" "$work/SHA256SUMS" "$work/SHA256SUMS.asc" --repo "$repo" --clobber

echo "Signed $tag on $repo: SHA256SUMS and SHA256SUMS.asc are on the release."
echo "Verify a download with:"
echo "  gpg --verify SHA256SUMS.asc SHA256SUMS && sha256sum --ignore-missing --check SHA256SUMS"
