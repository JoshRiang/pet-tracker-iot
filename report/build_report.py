#!/usr/bin/env python3
"""Build the final report from the course DOCX template."""

from copy import deepcopy
from pathlib import Path

from docx import Document
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Inches, Pt
from docx.text.paragraph import Paragraph

ROOT = Path(__file__).resolve().parent
TEMPLATE = Path(
    "/home/josh/.hermes/cache/documents/native-inputs/"
    "435532776622e4cbd9324f272b4d5c233531e9e6dab95e8a6afaf75811d44cde/"
    "doc_07053c888cb6_Format Laporan Proyek Akhir IOT.docx"
)
OUT_DOCX = ROOT / "WhereIsMyDoggie_Report.docx"
OUT_PDF = ROOT / "WhereIsMyDoggie_Report.pdf"

BODY_FONT = "Times New Roman"
BODY_SIZE = Pt(12)


def style_run(run, bold=False, italic=False, size=BODY_SIZE):
    run.font.name = BODY_FONT
    run.font.size = size
    run.bold = bold
    run.italic = italic
    rpr = run._element.get_or_add_rPr()
    rfonts = rpr.find("{http://schemas.openxmlformats.org/wordprocessingml/2006/main}rFonts")
    if rfonts is None:
        rfonts = OxmlElement("w:rFonts")
        rpr.append(rfonts)
    for attr in ("ascii", "hAnsi", "eastAsia", "cs"):
        rfonts.set(attr, BODY_FONT)


def set_para(paragraph, text, bold=False, italic=False, size=BODY_SIZE, align=None):
    text = text.replace("`", "")
    if align is not None:
        paragraph.alignment = align
    paragraph.clear()
    run = paragraph.add_run(text)
    style_run(run, bold=bold, italic=italic, size=size)
    paragraph.paragraph_format.space_after = Pt(6)
    paragraph.paragraph_format.line_spacing = 1.15


def add_after(reference, text, bold=False, italic=False, size=BODY_SIZE, align=WD_ALIGN_PARAGRAPH.JUSTIFY):
    new_p = OxmlElement("w:p")
    reference._p.addnext(new_p)
    paragraph = Paragraph(new_p, reference._parent)
    set_para(paragraph, text, bold=bold, italic=italic, size=size, align=align)
    return paragraph


def add_after_element(element, text, bold=False, italic=False, size=BODY_SIZE, align=WD_ALIGN_PARAGRAPH.JUSTIFY):
    new_p = OxmlElement("w:p")
    element.addnext(new_p)
    paragraph = Paragraph(new_p, doc)
    set_para(paragraph, text, bold=bold, italic=italic, size=size, align=align)
    return paragraph


def add_before_element(element, text, bold=False, italic=False, size=BODY_SIZE, align=WD_ALIGN_PARAGRAPH.JUSTIFY):
    new_p = OxmlElement("w:p")
    element.addprevious(new_p)
    paragraph = Paragraph(new_p, doc)
    set_para(paragraph, text, bold=bold, italic=italic, size=size, align=align)
    return paragraph


def page_break_before(element):
    new_p = OxmlElement("w:p")
    run = OxmlElement("w:r")
    br = OxmlElement("w:br")
    br.set(qn("w:type"), "page")
    run.append(br)
    new_p.append(run)
    element.addprevious(new_p)


def strip_numbering(paragraph):
    p_pr = paragraph._p.pPr
    if p_pr is not None:
        num_pr = p_pr.find(qn("w:numPr"))
        if num_pr is not None:
            p_pr.remove(num_pr)


def add_picture_after(reference, image, width_inches=6.2, caption=None):
    new_p = OxmlElement("w:p")
    reference._p.addnext(new_p)
    paragraph = Paragraph(new_p, reference._parent)
    paragraph.alignment = WD_ALIGN_PARAGRAPH.CENTER
    run = paragraph.add_run()
    run.add_picture(str(image), width=Inches(width_inches))
    last = paragraph
    if caption:
        last = add_after(paragraph, caption, italic=True, size=Pt(9), align=WD_ALIGN_PARAGRAPH.CENTER)
    return last


