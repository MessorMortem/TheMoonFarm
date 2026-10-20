#!/usr/bin/env bash
# Builds the macOS .dmg with the version of a release tag and attaches it to that Forgejo release (the CI builds
# Windows and Linux only). Run after the CI release exists.
#
#   FORGEJO_URL=https://<forgejo host> RELEASE_TOKEN=<token with write:repository> tools/release_mac.sh v0.2.6
set -euo pipefail

tag="${1:?usage: tools/release_mac.sh <tag, e.g. v0.2.6>}"
: "${FORGEJO_URL:?set FORGEJO_URL to the Forgejo web address, e.g. https://git.example.org}"
: "${RELEASE_TOKEN:?set RELEASE_TOKEN to a Forgejo access token with write:repository}"
repo="${FORGEJO_REPO:-Moon/TheMoonFarm}"
api="${FORGEJO_URL%/}/api/v1/repos/$repo"
version="${tag#v}"

cd "$(dirname "$0")/../frontend"
rm -f release/*.dmg
npm run desktop:pack -- -c.extraMetadata.version="$version"
dmg=$(ls release/*.dmg | head -n1)

id=$(curl -fsS -H "Authorization: token $RELEASE_TOKEN" "$api/releases/tags/$tag" | grep -o '"id":[0-9]*' | head -n1 | cut -d: -f2)
[ -n "$id" ] || { echo "No release for $tag yet - wait for the CI to create it." >&2; exit 1; }

name=$(basename "$dmg")
curl -fsS -X POST -H "Authorization: token $RELEASE_TOKEN" -F "attachment=@$dmg" "$api/releases/$id/assets?name=$name" > /dev/null
echo "Attached $name to release $tag"
