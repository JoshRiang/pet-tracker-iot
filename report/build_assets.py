#!/usr/bin/env python3
"""Generate the diagrams used by the final report."""

from pathlib import Path
import subprocess

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.dates as mdates
from datetime import date

ROOT = Path(__file__).resolve().parent
ASSETS = ROOT / "assets"
ASSETS.mkdir(exist_ok=True)

ARCH = r"""
digraph G {
  graph [rankdir=LR, bgcolor="white", pad=0.25, nodesep=0.45, ranksep=0.55,
         fontname="Helvetica", fontsize=11];
  node  [shape=box, style="rounded,filled", fontname="Helvetica", fontsize=10,
         color="#d2d2d7", fillcolor="#f5f5f7", penwidth=1.2, margin="0.16,0.10"];
  edge  [fontname="Helvetica", fontsize=8, color="#6e6e73", arrowsize=0.7];

  p1 [label="Collar P1\nESP32 + NEO-6M\nSX1278", fillcolor="#e8f1ff", color="#9cc4f5"];
  p2 [label="Collar P2\nESP32 + NEO-6M\nSX1278", fillcolor="#e8f1ff", color="#9cc4f5"];
  mesh [label="LoRa 433 MHz\nmesh / relay", shape=ellipse, fillcolor="#fff4df",
        color="#e2bd72"];
  gw [label="Home gateway\nESP32 + SX1278\nFreeRTOS", fillcolor="#e9f7ee",
      color="#9ed3ad"];
  wifi [label="Wi-Fi\nHTTP API", shape=ellipse, fillcolor="#f1ecff",
        color="#c3b2ea"];
  web [label="Dashboard\nLeaflet + JSON", fillcolor="#f5f5f7"];
  blynk [label="Blynk\noptional mirror", fillcolor="#f5f5f7"];

  p1 -> mesh [label="telemetry"];
  p2 -> mesh [label="telemetry"];
  mesh -> gw [label="RX / relay"];
  gw -> mesh [label="FIND command", style=dashed];
  mesh -> p2 [label="relay", style=dashed];
  gw -> wifi [label="JSON"];
  wifi -> web [label="HTTPS / local HTTP"];
  gw -> blynk [label="HTTPS", style=dotted];
}
"""

FLOW = r"""
digraph G {
  graph [rankdir=LR, bgcolor="white", pad=0.3, nodesep=0.4, ranksep=0.55,
         fontname="Helvetica", fontsize=10];
  node  [shape=box, style="rounded,filled", fontname="Helvetica", fontsize=9,
         color="#d2d2d7", fillcolor="#f5f5f7", penwidth=1.1, margin="0.14,0.08"];
  edge  [fontname="Helvetica", fontsize=7.5, color="#6e6e73", arrowsize=0.65];

  subgraph cluster_pet {
    label="Collar firmware"; fontname="Helvetica"; fontsize=10; color="#d2d2d7";
    gps [label="TaskGps\nNEO-6M parser"];
    snap [label="GPS snapshot\nmutex", shape=cylinder, fillcolor="#e8f1ff"];
    radio [label="TaskRadio\nLoRa state machine"];
    timer [label="software timer\n5 s", shape=note, fillcolor="#fff4df"];
    queue [label="RadioCfg queue", shape=parallelogram, fillcolor="#e9f7ee"];
    led [label="TaskLed\nqueue"];
    buzz [label="TaskBuzzer\nqueue"];
    console [label="TaskConsole\nserial menu"];

    gps -> snap [label="write"];
    snap -> radio [label="read"];
    timer -> radio [label="telemetry sem."];
    console -> queue [label="config"];
    queue -> radio [label="apply"];
    radio -> led [label="FIND"];
    radio -> buzz [label="FIND"];
  }

  subgraph cluster_gw {
    label="Gateway firmware"; fontname="Helvetica"; fontsize=10; color="#d2d2d7";
    lora [label="TaskLoRa\nRX / TX"];
    reg [label="Pet registry\nmutex", shape=cylinder, fillcolor="#e9f7ee"];
    web [label="TaskWeb\nHTTP API"];
    cloud [label="TaskCloud\nBlynk"];
  }

  radio -> lora [label="433 MHz", style=dashed];
  lora -> reg [label="update"];
  reg -> web [label="JSON"];
  reg -> cloud [label="mirror"];
  web -> queue [label="command queue", style=dashed];
}
"""

(ASSETS / "architecture.dot").write_text(ARCH.strip() + "\n", encoding="utf-8")
(ASSETS / "flowchart.dot").write_text(FLOW.strip() + "\n", encoding="utf-8")

for name in ("architecture", "flowchart"):
    subprocess.run(
        ["dot", "-Tpng", "-Gdpi=220", str(ASSETS / f"{name}.dot"),
         "-o", str(ASSETS / f"{name}.png")],
        check=True,
    )

# ---------------------------------------------------------------------------
# Gantt chart
# ---------------------------------------------------------------------------

tasks = [
    ("Hardware design & schematic", date(2026, 11, 9), date(2026, 11, 18)),
    ("Component procurement", date(2026, 11, 12), date(2026, 11, 22)),
    ("FreeRTOS firmware", date(2026, 11, 16), date(2026, 11, 30)),
    ("Gateway + web dashboard", date(2026, 11, 21), date(2026, 12, 3)),
    ("Integration & wiring", date(2026, 11, 27), date(2026, 12, 4)),
    ("Range / mesh testing", date(2026, 12, 1), date(2026, 12, 5)),
    ("Report & repository", date(2026, 12, 2), date(2026, 12, 6)),
]

fig, ax = plt.subplots(figsize=(9.2, 3.6), dpi=220)
colors = ["#0a84ff", "#5ac8fa", "#30b158", "#ff9f0a", "#bf5af2", "#ff375f", "#8e8e93"]
for i, (label, start, end) in enumerate(tasks):
    ax.barh(i, (end - start).days + 1, left=start, height=0.52,
            color=colors[i], alpha=0.9, edgecolor="white", linewidth=1.2)

ax.set_yticks(range(len(tasks)))
ax.set_yticklabels([t[0] for t in tasks], fontsize=8)
ax.invert_yaxis()
ax.xaxis.set_major_locator(mdates.DayLocator(interval=4))
ax.xaxis.set_major_formatter(mdates.DateFormatter("%d %b"))
ax.set_xlim(date(2026, 11, 8), date(2026, 12, 9))
ax.grid(axis="x", color="#e5e5ea", linewidth=0.8)
ax.set_axisbelow(True)
for spine in ("top", "right", "left"):
    ax.spines[spine].set_visible(False)
ax.spines["bottom"].set_color("#d2d2d7")
ax.tick_params(axis="x", colors="#6e6e73", labelsize=7)
ax.tick_params(axis="y", length=0)
ax.set_title("Project timeline — Group 6", loc="left", fontsize=10,
             color="#1d1d1f", pad=10)
fig.tight_layout()
fig.savefig(ASSETS / "gantt.png", bbox_inches="tight", facecolor="white")
plt.close(fig)

print("assets written to", ASSETS)
