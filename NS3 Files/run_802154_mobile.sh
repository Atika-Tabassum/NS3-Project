#!/bin/bash
# run_802154_mobile.sh
# MUST be run from the ns-3-dev root directory:
#   cd /path/to/ns-3-dev
#   bash scratch/run_802154_mobile.sh

if [ ! -f "./ns3" ]; then
    echo "ERROR: run this script from the ns-3-dev root directory."
    echo "  cd /path/to/ns-3-dev && bash scratch/run_802154_mobile.sh"
    exit 1
fi

OUT_DIR="scratch/output"
GRAPH_DIR="scratch/graph_802.154"
mkdir -p "$OUT_DIR"
mkdir -p "$GRAPH_DIR"

CSV="$OUT_DIR/output_154.csv"
SIM="wifi_802154_mobile"
SCRIPT="scratch/script.py"
PLOTTER="scratch/plotter_154.py"

rm -f "$CSV"

run_one () {
    local ARGS="$1"
    local XML="$2"
    local ENERGY_F="$3"
    local XVAL="$4"
    local LABEL="$5"

    ./ns3 run "$SIM $ARGS"

    ENERGY="0.0"
    if [ -f "$ENERGY_F" ]; then
        ENERGY=$(cat "$ENERGY_F")
    else
        echo "  WARNING: energy file not found: $ENERGY_F"
    fi

    python3 "$SCRIPT" "$XML" "$XVAL" "$LABEL" "$CSV" "$ENERGY"
}

echo "===== 802.15.4: Varying #nodes ====="
for n in 20 40 60 80 100; do
    echo "  Running nodes=$n ..."
    run_one "--nNodes=$n --nFlows=10 --pps=100 --coverage=1 --varyParam=nodes --paramValue=$n" \
            "$OUT_DIR/aodv-simulation_nodes_${n}_154.xml" \
            "$OUT_DIR/aodv-simulation_nodes_${n}_154.energy" \
            "$n" "nodes"
done

echo "===== 802.15.4: Varying #flows ====="
for f in 10 20 30 40 50; do
    echo "  Running flows=$f ..."
    run_one "--nNodes=60 --nFlows=$f --pps=100 --coverage=1 --varyParam=flows --paramValue=$f" \
            "$OUT_DIR/aodv-simulation_flows_${f}_154.xml" \
            "$OUT_DIR/aodv-simulation_flows_${f}_154.energy" \
            "$f" "flows"
done

echo "===== 802.15.4: Varying pps ====="
for p in 100 200 300 400 500; do
    echo "  Running pps=$p ..."
    run_one "--nNodes=60 --nFlows=10 --pps=$p --coverage=1 --varyParam=pps --paramValue=$p" \
            "$OUT_DIR/aodv-simulation_pps_${p}_154.xml" \
            "$OUT_DIR/aodv-simulation_pps_${p}_154.energy" \
            "$p" "pps"
done

echo "===== 802.15.4: Varying coverage multiplier ====="
for c in 1 2 3 4 5; do
    echo "  Running coverage_mult=$c ..."
    run_one "--nNodes=60 --nFlows=10 --pps=100 --coverage=$c --varyParam=coverage --paramValue=$c" \
            "$OUT_DIR/aodv-simulation_coverage_${c}_154.xml" \
            "$OUT_DIR/aodv-simulation_coverage_${c}_154.energy" \
            "$c" "coverage"
done

echo ""
echo "Simulation complete. Data in $CSV"

if [ -f "$PLOTTER" ]; then
    echo "Generating graphs in $GRAPH_DIR..."
    python3 "$PLOTTER"
else
    echo "Note: $PLOTTER not found, skipping graph generation."
fi

echo "All done."