def set_table_borders(table):
    tbl_pr = table._tbl.tblPr
    borders = OxmlElement("w:tblBorders")
    for edge in ("top", "left", "bottom", "right", "insideH", "insideV"):
        element = OxmlElement(f"w:{edge}")
        element.set("{http://schemas.openxmlformats.org/wordprocessingml/2006/main}val", "single")
        element.set("{http://schemas.openxmlformats.org/wordprocessingml/2006/main}sz", "4")
        element.set("{http://schemas.openxmlformats.org/wordprocessingml/2006/main}space", "0")
        element.set("{http://schemas.openxmlformats.org/wordprocessingml/2006/main}color", "000000")
        borders.append(element)
    tbl_pr.append(borders)


def add_table_after(reference, rows, widths=None, font_size=Pt(9)):
    table = doc.add_table(rows=len(rows), cols=len(rows[0]))
    set_table_borders(table)
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    table.autofit = True
    for r, row in enumerate(rows):
        for c, value in enumerate(row):
            cell = table.cell(r, c)
            cell.text = ""
            paragraph = cell.paragraphs[0]
            paragraph.alignment = WD_ALIGN_PARAGRAPH.LEFT
            run = paragraph.add_run(str(value))
            style_run(run, bold=(r == 0), size=font_size)
            paragraph.paragraph_format.space_after = Pt(0)
            paragraph.paragraph_format.line_spacing = 1.0
            if widths:
                cell.width = Inches(widths[c])
    reference._p.addnext(table._tbl)
    return table


doc = Document(TEMPLATE)
paras = list(doc.paragraphs)

# ---------------------------------------------------------------------------
# Cover and preface
# ---------------------------------------------------------------------------

set_para(paras[6], "WHEREISMYDOGGIE", bold=True, size=Pt(20), align=WD_ALIGN_PARAGRAPH.CENTER)
subtitle = add_after(
    paras[6],
    "A LoRa-Based Pet Tracker with FreeRTOS",
    bold=False,
    italic=True,
    size=Pt(13),
    align=WD_ALIGN_PARAGRAPH.CENTER,
)

