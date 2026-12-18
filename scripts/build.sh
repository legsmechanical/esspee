#!/usr/bin/env bash
set -euo pipefail
export COPYFILE_DISABLE=1

root="$(cd "$(dirname "$0")/.." && pwd)"
project="$root/src/models"
image=esspee-model-builder

mkdir -p "$root/build" "$root/dist"
staging="$(mktemp -d "$root/build/esspee-package.XXXXXX")"
trap 'rm -rf "$staging"' EXIT
mkdir -p "$staging/esspee/LICENSES"

docker build --platform linux/arm64 -t "$image" "$project"
docker run --rm --platform linux/arm64 --user "$(id -u):$(id -g)" \
    -v "$root:/work:ro" -v "$staging:/output" "$image" \
    bash -euo pipefail -c '
        make -C /work/src/models test OUT=/output/esspee
        cd /output/esspee
        rm -f ko_da_ma.o
        for elf in esspee.so libesspee-daisy.so; do
            file "$elf" | grep -q "ARM aarch64"
            # Move uses glibc 2.35 and GCC 11 libstdc++.
            readelf --version-info "$elf" | awk "
                /Name: GLIBC_2\\./ {
                    v = \$3; sub(/GLIBC_2\\./, \"\", v);
                    if (v + 0 > 35) {print \"Unsupported glibc: \" \$3; exit 1}
                }
                /Name: GLIBCXX_3\\.4\\./ {
                    v = \$3; sub(/GLIBCXX_3\\.4\\./, \"\", v);
                    if (v + 0 > 29) {print \"Unsupported libstdc++: \" \$3; exit 1}
                }"
        done
        test "$(nm -D --defined-only esspee.so | awk "{print \$3}")" = move_audio_fx_init_v2
        readelf -d esspee.so | grep -q "Shared library: \[libesspee-daisy.so\]"
        mv -f test_esspee_models /output/esspee-move-test
    '

package="$staging/esspee"
cp -f "$root/src/module.json" "$root/src/help.json" "$root/LICENSE" \
    "$root/THIRD_PARTY.md" "$root/AI_DISCLOSURE.md" "$package/"
cp -f "$root/LICENSES/SCHWUNG-MIT.txt" "$package/LICENSES/"
cp -f "$project/vendor/dm404/LICENSE" "$package/LICENSES/DM-404-MIT.txt"
cp -f "$project/vendor/daisy/LICENSE" "$package/LICENSES/DAISYSP-MIT.txt"
cp -f "$project/vendor/daisy-lgpl/LICENSE" "$package/LICENSES/DAISYSP-LGPL-2.1.txt"
tar -C "$root" -czf "$package/source.tar.gz" \
    src/models src/dsp src/module.json src/help.json LICENSE LICENSES/SCHWUNG-MIT.txt THIRD_PARTY.md
tar -C "$staging" -czf "$staging/esspee-module.tar.gz" esspee

"$root/tests/test_package.sh" "$staging/esspee-module.tar.gz"
(
    cd "$staging"
    shasum -a 256 esspee-module.tar.gz > esspee-module.tar.gz.sha256
)
mv -f "$staging/esspee-move-test" "$root/build/esspee-move-test"
mv -f "$staging/esspee-module.tar.gz" "$staging/esspee-module.tar.gz.sha256" "$root/dist/"
echo "Packaged and verified dist/esspee-module.tar.gz"
cat "$root/dist/esspee-module.tar.gz.sha256"
