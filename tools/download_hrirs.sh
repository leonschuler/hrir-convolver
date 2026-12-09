#!/usr/bin/env bash
# Downloads the HRIR datasets into hrir-data/ (ignored by git).
#
# Neumann KU100 dummy head, TH Koeln, Bernschuetz 2013, license CC-BY 3.0:
#   https://zenodo.org/records/3928297
#   HRIR_CIRC360.sofa  360 directions, horizontal plane, 1 deg steps  (Task 3)
#   HRIR_L2702.sofa    2702 directions, whole sphere (Lebedev grid)   (early reflections, later)
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p hrir-data
for f in HRIR_CIRC360.sofa HRIR_L2702.sofa; do
    if [ ! -f "hrir-data/$f" ]; then
        echo "downloading $f"
        curl -fL -o "hrir-data/$f" "https://zenodo.org/records/3928297/files/$f?download=1"
    fi
done
ls -l hrir-data