set_para(
    paras[27],
    "Puji syukur kami panjatkan atas selesainya proyek akhir IoT ini. Laporan ini "
    "mendokumentasikan rancangan dan implementasi WhereIsMyDoggie, sebuah pelacak "
    "hewan peliharaan berbasis ESP32, LoRa, dan FreeRTOS. Sistem terdiri dari dua "
    "kalung yang membaca koordinat GPS dan saling meneruskan paket, serta satu "
    "gateway rumah yang meneruskan data ke dashboard web dan, bila token tersedia, "
    "ke Blynk.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
add_after(
    paras[27],
    "Kami mengucapkan terima kasih kepada dosen pengampu dan asisten laboratorium "
    "yang telah membimbing kami dalam memahami arsitektur perangkat keras tingkat "
    "rendah, pemrograman konkuren, dan integrasi jaringan nirkabel. Laporan ini "
    "membedakan dengan jelas antara hasil yang sudah diverifikasi (kompilasi "
    "firmware) dan pengujian perangkat keras yang masih berlangsung.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(paras[41], "Depok, 6 Desember 2026", align=WD_ALIGN_PARAGRAPH.CENTER)
set_para(paras[44], "Group 6", align=WD_ALIGN_PARAGRAPH.CENTER)

# ---------------------------------------------------------------------------
# Chapter 1
# ---------------------------------------------------------------------------

set_para(
    paras[61],
    "Pet owners in dense residential areas face a practical monitoring problem. "
    "A cat or dog can leave a house through a gate, follow a scent, or slip out "
    "during a storm, and the search window is short. Commercial GPS collars solve "
    "this with a cellular modem, but every collar needs a SIM card, a data plan, "
    "and a recurring subscription. A Wi-Fi or Bluetooth tag avoids the subscription "
    "but loses range after a few dozen metres, which is exactly the distance at "
    "which a pet is most difficult to find.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[62],
    "LoRa is a useful middle ground. It uses licence-free sub-GHz bands, reaches "
    "hundreds of metres to several kilometres depending on terrain and antenna, "
    "and costs far less energy per bit than cellular. The trade-off is a very small "
    "payload and a low duty cycle, so the firmware must send compact packets and "
    "must not spend time blocking on GPS or serial input.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[63],
    "The project therefore asks for a complete two-hop system: a battery-powered "
    "collar that reads GPS and transmits telemetry, a second collar that can relay "
    "the first collar's packet, and a mains-powered gateway that bridges LoRa to a "
    "Wi-Fi dashboard. The main software problem is concurrency. GPS parsing, radio "
    "reception, indicator patterns, and the serial console all need to make "
    "progress at the same time; a single blocking `loop()` would drop packets while "
    "waiting for a GPS sentence or a new menu character.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

set_para(
    paras[66],
    "WhereIsMyDoggie uses three ESP32 boards. Each collar combines an ESP32 DevKit, "
    "a u-blox NEO-6M GPS receiver, and a Ra-02 SX1278 LoRa transceiver. The collar "
    "reads latitude, longitude, satellite count, and battery voltage, then sends a "
    "compact telemetry frame every five seconds. A passive buzzer and a bright LED "
    "let the owner locate the animal after a FIND command. A 100 kOhm / 100 kOhm "
    "divider on GPIO 34 gives a rough battery reading without an extra fuel-gauge IC.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[67],
    "The home gateway uses the same LoRa wiring. It receives every collar packet, "
    "keeps the latest state in a mutex-protected registry, and serves a small HTTP "
    "API over the house Wi-Fi. The dashboard is a static Leaflet page; it polls the "
    "gateway and draws one marker per collar. When a Blynk token is configured, a "
    "second task mirrors each collar's state to a virtual pin, so the same data can "
    "be watched from outside the house. The second collar is not a spare: it is a "
    "relay. If collar P2 is too far from the gateway, collar P1 can forward its "
    "packet with an incremented hop counter.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

set_para(
    paras[71],
    "The system must acquire a valid GPS fix and transmit latitude, longitude, "
    "satellite count, and battery percentage at least once every five seconds.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[72],
    "The gateway must receive and retain the latest state of at least two collars, "
    "and expose it as JSON without blocking radio reception.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[73],
    "A FIND command from the dashboard must reach the target collar and activate its "
    "LED and buzzer; the design target is under two seconds on a clear channel.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[74],
    "A collar must relay a packet from the other collar when the direct link is "
    "unavailable, with a maximum of two hops and duplicate suppression.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
extra = add_after(
    paras[74],
    "Both firmware images must build for the ESP32 Arduino core, the dashboard must "
    "load without JavaScript errors, and no Wi-Fi password or Blynk token may be "
    "committed to the repository.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

roles = doc.tables[0]
role_rows = [
    ("Hardware design and power", "Schematic, collar assembly, battery divider, and power budget", "Otniel Kristian Sianturi"),
    ("LoRa and mesh firmware", "Radio configuration, packet format, relay logic, and range testing", "Arkaan Pasya Seplitara"),
    ("Gateway and cloud", "Wi-Fi, HTTP API, Blynk mirror, and network recovery", "Michael Christian"),
    ("FreeRTOS integration and dashboard", "Task layout, GPS integration, web dashboard, and report", "Joshua Richardo Riangkamang"),
    ("Testing and documentation", "Test plan, wiring photos, build log, and repository hygiene", "All members"),
]
for row_index, values in enumerate(role_rows, start=1):
    for column_index, value in enumerate(values):
        cell = roles.cell(row_index, column_index)
        cell.text = ""
        paragraph = cell.paragraphs[0]
        run = paragraph.add_run(value)
        style_run(run, size=Pt(9))
        paragraph.paragraph_format.space_after = Pt(0)

set_para(
    paras[81],
    "The project runs from the second week of November to the submission deadline on "
    "6 December 2026. Hardware design and procurement overlap deliberately: the "
    "schematic is frozen early, while the firmware is developed against the pin map. "
    "Integration starts only after both collar boards and the gateway are wired. The "
    "final week is reserved for range testing, mesh testing, and the report.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
add_picture_after(paras[81], ROOT / "assets" / "gantt.png", width_inches=6.2,
                  caption="Figure 1. Project timeline and milestones.")
set_para(
    paras[82],
    "Hardware design completion: 18 November 2026. The schematic, pin map, and power "
    "budget are frozen; no new sensor is added after this point.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
milestone = add_after(
    paras[82],
    "Software development: 16 November – 3 December 2026. Collar and gateway "
    "firmware are developed in parallel, with the shared packet parser kept in "
    "code/common/protocol.h.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
milestone = add_after(
    milestone,
    "Integration and testing: 27 November – 5 December 2026. Both collars and the "
    "gateway are powered together; the team checks GPS fix, peer-to-peer LoRa, mesh "
    "relay, and the HTTP API.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
add_after(
    milestone,
    "Final assembly and submission: 6 December 2026. The repository, report PDF, and "
    "documentation folder are finalized; git push --force is not used.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

# ---------------------------------------------------------------------------
# Chapter 2
# ---------------------------------------------------------------------------

set_para(
    paras[105],
    "The hardware is split into two identical collar boards and one gateway board. "
    "All three use the same LoRa pin map, so a single radio configuration can be "
    "reused. The collar adds a GPS receiver, a LED, a buzzer driver, and a battery "
    "divider. The gateway adds only a status LED and a USB power input. The LoRa "
    "module is powered from 3.3 V; the 5 V rail is reserved for the USB input and "
    "must never reach the SX1278.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[106],
    "The GPS receiver is connected to UART2 with crossed data lines: GPS TX to "
    "GPIO 16 and GPS RX to GPIO 17. The LoRa module uses the ESP32 VSPI bus: SCK on "
    "GPIO 18, MISO on GPIO 19, MOSI on GPIO 23, NSS on GPIO 5, reset on GPIO 14, and "
    "DIO0 on GPIO 2. The LED is driven from GPIO 26 through a 220 Ohm resistor. The "
    "buzzer is a passive type driven through a 2N2222 transistor and a 1 kOhm base "
    "resistor from GPIO 25; the transistor is required because the ESP32 pin cannot "
    "source the buzzer current directly.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
figure2 = add_picture_after(paras[106], ROOT / "assets" / "architecture.png", width_inches=6.2,
                            caption="Figure 2. System architecture: two collars, a LoRa mesh, and a Wi-Fi gateway.")

wiring_rows = [
    ("Module", "Signal", "ESP32 pin", "Note"),
    ("LoRa SX1278", "NSS / CS", "GPIO 5", "SPI chip select"),
    ("LoRa SX1278", "SCK", "GPIO 18", "SPI clock"),
    ("LoRa SX1278", "MISO", "GPIO 19", "SPI data out"),
    ("LoRa SX1278", "MOSI", "GPIO 23", "SPI data in"),
    ("LoRa SX1278", "RST", "GPIO 14", "radio reset"),
    ("LoRa SX1278", "DIO0", "GPIO 2", "packet interrupt"),
    ("LoRa SX1278", "VCC / GND", "3V3 / GND", "never 5 V"),
    ("NEO-6M", "TX → ESP32 RX", "GPIO 16", "UART2"),
    ("NEO-6M", "RX ← ESP32 TX", "GPIO 17", "UART2"),
    ("LED", "anode + 220 Ohm", "GPIO 26", "active high"),
    ("Buzzer + 2N2222", "base + 1 kOhm", "GPIO 25", "active high"),
    ("Battery divider", "midpoint", "GPIO 34", "100 kOhm / 100 kOhm"),
]
wiring_table = add_table_after(figure2, wiring_rows, widths=[1.3, 1.4, 1.1, 2.2], font_size=Pt(8.5))
page_break_before(wiring_table._tbl)
add_before_element(
    wiring_table._tbl,
    "Table 2. Collar and gateway pin map. The gateway uses the same LoRa rows and "
    "adds a status LED on GPIO 26.",
    italic=True,
    size=Pt(9),
    align=WD_ALIGN_PARAGRAPH.CENTER,
)

set_para(
    paras[108],
    "The firmware is organized around FreeRTOS tasks rather than a single Arduino "
    "loop. The collar has five tasks: `TaskGps` parses NMEA sentences and publishes "
    "a snapshot; `TaskRadio` owns every LoRa call; `TaskLed` and `TaskBuzzer` run "
    "indicator patterns; and `TaskConsole` handles the serial menu. The gateway has "
    "four tasks: `TaskLoRa`, `TaskWeb`, `TaskCloud`, and `TaskStatus`. All task "
    "functions use `vTaskDelay` or a blocking queue receive, so the scheduler can "
    "run another task instead of spinning.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[109],
    "Three synchronization mechanisms are used. A mutex protects the GPS snapshot "
    "because `TaskGps` writes it while `TaskRadio` and the console read it. A second "
    "mutex protects the gateway's pet registry because the radio task writes it while "
    "the web and Blynk tasks read it. Queues carry work between tasks: the console "
    "posts a `RadioCfg` item to `TaskRadio`, the radio task posts an `IndicatorCmd` "
    "to the LED and buzzer tasks, and the gateway web task posts a `PetCommand` to "
    "the radio task. No task calls another task's peripheral directly.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[110],
    "The collar uses a FreeRTOS software timer for the five-second telemetry "
    "cadence. The timer callback does not touch SPI; it only gives a binary "
    "semaphore. `TaskRadio` takes that semaphore, reads the latest GPS snapshot, "
    "formats a packet, and transmits. A hardware interrupt on DIO0 gives the same "
    "task a second semaphore when a LoRa packet arrives. The task also polls DIO0 "
    "every ten milliseconds as a fallback, because the interrupt can be missed if a "
    "packet arrives during a radio configuration change.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[111],
    "The shared packet format is deliberately small and human-readable. A telemetry "
    "frame is `PET|ID=P1|SEQ=42|FIX=1|LAT=-6.362760|LNG=106.827050|SAT=8|BAT=87|HOP=0`. "
    "A command is `CMD|TGT=P1|ACT=FIND|N=5`. The parser uses `sscanf` with bounded "
    "field widths, so a malformed or oversized packet is rejected before it reaches "
    "the registry. `FIX=0` tells the gateway to ignore the coordinates.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
figure3 = add_picture_after(paras[111], ROOT / "assets" / "flowchart.png", width_inches=6.2,
                            caption="Figure 3. FreeRTOS task, queue, and mutex layout.")

task_rows = [
    ("Firmware", "Task", "Core", "Priority", "Responsibility"),
    ("Collar", "TaskGps", "0", "2", "NMEA parser, GPS snapshot"),
    ("Collar", "TaskRadio", "1", "4", "LoRa RX/TX, relay, telemetry timer"),
    ("Collar", "TaskLed", "1", "1", "LED pattern"),
    ("Collar", "TaskBuzzer", "1", "1", "Siren pattern"),
    ("Collar", "TaskConsole", "1", "1", "Serial menu, configuration queue"),
    ("Gateway", "TaskLoRa", "1", "4", "Radio RX, command TX, registry"),
    ("Gateway", "TaskWeb", "0", "2", "Wi-Fi, mDNS, HTTP API"),
    ("Gateway", "TaskCloud", "0", "1", "Blynk HTTPS mirror"),
    ("Gateway", "TaskStatus", "1", "1", "Wi-Fi status LED"),
]
task_table = add_table_after(figure3, task_rows, widths=[0.7, 1.1, 0.5, 0.7, 3.0], font_size=Pt(8.5))
add_before_element(
    task_table._tbl,
    "Table 3. FreeRTOS task layout. Priorities are relative; the radio task has the "
    "highest priority because a missed packet cannot be recovered.",
    italic=True,
    size=Pt(9),
    align=WD_ALIGN_PARAGRAPH.CENTER,
)

set_para(
    paras[114],
    "Integration is a four-step boot sequence. First, the collar initializes the LED "
    "and buzzer pins, starts UART2, creates the mutexes, queues, semaphores, and "
    "software timer, and initializes the LoRa radio. Second, it creates the five "
    "tasks and starts the telemetry timer. Third, `TaskGps` begins publishing a "
    "snapshot; `TaskRadio` sends the first telemetry frame once the timer fires. "
    "Fourth, the gateway receives the frame, updates its registry, and the web task "
    "serves it to the dashboard.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
add_after(
    paras[114],
    "The command path runs in the opposite direction. The dashboard sends "
    "`POST /api/command` with a target and an action. `TaskWeb` validates the JSON, "
    "queues a `PetCommand`, and returns HTTP 202. `TaskLoRa` formats the command and "
    "transmits it three times with a short gap. The target collar parses the command, "
    "checks the target field against its own ID, and posts an indicator command. The "
    "LED and buzzer tasks then run their patterns without blocking the radio task.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
add_after(
    paras[114],
    "Two failure paths are handled explicitly. If the GPS has no fix, the collar "
    "sends `FIX=0` and the gateway keeps the last known position but marks it stale "
    "after 30 seconds. If the gateway loses Wi-Fi, the web task keeps retrying in the "
    "background while the LoRa task continues to receive; the dashboard simply shows "
    "the gateway as offline. Credentials live in `secrets.h`, which is git-ignored.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

# ---------------------------------------------------------------------------
# Chapter 3
# ---------------------------------------------------------------------------

set_para(
    paras[134],
    "Testing is divided into host-side verification and hardware verification. The "
    "host-side test compiles both sketches with the ESP32 Arduino core and checks "
    "that the shared protocol header is accepted by both translation units. The "
    "hardware test plan covers GPS fix acquisition, peer-to-peer LoRa at increasing "
    "distance, mesh relay with P1 between P2 and the gateway, FIND latency, battery "
    "readings, and dashboard behaviour when the gateway is unreachable.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[135],
    "The compile test was executed on 6 December 2026 with `arduino-cli 1.5.1`, "
    "ESP32 core 3.3.12, LoRa 0.8.0, TinyGPSPlus 1.0.3, and ArduinoJson 7.4.3. Both "
    "images built without errors. The hardware tests below have not been executed at "
    "the time of writing; the wiring is still being finalized.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

test_rows = [
    ("Test", "Method", "Result", "Status"),
    ("Collar firmware build", "arduino-cli compile --fqbn esp32:esp32:esp32 code/pet",
     "331,219 B flash (25%), 23,360 B RAM (7%)", "Pass"),
    ("Gateway firmware build", "arduino-cli compile --fqbn esp32:esp32:esp32 code/master",
     "998,432 B flash (76%), 49,792 B RAM (15%)", "Pass"),
    ("GPS fix", "NEO-6M outdoors, serial monitor", "Not executed yet", "Pending"),
    ("Peer-to-peer LoRa", "Two collars, 100 m line of sight", "Not executed yet", "Pending"),
    ("Mesh relay", "P1 between P2 and gateway", "Not executed yet", "Pending"),
    ("FIND latency", "Dashboard button → LED/buzzer", "Not executed yet", "Pending"),
    ("HTTP API", "GET /api/pets from browser", "Not executed yet", "Pending"),
    ("Blynk mirror", "Token configured, virtual pin V1", "Not executed yet", "Pending"),
]
test_table = add_table_after(paras[135], test_rows, widths=[1.5, 2.1, 1.9, 0.7], font_size=Pt(8.5))
add_before_element(
    test_table._tbl,
    "Table 4. Verification matrix. Only the two build rows are reproduced results; "
    "the remaining rows are the hardware test plan and are deliberately marked "
    "pending rather than reported as passed.",
    italic=True,
    size=Pt(9),
    align=WD_ALIGN_PARAGRAPH.CENTER,
)

set_para(
    paras[138],
    "The reproducible result is that both firmware images compile for the target "
    "board and fit comfortably within the ESP32 memory budget. The collar uses about "
    "a quarter of the 1.31 MB application partition and 7% of static RAM, leaving "
    "room for a larger GPS library or additional sensors. The gateway uses about "
    "three quarters of the application partition because the Wi-Fi, HTTP, mDNS, and "
    "ArduinoJson stacks are linked in; it still leaves roughly 277 KB of heap for "
    "the web server and TLS handshake.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[140],
    "Table 4 is the authoritative result table. A screenshot of the build log is not "
    "used as evidence because the same numbers are reproducible with the command in "
    "the table.",
    italic=True,
    size=Pt(9),
    align=WD_ALIGN_PARAGRAPH.CENTER,
)
set_para(
    paras[141],
    "The expected radio result is a few hundred metres in an open residential area "
    "at SF7 and 125 kHz bandwidth. That expectation is not a measurement. The team "
    "still needs to log RSSI and SNR at 100 m, 200 m, and 400 m, and to confirm that "
    "the second collar actually relays when the first collar is shielded by a house.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

set_para(
    paras[144],
    "The main strength of the implementation is the task boundary around the radio. "
    "Every SPI call happens on `TaskRadio`, so the console, GPS parser, and indicator "
    "tasks cannot corrupt a packet. The main weakness is that the current build has "
    "not been exercised on hardware. The GPS antenna placement, the 3.3 V rail under "
    "LoRa transmit bursts, and the real range of the Ra-02 modules are still open "
    "questions.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[145],
    "The next iteration should add a brown-out log, measure the collar current in "
    "active and sleep modes, and replace the fixed five-second cadence with an "
    "adaptive timer that slows down when the pet is stationary. The mesh should also "
    "gain a small routing table so a relay does not forward the same packet twice. "
    "These are improvements, not blockers for the current submission.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

# ---------------------------------------------------------------------------
# Chapter 4
# ---------------------------------------------------------------------------

set_para(
    paras[149],
    "WhereIsMyDoggie demonstrates that a low-cost ESP32 and a pair of SX1278 radios "
    "can carry GPS telemetry from a pet collar to a home gateway without a cellular "
    "subscription. The design uses a second collar as a relay, a mutex-protected GPS "
    "snapshot, a mutex-protected gateway registry, queues for commands and "
    "indicators, and a software timer for the five-second cadence.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(
    paras[150],
    "The software is complete enough to build and flash, but the hardware claims in "
    "this report stop at compilation. The next milestone is not another feature; it "
    "is a measured range test and a photograph of the final harness. Once those "
    "exist, the project can be evaluated on the same criteria as a commercial collar: "
    "time to first fix, update latency, relay success rate, and battery life.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

# ---------------------------------------------------------------------------
# References
# ---------------------------------------------------------------------------

paras[162].paragraph_format.page_break_before = True

references = [
    "[1] Espressif Systems, “ESP32 Series Datasheet,” 2024. [Online]. Available: https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf",
    "[2] Semtech, “SX1276/77/78/79 Datasheet,” 2020. [Online]. Available: https://www.semtech.com/products/wireless-rf/lora-connect/sx1278",
    "[3] u-blox, “NEO-6 u-blox 6 GPS Modules Datasheet,” 2011. [Online]. Available: https://www.u-blox.com/en/product/neo-6-series",
    "[4] FreeRTOS, “FreeRTOS Kernel Quick Start Guide,” 2024. [Online]. Available: https://www.freertos.org/FreeRTOS-quick-start-guide.html",
    "[5] Blynk, “Blynk Documentation,” 2026. [Online]. Available: https://docs.blynk.io/",
    "[6] M. Hart, “TinyGPSPlus,” GitHub, 2024. [Online]. Available: https://github.com/mikalhart/TinyGPSPlus",
    "[7] Sandeep Mistry, “LoRa,” GitHub, 2020. [Online]. Available: https://github.com/sandeepmistry/arduino-LoRa",
]
for index, ref_text in zip(range(164, 171), references):
    reference_para = paras[index]
    strip_numbering(reference_para)
    set_para(reference_para, ref_text, size=Pt(10), align=WD_ALIGN_PARAGRAPH.LEFT)
    reference_para.paragraph_format.left_indent = Inches(0.35)
    reference_para.paragraph_format.first_line_indent = Inches(-0.35)

# ---------------------------------------------------------------------------
# Appendices
# ---------------------------------------------------------------------------

set_para(paras[190], "Appendix A: Project Schematic", bold=True)
set_para(
    paras[191],
    "The final schematic will be attached after the harness is soldered. The pin map "
    "used by the current firmware is listed in Table 2; the LoRa module is 3.3 V only, "
    "and the battery divider must not exceed the ESP32 ADC range.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)
set_para(paras[192], "Appendix B: Documentation", bold=True)
set_para(
    paras[193],
    "Build photographs are intentionally not included yet. The wiring is still being "
    "finalized, and the team does not want to present a temporary harness as the final "
    "assembly. The `docs/` folder in the repository is reserved for those photographs.",
    align=WD_ALIGN_PARAGRAPH.JUSTIFY,
)

# Remove the template's sample breadboard photo. It is not evidence from this
# project, and the report explicitly avoids presenting stock images as results.
for shape in list(doc.inline_shapes):
    if abs(shape.width.inches - 4.45) < 0.2 and abs(shape.height.inches - 2.5) < 0.3:
        shape._inline.getparent().remove(shape._inline)

# Document properties
doc.core_properties.title = "WhereIsMyDoggie — A LoRa-Based Pet Tracker with FreeRTOS"
doc.core_properties.author = "Group 6, Department of Electrical Engineering, Universitas Indonesia"
doc.core_properties.subject = "Real Time Systems and Internet of Things final project"

doc.save(OUT_DOCX)

print(f"wrote {OUT_DOCX}")
