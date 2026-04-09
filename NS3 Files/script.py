"""
script.py  -  Parse ns-3 FlowMonitor XML and append one row to a CSV.
Works for both IPv4 (802.11 static) and IPv4 (802.15.4 mobile) XML files.

Usage:
    python3 script.py <xml_file> <x_value> [sweep_label] [csv_file] [energy_j]

Arguments
---------
xml_file     : FlowMonitor XML produced by monitor->SerializeToXmlFile()
x_value      : The swept parameter value (e.g. 20 for 20 nodes)
sweep_label  : Optional label written to column 1 (default: "x")
               e.g.  "nodes" | "flows" | "pps" | "coverage"
csv_file     : Optional output CSV path (default: output.csv)
energy_j     : Optional average energy per node in Joules (default: 0.0)
               Captured from the ENERGY_PER_NODE:<value> stdout line
               by the shell script and passed here.

CSV columns
-----------
sweep, x_value, throughput_kbps, avg_delay_s, delivery_ratio, drop_ratio, energy_j

Port conventions
----------------
  802.11 static   → destination port 9          (single shared port, OnOff)
  802.15.4 mobile → destination ports 9000-9049  (one per flow, BulkSend)
  Control/routing → port 654 (AODV), ignored
"""

from xml.etree import ElementTree as ET
import sys
import csv
import os
from statistics import mean

# ── Parse arguments ────────────────────────────────────────────────────────
if len(sys.argv) < 3:
    print("Usage: python3 script.py <xml_file> <x_value> [sweep_label] [csv_file] [energy_j]")
    sys.exit(1)

xml_file    = sys.argv[1]
x_value     = sys.argv[2]
sweep_label = sys.argv[3] if len(sys.argv) > 3 else "x"
csv_file    = sys.argv[4] if len(sys.argv) > 4 else "output.csv"
energy_j    = float(sys.argv[5]) if len(sys.argv) > 5 else 0.0

# ── Parse XML ──────────────────────────────────────────────────────────────
tree = ET.parse(xml_file)
root = tree.getroot()

# ── Port filter ────────────────────────────────────────────────────────────
# Accept only forward-direction application flows:
#   port 9        → 802.11 static  (wifi_80211_static,   OnOff)
#   9000 – 9049   → 802.15.4 mobile (wifi_802154_mobile, BulkSend, one per flow)
# Everything else (port 654 AODV, reverse TCP ACK flows, etc.) is skipped.
CONTROL_PORTS = {654}

def is_app_flow(tpl):
    try:
        p = int(tpl.get("destinationPort", "0"))
    except ValueError:
        return False
    if p in CONTROL_PORTS:
        return False
    return p == 9 or (9000 <= p <= 9049)

# Build set of matching flow IDs from whichever classifier is present
app_flow_ids = set()
for classifier_tag in ("Ipv4FlowClassifier", "Ipv6FlowClassifier"):
    for tpl in root.findall(f"{classifier_tag}/Flow"):
        if is_app_flow(tpl):
            app_flow_ids.add(tpl.get("flowId"))

# Fallback: if classifier section is missing, process all flows
if not app_flow_ids:
    for flow in root.findall("FlowStats/Flow"):
        app_flow_ids.add(flow.get("flowId"))

# ── Collect per-flow metrics ───────────────────────────────────────────────
bitrates        = []
delays          = []
total_rx        = 0
total_tx        = 0
total_pkt_drops = 0
total_lost_pkts = 0

for flow in root.findall("FlowStats/Flow"):
    flow_id = flow.get("flowId")
    if flow_id not in app_flow_ids:
        continue

    rx_packets = int(flow.get("rxPackets", 0))
    tx_packets = int(flow.get("txPackets", 0))
    lost_packets = int(flow.get("lostPackets", 0))

    total_rx += rx_packets
    total_tx += tx_packets
    total_lost_pkts += lost_packets

    # Per-flow packet drops (packetsDropped child elements)
    for pd in flow.findall("packetsDropped"):
        total_pkt_drops += int(pd.get("number", 0))

    # Throughput (kbps)
    if rx_packets > 0:
        t0 = float(flow.get("timeFirstRxPacket", "0ns")[:-2])
        t1 = float(flow.get("timeLastRxPacket",  "0ns")[:-2])
        duration = (t1 - t0) * 1e-9        # ns -> s
        if duration > 0:
            kbps = 8 * int(flow.get("rxBytes", 0)) / duration * 1e-3
            bitrates.append(kbps)

        # End-to-end delay (s per packet)
        delay_ns  = float(flow.get("delaySum", "0ns")[:-2])
        avg_delay = delay_ns * 1e-9 / rx_packets
        delays.append(avg_delay)
    else:
        bitrates.append(0.0)

# ── Aggregate metrics ──────────────────────────────────────────────────────
avg_throughput = mean(bitrates)  if bitrates else 0.0
avg_delay      = mean(delays)    if delays   else 0.0
delivery_ratio = total_rx / total_tx if total_tx > 0 else 0.0
# Some XMLs do not emit <packetsDropped> entries for these flows.
# In that case, fall back to lostPackets to avoid reporting zero drop ratio.
residual_undelivered = max(0, total_tx - total_rx)
effective_drops = max(total_pkt_drops, total_lost_pkts, residual_undelivered)
drop_ratio     = effective_drops / total_tx if total_tx > 0 else 0.0

# ── Console output ─────────────────────────────────────────────────────────
print(f"[{sweep_label}={x_value}]  "
      f"Throughput: {avg_throughput:.2f} kbps  |  "
      f"Delay: {avg_delay:.4f} s  |  "
      f"PDR: {delivery_ratio:.4f}  |  "
      f"DropRatio: {drop_ratio:.4f}  |  "
      f"Energy: {energy_j:.4f} J/node  |  "
      f"TX={total_tx} RX={total_rx}")

# ── CSV output ─────────────────────────────────────────────────────────────
write_header = not os.path.exists(csv_file) or os.path.getsize(csv_file) == 0

with open(csv_file, "a", newline="") as f:
    writer = csv.writer(f)
    if write_header:
        writer.writerow(["sweep", "x_value",
                         "throughput_kbps", "avg_delay_s",
                         "delivery_ratio", "drop_ratio", "energy_j"])
    writer.writerow([sweep_label, x_value,
                     f"{avg_throughput:.4f}",
                     f"{avg_delay:.6f}",
                     f"{delivery_ratio:.4f}",
                     f"{drop_ratio:.4f}",
                     f"{energy_j:.4f}"])