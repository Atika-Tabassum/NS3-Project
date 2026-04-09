import pandas as pd
import matplotlib.pyplot as plt
import seaborn as sns
import os

# --- 1. SETTINGS & PATHS ---
input_csv = "/kaggle/input/datasets/taba01/802154/output_154.csv" 
output_folder = "/kaggle/working/individual_graphs"

if not os.path.exists(output_folder):
    os.makedirs(output_folder)

# --- 2. LOAD DATA ---
if not os.path.exists(input_csv):
    print(f"Error: {input_csv} not found.")
else:
    df = pd.read_csv(input_csv)
    df.columns = df.columns.str.strip()

    # Configuration for metrics
    metrics_to_plot = {
        "throughput_kbps": ("Throughput", "Throughput (kbps)", "#3498db"),
        "avg_delay_s": ("End-to-End Latency", "Avg Delay (s)", "#e74c3c"),
        "delivery_ratio": ("Packet Delivery Ratio (PDR)", "PDR", "#2ecc71"),
        "drop_ratio": ("Packet Drop Ratio", "Drop Ratio", "#9b59b6"),
        "energy_j": ("Energy Consumption", "Energy (Joules)", "#f39c12") 
    }

    sweeps = {
        "nodes": "Number of Nodes",
        "flows": "Number of Flows",
        "pps": "Packets Per Second",
        "coverage": "Coverage Area Multiplier"
    }

    # Data Cleaning
    df["x_value"] = pd.to_numeric(df["x_value"], errors='coerce')
    for col in metrics_to_plot.keys():
        if col in df.columns:
            df[col] = pd.to_numeric(df[col], errors='coerce')

    sns.set_theme(style="whitegrid")

    # --- 3. GENERATE DYNAMIC GRAPHS ---
    for sweep_id, sweep_name in sweeps.items():
        data = df[df["sweep"] == sweep_id].sort_values("x_value")
        if data.empty: continue

        for col, (title, ylabel, color) in metrics_to_plot.items():
            if col not in df.columns: continue

            plt.figure(figsize=(9, 6))
            
            # Plotting with emphasis on markers to show data points clearly
            sns.lineplot(data=data, x="x_value", y=col, 
                         marker='o', markersize=10, color=color, linewidth=2.5)

            # --- DYNAMIC Y-LIMIT LOGIC ---
            # Calculate min and max for the current subset of data
            y_min = data[col].min()
            y_max = data[col].max()
            
            # Add a 10% buffer so the line isn't a flat "ceiling" or "floor"
            y_range = y_max - y_min
            
            if y_range == 0:
                # If all values are identical, zoom in slightly around that value
                plt.ylim(y_min * 0.95, y_max * 1.05)
            else:
                # Zoom in on the data spread
                plt.ylim(y_min - (y_range * 0.1), y_max + (y_range * 0.1))

            plt.title(f"{title} vs {sweep_name}", fontsize=15, pad=15)
            plt.xlabel(sweep_name, fontweight='bold')
            plt.ylabel(ylabel, fontweight='bold')

            file_name = f"{sweep_id}_{col}.png"
            plt.savefig(os.path.join(output_folder, file_name), dpi=300, bbox_inches='tight')
            plt.show()
            plt.close()

    print(f"\n✅ Graphs generated with dynamic scaling in: {output_folder}")