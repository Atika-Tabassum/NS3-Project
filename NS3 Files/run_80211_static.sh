#!/bin/bash
# run_80211_static.sh
# MUST be run from the ns-3-dev root directory:
#   cd /path/to/ns-3-dev
#   bash scratch/run_80211_static.sh

# Guard: make sure we are in the ns-3-dev root (where ./ns3 exists)
if [ ! -f "./ns3" ]; then
    echo "ERROR: run this script from the ns-3-dev root directory."
    echo "  cd /path/to/ns-3-dev && bash scratch/run_80211_static.sh"
    exit 1
fi

OUT_DIR="scratch/output"
mkdir -p "$OUT_DIR"

CSV="$OUT_DIR/output_80211.csv"
SIM="wifi_80211_static"
SCRIPT="scratch/script.py"

rm -f "$CSV"

run_one () {
    local ARGS="$1"
    local XML="$2"
    local ENERGY_F="$3"
    local XVAL="$4"
    local LABEL="$5"

    ./ns3 run "$SIM $ARGS"

    # Read energy from sidecar file written by C++
    ENERGY="0.0"
    if [ -f "$ENERGY_F" ]; then
        ENERGY=$(cat "$ENERGY_F")
    else
        echo "  WARNING: energy file not found: $ENERGY_F"
    fi

    python3 "$SCRIPT" "$XML" "$XVAL" "$LABEL" "$CSV" "$ENERGY"
}

# echo "===== Varying #nodes ====="
# for n in 20 40 60 80 100; do
#     echo "  nodes=$n ..."
#     run_one "--nNodes=$n --nFlows=10 --pps=100 --coverage=1 --varyParam=nodes --paramValue=$n" \
#             "$OUT_DIR/aodv-simulation_nodes_${n}.xml" \
#             "$OUT_DIR/aodv-simulation_nodes_${n}.energy" \
#             "$n" "nodes"
# done

# echo "===== Varying #flows ====="
# for f in 10 20 30 40 50; do
#     echo "  flows=$f ..."
#     run_one "--nNodes=60 --nFlows=$f --pps=100 --coverage=1 --varyParam=flows --paramValue=$f" \
#             "$OUT_DIR/aodv-simulation_flows_${f}.xml" \
#             "$OUT_DIR/aodv-simulation_flows_${f}.energy" \
#             "$f" "flows"
# done

echo "===== Varying pps ====="
for p in 300 400 500; do
    echo "  pps=$p ..."
    run_one "--nNodes=60 --nFlows=10 --pps=$p --coverage=1 --varyParam=pps --paramValue=$p" \
            "$OUT_DIR/aodv-simulation_pps_${p}.xml" \
            "$OUT_DIR/aodv-simulation_pps_${p}.energy" \
            "$p" "pps"
done

# echo "===== Varying coverage multiplier ====="
# for c in 1 2 3 4 5; do
#     echo "  coverage_mult=$c ..."
#     run_one "--nNodes=60 --nFlows=10 --pps=100 --coverage=$c --varyParam=coverage --paramValue=$c" \
#             "$OUT_DIR/aodv-simulation_coverage_${c}.xml" \
#             "$OUT_DIR/aodv-simulation_coverage_${c}.energy" \
#             "$c" "coverage"
# done

echo ""
echo "All done. Results in $CSV"
