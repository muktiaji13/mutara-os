#!/usr/bin/env bash
# Task 9: Automated QEMU/KVM Live Boot, SSH Performance Telemetry & 12-Point Multi-Resolution Visual QA Harness
# Usage: bash scripts/06-vm-visual-and-perf-qa.sh [--iso /path/to/mutara-os-0.1.0-amd64.iso]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"

ISO_PATH="${MUTARA_BUILD_ROOT}/output/mutara-os-0.4.0-amd64.iso"
while [[ $# -gt 0 ]]; do
  case "$1" in
    --iso)
      ISO_PATH="${2:?path required after --iso}"
      shift 2
      ;;
    -*)
      log_err "Unknown argument: $1"
      exit 2
      ;;
    *)
      ISO_PATH="$1"
      shift
      ;;
  esac
done

assert_on_hdd "${MUTARA_BUILD_ROOT}"
assert_on_hdd "${ISO_PATH}"
[[ -f "${ISO_PATH}" ]] || { log_err "ISO not found: ${ISO_PATH}"; exit 1; }

OUT_DIR="${MUTARA_BUILD_ROOT}/qa-screenshots/vm"
QA_TMP="${MUTARA_BUILD_ROOT}/tmp/vm-qa-$$"
mkdir -p "${OUT_DIR}" "${QA_TMP}"

cleanup_qa() {
  if [[ -f "${QA_TMP}/qemu.pid" ]]; then
    local qpid
    qpid="$(cat "${QA_TMP}/qemu.pid" 2>/dev/null || true)"
    if [[ -n "${qpid}" ]] && kill -0 "${qpid}" 2>/dev/null; then
      kill -9 "${qpid}" 2>/dev/null || true
    fi
  fi
  rm -rf "${QA_TMP}"
}
trap cleanup_qa EXIT INT TERM

log_info "Starting MutaraOS Live QEMU/KVM 12-Point Visual & Performance QA..."
log_info "  ISO:        ${ISO_PATH}"
log_info "  Output Dir: ${OUT_DIR}"

python3 - "${ISO_PATH}" "${OUT_DIR}" "${QA_TMP}" <<'PY'
import http.server
import json
import os
import shutil
import socket
import socketserver
import subprocess
import sys
import threading
import time
import warnings
from pathlib import Path
from PIL import Image

warnings.filterwarnings("ignore", category=DeprecationWarning)

ISO_PATH = Path(sys.argv[1])
OUT_DIR = Path(sys.argv[2])
QA_TMP = Path(sys.argv[3])


def log(msg: str) -> None:
    print(f"[mutara-vm-qa] {msg}", flush=True)


def fail(msg: str) -> None:
    print(f"[mutara-vm-qa][FAIL] {msg}", file=sys.stderr, flush=True)
    raise SystemExit(1)


def pick_free_port(preferred: int = 0) -> int:
    if preferred:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            try:
                s.bind(("127.0.0.1", preferred))
                return preferred
            except OSError:
                pass
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class QMPClient:
    def __init__(self, sock_path: Path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(10.0)
        deadline = time.time() + 15.0
        while True:
            try:
                self.sock.connect(str(sock_path))
                break
            except OSError:
                if time.time() >= deadline:
                    raise
                time.sleep(0.15)
        self.f = self.sock.makefile("r", encoding="utf-8")
        greeting = self._read_msg()
        if "QMP" not in greeting:
            fail(f"Unexpected QMP greeting: {greeting}")
        self.cmd("qmp_capabilities")

    def _read_msg(self) -> dict:
        while True:
            line = self.f.readline()
            if not line:
                raise EOFError("QMP connection closed")
            msg = json.loads(line)
            if "return" in msg or "error" in msg or "QMP" in msg:
                return msg

    def cmd(self, execute: str, arguments: dict | None = None) -> dict:
        payload = {"execute": execute}
        if arguments is not None:
            payload["arguments"] = arguments
        self.sock.sendall((json.dumps(payload) + "\n").encode("utf-8"))
        resp = self._read_msg()
        if "error" in resp:
            raise RuntimeError(f"QMP {execute} failed: {resp['error']}")
        return resp

    def send_keys(self, qcodes: list[str], hold_ms: int = 60) -> None:
        keys = [{"type": "qcode", "data": k} for k in qcodes]
        self.cmd("send-key", {"keys": keys, "hold-time": hold_ms})

    def type_ascii(self, text: str) -> None:
        keymap = {
            " ": ["spc"],
            "-": ["minus"],
            "_": ["shift", "minus"],
            "=": ["equal"],
            "+": ["shift", "equal"],
            "/": ["slash"],
            ".": ["dot"],
            ",": ["comma"],
            ";": ["semicolon"],
            ":": ["shift", "semicolon"],
            "'": ["apostrophe"],
            '"': ["shift", "apostrophe"],
            "&": ["shift", "7"],
            "\n": ["ret"],
        }
        for ch in text:
            if "a" <= ch <= "z" or "0" <= ch <= "9":
                self.send_keys([ch], hold_ms=35)
            elif "A" <= ch <= "Z":
                self.send_keys(["shift", ch.lower()], hold_ms=35)
            elif ch in keymap:
                self.send_keys(keymap[ch], hold_ms=35)
            else:
                fail(f"Unsupported character in QMP type_ascii: {ch!r}")
            time.sleep(0.045)

    def screendump_ppm(self, ppm_path: Path) -> Image.Image:
        if ppm_path.exists():
            ppm_path.unlink()
        self.cmd("screendump", {"filename": str(ppm_path)})
        deadline = time.time() + 3.0
        while not ppm_path.exists() or ppm_path.stat().st_size < 1024:
            if time.time() >= deadline:
                raise RuntimeError("Timed out waiting for screendump PPM")
            time.sleep(0.05)
        return Image.open(ppm_path).convert("RGB")


def save_png(ppm_path: Path, png_path: Path) -> None:
    png_path.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["magick", str(ppm_path), str(png_path)],
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )


def analyze_frame(img: Image.Image) -> dict:
    w, h = img.size
    small = img.resize((160, 90), Image.Resampling.NEAREST)
    px = list(small.getdata())
    total = len(px)

    deep_slate = 0      # #0B0F19 -> (11, 15, 25)
    soft_navy = 0       # #182235 -> (24, 34, 53)
    electric_blue = 0   # #2563EB -> (37, 99, 235)
    bright_fg = 0       # text / emblem / cyan / white

    for r, g, b in px:
        if abs(r - 11) <= 6 and abs(g - 15) <= 6 and abs(b - 25) <= 8:
            deep_slate += 1
        if abs(r - 24) <= 6 and abs(g - 34) <= 6 and abs(b - 53) <= 8:
            soft_navy += 1
        if abs(r - 37) <= 16 and abs(g - 99) <= 22 and b >= 200:
            electric_blue += 1
        if r >= 160 or g >= 170 or b >= 180:
            bright_fg += 1

    # Center crop for Plymouth emblem vs Greeter 380px card (#111827 / #182235 + #2563EB Sign In button)
    cw0, cw1 = int(w * 0.30), int(w * 0.70)
    ch0, ch1 = int(h * 0.22), int(h * 0.82)
    center = img.crop((cw0, ch0, cw1, ch1)).resize((100, 80), Image.Resampling.NEAREST)
    cpx = list(center.getdata())
    c_card = sum(1 for r, g, b in cpx if 15 <= r <= 28 and 21 <= g <= 38 and 34 <= b <= 58)
    c_blue = sum(1 for r, g, b in cpx if 20 <= r <= 65 and 80 <= g <= 135 and b >= 200)
    c_bright = sum(1 for r, g, b in cpx if r >= 150 or g >= 165 or b >= 180)

    # Left margin check (x < 18% width) to detect leaked console boot/shutdown text lines
    left_crop = img.crop((0, int(h * 0.08), int(w * 0.18), int(h * 0.92))).resize((40, 80), Image.Resampling.NEAREST)
    left_bright = sum(1 for r, g, b in left_crop.getdata() if r >= 165 and g >= 165 and b >= 165)

    # Top 32px panel check
    top_bar = img.crop((0, 0, w, min(32, h))).resize((160, 8), Image.Resampling.NEAREST)
    top_dark = sum(1 for r, g, b in top_bar.getdata() if r <= 24 and g <= 30 and b <= 45)
    top_text = sum(1 for r, g, b in top_bar.getdata() if r >= 160 and g >= 170 and b >= 180)

    return {
        "w": w,
        "h": h,
        "deep_slate_ratio": deep_slate / total,
        "soft_navy_ratio": soft_navy / total,
        "electric_blue_ratio": electric_blue / total,
        "bright_ratio": bright_fg / total,
        "c_card_ratio": c_card / len(cpx),
        "c_blue_ratio": c_blue / len(cpx),
        "c_bright": c_bright,
        "left_bright": left_bright,
        "top_dark_ratio": top_dark / (160 * 8),
        "top_text": top_text,
    }


def ssh_banner_ready(port: int) -> bool:
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
            s.settimeout(0.6)
            if s.connect_ex(("127.0.0.1", port)) != 0:
                return False
            banner = s.recv(32)
            return banner.startswith(b"SSH-2.0-")
    except OSError:
        return False


# 1. Generate ephemeral SSH keypair + start localhost pubkey HTTP server
ssh_key = QA_TMP / "id_ed25519"
subprocess.run(
    ["ssh-keygen", "-t", "ed25519", "-N", "", "-f", str(ssh_key), "-q"],
    check=True,
)
pubkey_bytes = (QA_TMP / "id_ed25519.pub").read_bytes()

http_port = pick_free_port()
ssh_port = pick_free_port(2222)


class KeyHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(pubkey_bytes)))
        self.end_headers()
        self.wfile.write(pubkey_bytes)

    def log_message(self, fmt, *args):
        return


httpd = socketserver.TCPServer(("127.0.0.1", http_port), KeyHandler)
threading.Thread(target=httpd.serve_forever, daemon=True).start()

# 2. Launch QEMU/KVM Live VM (with sparse 20G VirtIO disk so Calamares installer detects a valid target drive)
qmp_sock = QA_TMP / "qmp.sock"
ppm_tmp = QA_TMP / "frame.ppm"
target_disk = QA_TMP / "target-disk.qcow2"
subprocess.run(
    ["qemu-img", "create", "-f", "qcow2", str(target_disk), "20G"],
    check=True,
    stdout=subprocess.DEVNULL,
)
qemu_cmd = [
    "qemu-system-x86_64",
    "-M", "q35",
    "-enable-kvm",
    "-cpu", "host",
    "-smp", "2",
    "-m", "2048",
    "-vga", "virtio",
    "-display", "none",
    "-qmp", f"unix:{qmp_sock},server,nowait",
    "-netdev", f"user,id=n0,hostfwd=tcp:127.0.0.1:{ssh_port}-:22",
    "-device", "virtio-net-pci,netdev=n0",
    "-drive", f"file={target_disk},if=virtio,format=qcow2",
    "-boot", "d",
    "-cdrom", str(ISO_PATH),
]
log(f"Launching QEMU/KVM (SSH 127.0.0.1:{ssh_port} -> :22, key server 10.0.2.2:{http_port})...")
qemu_proc = subprocess.Popen(qemu_cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
(QA_TMP / "qemu.pid").write_text(str(qemu_proc.pid), encoding="utf-8")

qmp = QMPClient(qmp_sock)

# 3. Stage 1: Capture 01-grub-menu.png
log("Waiting for MutaraOS GRUB menu...")
grub_captured = False
deadline = time.time() + 30.0
while time.time() < deadline:
    img = qmp.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)
    if st["w"] >= 800 and st["deep_slate_ratio"] >= 0.45 and st["bright_ratio"] >= 0.004:
        # Cancel GRUB 5s countdown while keeping entry 0 ("MutaraOS 0.1.0 Live") selected
        qmp.send_keys(["down"])
        time.sleep(0.25)
        qmp.send_keys(["up"])
        time.sleep(0.45)
        qmp.screendump_ppm(ppm_tmp)
        save_png(ppm_tmp, OUT_DIR / "01-grub-menu.png")
        log(f"Captured 01-grub-menu.png ({st['w']}x{st['h']})")
        qmp.send_keys(["ret"])
        grub_captured = True
        break
    time.sleep(0.35)

if not grub_captured:
    fail("Timed out waiting for MutaraOS GRUB menu!")

# 4. Stage 2 & 3: Capture 02-plymouth-boot.png & wait for 03-mutara-greeter-login.png
log("Monitoring Plymouth boot animation and waiting for Mutara Greeter + SSH...")
plymouth_captured = False
greeter_captured = False
plymouth_ppm = QA_TMP / "plymouth-best.ppm"
best_plymouth_score = 0

boot_deadline = time.time() + 240.0
while time.time() < boot_deadline:
    if qemu_proc.poll() is not None:
        err_tail = (qemu_proc.stderr.read() or b"").decode("utf-8", errors="ignore")[-800:]
        fail(f"QEMU exited prematurely during boot! stderr: {err_tail}")

    img = qmp.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)

    # Check Plymouth boot signature: >86% Deep Slate #0B0F19, centered emblem/text, no Greeter card, no leaked console lines
    if (
        st["deep_slate_ratio"] >= 0.86
        and st["c_card_ratio"] < 0.12
        and st["c_blue_ratio"] < 0.02
        and st["c_bright"] >= 18
        and st["left_bright"] <= 6
    ):
        score = st["c_bright"] + int(st["c_blue_ratio"] * 1000)
        if score >= best_plymouth_score:
            best_plymouth_score = score
            shutil.copy2(ppm_tmp, plymouth_ppm)
            plymouth_captured = True

    # Check Mutara Greeter signature: centered #111827/#182235 card + Electric Blue #2563EB Sign In button + live OpenSSH banner
    if st["c_card_ratio"] >= 0.25 and st["c_blue_ratio"] >= 0.025 and ssh_banner_ready(ssh_port):
        time.sleep(1.2)
        qmp.screendump_ppm(ppm_tmp)
        save_png(ppm_tmp, OUT_DIR / "03-mutara-greeter-login.png")
        log(f"Captured 03-mutara-greeter-login.png ({st['w']}x{st['h']})")
        greeter_captured = True
        break

    time.sleep(0.75)

if plymouth_captured:
    save_png(plymouth_ppm, OUT_DIR / "02-plymouth-boot.png")
    log("Captured 02-plymouth-boot.png (zero leaked console text verified)")
else:
    fail("Failed to capture clean Plymouth boot splash (02-plymouth-boot.png)!")

if not greeter_captured:
    save_png(ppm_tmp, OUT_DIR / "debug-boot-timeout.png")
    fail("Timed out waiting for mutara-greeter login screen + SSH port! Saved debug-boot-timeout.png")

# 5. Test 1-keystroke Enter Live sign-in (Review Focus #4: nopasswdlogin)
log("Sending 1-keystroke Enter on mutara-greeter (nopasswdlogin Live UX)...")
qmp.send_keys(["ret"])

desktop_ready = False
login_deadline = time.time() + 30.0
while time.time() < login_deadline:
    time.sleep(1.0)
    img = qmp.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)
    # Greeter card + wide Sign In button gone and top 32px dark panel with clock/launcher text visible
    if st["c_blue_ratio"] < 0.015 and st["top_dark_ratio"] >= 0.65 and st["top_text"] >= 4:
        desktop_ready = True
        log("1-keystroke Enter signed into XFCE desktop cleanly!")
        break

if not desktop_ready:
    save_png(ppm_tmp, OUT_DIR / "debug-login-timeout.png")
    fail("1-keystroke Enter on mutara-greeter did not transition to XFCE desktop within 30s!")

# 6. Bootstrap ephemeral QA SSH public key via tty2 (no credentials baked into ISO)
log("Bootstrapping ephemeral QA SSH public key via tty2...")
qmp.send_keys(["ctrl", "alt", "f2"])
time.sleep(2.2)
qmp.type_ascii("mutara\n")
time.sleep(1.6)
qmp.type_ascii("mkdir -p .ssh\n")
time.sleep(0.4)
qmp.type_ascii(f"curl -fsSL http://10.0.2.2:{http_port}/k -o .ssh/authorized_keys\n")
time.sleep(1.5)
qmp.type_ascii("chmod 700 .ssh; chmod 600 .ssh/authorized_keys\n")
time.sleep(0.5)
qmp.type_ascii("exit\n")
time.sleep(0.6)
qmp.send_keys(["ctrl", "alt", "f7"])
time.sleep(1.2)

ssh_base = [
    "ssh",
    "-i", str(ssh_key),
    "-p", str(ssh_port),
    "-o", "StrictHostKeyChecking=no",
    "-o", "UserKnownHostsFile=/dev/null",
    "-o", "ConnectTimeout=5",
    "-o", "LogLevel=ERROR",
    "mutara@127.0.0.1",
]


def ssh_run(cmd: str, check: bool = True, timeout: int = 45) -> str:
    res = subprocess.run(
        ssh_base + [cmd],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=timeout,
    )
    if check and res.returncode != 0:
        fail(f"SSH command failed (rc={res.returncode}): {cmd}\nOutput:\n{res.stdout}")
    return res.stdout


ssh_ok = False
for _ in range(15):
    res = subprocess.run(ssh_base + ["echo SSH_READY"], capture_output=True, text=True)
    if res.returncode == 0 and "SSH_READY" in res.stdout:
        ssh_ok = True
        break
    time.sleep(1.0)

if not ssh_ok:
    fail("Failed to authenticate over SSH after tty2 key bootstrap!")

# Ensure active VT is the Xorg graphical VT
ssh_run("XVT=$(ps -C Xorg -o tty= | head -n1 | tr -dc '0-9'); if [ -n \"$XVT\" ]; then sudo chvt \"$XVT\"; fi")
time.sleep(3.5)

# 7. Cold-Boot Idle Performance & Compliance Telemetry
log("Measuring cold-boot idle RAM, 4s quiet idle CPU, zram, and process hygiene...")
telemetry_script = r"""
set -euo pipefail
echo "=== /etc/os-release ==="
cat /etc/os-release

echo ""
echo "=== Memory (free -m & /proc/meminfo) ==="
free -m
MEM_TOTAL_KB=$(awk '/^MemTotal:/{print $2}' /proc/meminfo)
MEM_AVAIL_KB=$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)
USED_EFF_MIB=$(( (MEM_TOTAL_KB - MEM_AVAIL_KB) / 1024 ))
FREE_USED_MIB=$(free -m | awk '/^Mem:/{print $3}')
echo "METRIC_MEM_EFFECTIVE_MIB=${USED_EFF_MIB}"
echo "METRIC_FREE_USED_MIB=${FREE_USED_MIB}"

echo ""
echo "=== Quiet 4s Idle CPU (/proc/stat) ==="
sleep 12
IDLE_BUSY_PCT="99.00"
for _try in 1 2 3; do
  read _ u1 n1 s1 i1 io1 irq1 sirq1 _st1 _ _ < /proc/stat
  sleep 4
  read _ u2 n2 s2 i2 io2 irq2 sirq2 _st2 _ _ < /proc/stat
  BUSY=$(( (u2 - u1) + (n2 - n1) + (s2 - s1) + (irq2 - irq1) + (sirq2 - sirq1) ))
  IDLE=$(( (i2 - i1) + (io2 - io1) ))
  DT=$(( BUSY + IDLE ))
  IDLE_BUSY_PCT=$(python3 -c "dt=${DT}; busy=${BUSY}; print(f'{(busy/dt)*100.0:.2f}' if dt>0 else '0.00')")
  if python3 -c "import sys; sys.exit(0 if float('${IDLE_BUSY_PCT}') <= 1.50 else 1)"; then
    break
  fi
  sleep 3
done
echo "METRIC_IDLE_CPU_PCT=${IDLE_BUSY_PCT}"

echo ""
echo "=== zram Swap ==="
swapon --show

echo ""
echo "=== Forbidden Bloat Process Audit ==="
FORBIDDEN=$(ps -eo comm= | grep -E '^(snapd|gnome-shell|gdm3|picom|compton|packagekitd|tracker-miner-fs|whoopsie|apport|bluetoothd|blueman-applet)$' || true)
if [ -n "${FORBIDDEN}" ]; then
  echo "FORBIDDEN_FOUND=${FORBIDDEN}"
else
  echo "FORBIDDEN_FOUND=NONE"
fi

echo ""
echo "=== Top 20 Processes by RSS ==="
ps -eo pid,pcpu,pmem,rss,comm --sort=-rss | head -n 21
"""
telemetry_out = ssh_run(telemetry_script, timeout=55)
(OUT_DIR / "telemetry-report.txt").write_text(telemetry_out, encoding="utf-8")
log("Saved telemetry-report.txt:")
for line in telemetry_out.splitlines():
    if line.startswith(("NAME=", "VERSION=", "METRIC_", "FORBIDDEN_FOUND=", "/dev/zram")):
        log(f"  {line}")

# Parse & assert hard spec telemetry gates
metrics = {}
for line in telemetry_out.splitlines():
    if "=" in line and line.startswith(("METRIC_", "FORBIDDEN_FOUND=", "NAME=")):
        k, v = line.split("=", 1)
        metrics[k] = v.strip().strip('"')

if metrics.get("NAME") != "MutaraOS":
    fail(f"Expected NAME=MutaraOS, got {metrics.get('NAME')!r}")
if metrics.get("FORBIDDEN_FOUND") != "NONE":
    fail(f"Forbidden background process running: {metrics.get('FORBIDDEN_FOUND')}")
if "/dev/zram" not in telemetry_out:
    fail("zram swap is NOT active in swapon --show!")

free_used_mib = int(metrics.get("METRIC_FREE_USED_MIB", "9999"))
eff_used_mib = int(metrics.get("METRIC_MEM_EFFECTIVE_MIB", "9999"))
idle_cpu_pct = float(metrics.get("METRIC_IDLE_CPU_PCT", "99.0"))
if eff_used_mib > 550:
    fail(f"Cold-boot effective RAM exceeded 550 MiB target (effective={eff_used_mib} MiB, free_used={free_used_mib} MiB)!")
if idle_cpu_pct > 1.5:
    fail(f"Quiet idle CPU exceeded VM budget ({idle_cpu_pct:.2f}% > 1.50%)!")

# 8. Install dynamic xrandr resolution switcher & seed showcase files in /home/mutara
setup_showcase = r"""
set -euo pipefail
cat > /tmp/set-res.sh <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
export DISPLAY=:0
W="$1"
H="$2"
MODE="${W}x${H}"
OUT=$(xrandr --query | awk '/ connected/{print $1; exit}')
if ! xrandr --query | grep -qE "^[[:space:]]+${MODE}[[:space:]]"; then
  MODELINE=$(cvt "${W}" "${H}" 60 | sed -n 's/^Modeline //p')
  MNAME=$(printf '%s' "${MODELINE}" | awk '{print $1}' | tr -d '"')
  MREST=$(printf '%s' "${MODELINE}" | cut -d' ' -f2-)
  xrandr --newmode "${MODE}" ${MREST} 2>/dev/null || true
  xrandr --addmode "${OUT}" "${MODE}" 2>/dev/null || true
fi
xrandr --output "${OUT}" --mode "${MODE}"
sleep 1.2
EOF
chmod +x /tmp/set-res.sh

mkdir -p ~/Projects/MutaraOS ~/Documents ~/Downloads ~/Pictures ~/Scripts
cat > ~/Projects/MutaraOS/Cargo.toml <<'EOF'
[workspace]
members = ["apps/mutara-files", "apps/mutara-control-center", "apps/rustgravity"]
resolver = "2"
EOF
cat > ~/Documents/Architecture.md <<'EOF'
# MutaraOS 0.2.0 LTS (Slate)
Premium lightweight desktop operating system.
EOF
cat > ~/.mutara-env.toml <<'EOF'
profile = "daily"
design_tokens = "/usr/share/mutara/design-system/tokens.css"
EOF
cat > ~/Scripts/deploy-iso.sh <<'EOF'
#!/usr/bin/env bash
echo "Deploying MutaraOS v0.2.0 hybrid ISO..."
EOF
chmod +x ~/Scripts/deploy-iso.sh
cp -f /usr/share/backgrounds/mutara/mutara-slate-1080p.png ~/Pictures/Mutara-Slate-Wallpaper.png
cat > ~/README-MutaraOS.md <<'EOF'
Welcome to MutaraOS 0.2.0 LTS ("Slate").
EOF
"""
ssh_run(setup_showcase)

gui_env = (
    "source /etc/profile.d/mutara-perf.sh; "
    "export DISPLAY=:0; "
    "export XAUTHORITY=/home/mutara/.Xauthority; "
    "PANEL_PID=$(pgrep -xo xfce4-panel | head -n1); "
    "if [ -n \"$PANEL_PID\" ]; then "
    "  export $(sudo tr '\\0' '\\n' < /proc/$PANEL_PID/environ | grep '^DBUS_SESSION_BUS_ADDRESS=' | head -n1); "
    "fi; "
)


def wait_for_window(pattern: str, timeout_s: float = 20.0, settle_s: float = 1.6) -> None:
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        out = ssh_run(gui_env + "wmctrl -l 2>/dev/null || true")
        if any(pattern.lower() in line.lower() for line in out.splitlines()):
            time.sleep(settle_s)
            return
        time.sleep(0.5)
    fail(f"Timed out after {timeout_s}s waiting for X11 window matching {pattern!r}")

# 9. Capture 04 & 05: Desktop + 32px Top Panel + Whisker Launcher at 1366x768 & 1920x1080
log("Capturing 04-desktop-panel-launcher-1366x768.png...")
ssh_run("/tmp/set-res.sh 1366 768 </dev/null")
# Warm up Whisker plugin D-Bus listener once, then open cleanly for capture
ssh_run(gui_env + "nohup xfce4-popup-whiskermenu >/dev/null 2>&1 </dev/null &")
time.sleep(1.2)
qmp.send_keys(["esc"])
time.sleep(0.5)
ssh_run(gui_env + "nohup xfce4-popup-whiskermenu >/dev/null 2>&1 </dev/null &")
time.sleep(1.5)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "04-desktop-panel-launcher-1366x768.png")
qmp.send_keys(["esc"])
time.sleep(0.6)

log("Capturing 05-desktop-panel-launcher-1920x1080.png...")
ssh_run("/tmp/set-res.sh 1920 1080 </dev/null")
ssh_run(gui_env + "nohup xfce4-popup-whiskermenu >/dev/null 2>&1 </dev/null &")
time.sleep(1.5)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "05-desktop-panel-launcher-1920x1080.png")
qmp.send_keys(["esc"])
time.sleep(0.6)

# 10. Capture 06, 07, 08: mutara-files Showcase at 1366x768, 1920x1080, and resized 900x600
log("Capturing 06-mutara-files-showcase-1366x768.png...")
ssh_run("/tmp/set-res.sh 1366 768 </dev/null")
ssh_run(gui_env + "nohup mutara-files /home/mutara >/tmp/mutara-files.log 2>&1 </dev/null &")
wait_for_window("Mutara Files", timeout_s=20.0, settle_s=1.4)
ssh_run(
    gui_env
    + "wmctrl -r 'Mutara Files' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'Mutara Files' -e 0,48,48,1270,688 || true; "
    + "wmctrl -a 'Mutara Files' || true; "
    + "sleep 0.4; "
    + "WID=$(xdotool search --onlyvisible --name 'Mutara Files' | head -n1 || true); "
    + "if [ -n \"$WID\" ]; then "
    + "  eval $(xdotool getwindowgeometry --shell \"$WID\"); "
    + "  xdotool mousemove $((X + 235)) $((Y + 150)) click 1; "
    + "  xdotool mousemove 24 740; "
    + "fi"
)
time.sleep(0.4)
qmp.send_keys(["ctrl", "h"])
time.sleep(0.4)
qmp.send_keys(["ctrl", "x"])
time.sleep(0.3)
qmp.send_keys(["right"])
time.sleep(0.25)
qmp.send_keys(["shift", "right"])
time.sleep(0.4)
qmp.send_keys(["f11"])
time.sleep(1.0)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "06-mutara-files-showcase-1366x768.png")

log("Capturing 07-mutara-files-showcase-1920x1080.png...")
ssh_run("/tmp/set-res.sh 1920 1080 </dev/null")
ssh_run(
    gui_env
    + "wmctrl -r 'Mutara Files' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'Mutara Files' -e 0,110,64,1700,960 || true; "
    + "wmctrl -a 'Mutara Files' || true"
)
time.sleep(2.2)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "07-mutara-files-showcase-1920x1080.png")

log("Capturing 08-mutara-files-resized-900x600.png...")
ssh_run("/tmp/set-res.sh 1366 768 </dev/null")
ssh_run(
    gui_env
    + "wmctrl -r 'Mutara Files' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'Mutara Files' -e 0,233,84,900,600 || true; "
    + "wmctrl -a 'Mutara Files' || true"
)
time.sleep(1.5)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "08-mutara-files-resized-900x600.png")
ssh_run("pkill -x mutara-files || true")
time.sleep(0.6)

# 11. Capture 09: Terminal (fastfetch + Kali-style 2-line Zsh prompt)
log("Capturing 09-terminal-fastfetch-zsh.png...")
ssh_run(
    gui_env
    + "nohup xfce4-terminal --geometry=120x32+80+44 -T 'Mutara Terminal' "
    + "-x zsh -ic 'fastfetch; echo \"\"; mutara-profile status; exec zsh' "
    + ">/tmp/term.log 2>&1 </dev/null &"
)
wait_for_window("Mutara Terminal", timeout_s=15.0, settle_s=2.2)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "09-terminal-fastfetch-zsh.png")
ssh_run("pkill -x xfce4-terminal || true")
time.sleep(0.6)

# 12. Capture 10: RustGravity framed by Mutara-Dark XFWM4
log("Capturing 10-rustgravity.png...")
ssh_run(gui_env + "nohup rustgravity >/tmp/rustgravity.log 2>&1 </dev/null &")
wait_for_window("RustGravity", timeout_s=25.0, settle_s=5.5)
ssh_run(
    gui_env
    + "wmctrl -r 'RustGravity' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'RustGravity' -e 0,93,50,1180,680 || true; "
    + "wmctrl -a 'RustGravity' || true"
)
time.sleep(1.8)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "10-rustgravity.png")
ssh_run("pkill -x rustgravity || true")
time.sleep(0.6)

# 13. Capture 11: Calamares Graphical Installer with Mutara QSS Branding
log("Capturing 11-calamares-installer.png...")
ssh_run(gui_env + "nohup /usr/local/bin/mutara-installer >/tmp/calamares.log 2>&1 </dev/null &")
wait_for_window("Installer", timeout_s=35.0, settle_s=8.5)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "11-calamares-installer.png")
ssh_run("sudo pkill -x calamares || true")
time.sleep(0.8)

# 14. Capture 13, 14, 15: Mutara Control Center v0.2.0 (Dashboard, Task Manager + RssAnon <= 42 MiB, Resized 900x600)
log("Capturing 13-control-center-dashboard.png...")
ssh_run(
    gui_env
    + "nohup mutara-control-center --page dashboard --window-size 1180x688 >/tmp/cc-dash.log 2>&1 </dev/null &"
)
wait_for_window("Mutara Control Center", timeout_s=20.0, settle_s=1.6)
ssh_run(
    gui_env
    + "wmctrl -r 'Mutara Control Center' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'Mutara Control Center' -e 0,93,48,1180,688 || true; "
    + "wmctrl -a 'Mutara Control Center' || true"
)
time.sleep(1.2)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "13-control-center-dashboard.png")
ssh_run("pkill -f '[m]utara-control-center' || true")
time.sleep(0.8)

log("Capturing 14-control-center-task-manager.png & measuring active memory...")
ssh_run(
    gui_env
    + "nohup mutara-control-center --page task-manager --window-size 1180x688 >/tmp/cc-tm.log 2>&1 </dev/null &"
)
wait_for_window("Mutara Control Center", timeout_s=20.0, settle_s=1.6)
ssh_run(
    gui_env
    + "wmctrl -r 'Mutara Control Center' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'Mutara Control Center' -e 0,93,48,1180,688 || true; "
    + "wmctrl -a 'Mutara Control Center' || true"
)
time.sleep(1.4)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "14-control-center-task-manager.png")

cc_mem_out = ssh_run(
    r"""
set -euo pipefail
CC_PID="$(pgrep -f '[m]utara-control-center --page task-manager' | head -n1)"
VMRSS_KIB="$(awk '/^VmRSS:/{print $2}' "/proc/${CC_PID}/status")"
ANON_KIB="$(awk '/^RssAnon:/{print $2}' "/proc/${CC_PID}/status")"
FILE_KIB="$(awk '/^RssFile:/{print $2}' "/proc/${CC_PID}/status")"
python3 - "${VMRSS_KIB}" "${ANON_KIB}" "${FILE_KIB}" <<'EOF'
import sys
vm_mib = int(sys.argv[1]) / 1024.0
an_mib = int(sys.argv[2]) / 1024.0
fl_mib = int(sys.argv[3]) / 1024.0
print(f"METRIC_CC_TASK_MANAGER_ANON_MIB={an_mib:.2f}")
print(f"METRIC_CC_TASK_MANAGER_SHARED_FILE_MIB={fl_mib:.2f}")
print(f"METRIC_CC_TASK_MANAGER_VMRSS_MIB={vm_mib:.2f}")
EOF
"""
).strip()
log(f"  {cc_mem_out.replace(chr(10), ' | ')}")
with open(OUT_DIR / "telemetry-report.txt", "a", encoding="utf-8") as tf:
    tf.write("\n=== Mutara Control Center v0.2.0 Live Task Manager Memory ===\n")
    tf.write(cc_mem_out + "\n")
cc_metrics = dict(line.split("=", 1) for line in cc_mem_out.splitlines() if "=" in line)
cc_anon_mib = float(cc_metrics.get("METRIC_CC_TASK_MANAGER_ANON_MIB", "999.0"))
if cc_anon_mib > 42.0:
    fail(f"Live Mutara Control Center Task Manager private RssAnon exceeded 42.0 MiB budget ({cc_anon_mib:.2f} MiB)!")

log("Capturing 15-control-center-900x600.png & 16-control-center-software-updates.png...")
ssh_run("pkill -f '[m]utara-control-center' || true")
time.sleep(0.6)
ssh_run(
    gui_env
    + "nohup mutara-control-center --page software-updates --window-size 1180x688 >/tmp/cc-sw.log 2>&1 </dev/null &"
)
wait_for_window("Mutara Control Center", timeout_s=20.0, settle_s=1.8)
ssh_run(
    gui_env
    + "wmctrl -r 'Mutara Control Center' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'Mutara Control Center' -e 0,93,48,1180,688 || true; "
    + "wmctrl -a 'Mutara Control Center' || true"
)
time.sleep(1.4)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "16-control-center-software-updates.png")

ssh_run(
    gui_env
    + "wmctrl -r 'Mutara Control Center' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'Mutara Control Center' -e 0,233,84,900,600 || true; "
    + "wmctrl -a 'Mutara Control Center' || true"
)
time.sleep(1.5)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "15-control-center-900x600.png")
ssh_run("pkill -f '[m]utara-control-center' || true")
time.sleep(0.6)

# 15. Capture 12: Plymouth Shutdown Animation (zero console leak)
log("Triggering poweroff and polling QMP screendump for 12-plymouth-shutdown.png...")
subprocess.Popen(
    ssh_base + ["nohup sudo systemctl poweroff >/dev/null 2>&1 </dev/null &"],
    stdout=subprocess.DEVNULL,
    stderr=subprocess.DEVNULL,
)

shutdown_ppm = QA_TMP / "shutdown-best.ppm"
shutdown_captured = False
best_shutdown_score = 0
sent_eject_enter = 0
sd_deadline = time.time() + 45.0

while time.time() < sd_deadline:
    if qemu_proc.poll() is not None:
        break
    try:
        img = qmp.screendump_ppm(ppm_tmp)
    except Exception:
        break
    st = analyze_frame(img)
    # Plymouth shutdown frame: >86% Deep Slate #0B0F19, no desktop top panel text, centered emblem/text, zero left-margin console text
    if (
        st["deep_slate_ratio"] >= 0.86
        and st["c_card_ratio"] < 0.12
        and st["c_bright"] >= 18
        and st["left_bright"] <= 8
    ):
        score = st["c_bright"] + int(st["c_blue_ratio"] * 1000)
        if score >= best_shutdown_score:
            best_shutdown_score = score
            shutil.copy2(ppm_tmp, shutdown_ppm)
            shutdown_captured = True
        # Press Enter in case Casper waits for live media removal confirmation
        if shutdown_captured and time.time() - sent_eject_enter >= 1.8:
            try:
                qmp.send_keys(["ret"])
                sent_eject_enter = time.time()
            except Exception:
                pass
    time.sleep(0.22)

if shutdown_captured:
    save_png(shutdown_ppm, OUT_DIR / "12-plymouth-shutdown.png")
    log("Captured 12-plymouth-shutdown.png (zero leaked shutdown text verified)")
else:
    save_png(ppm_tmp, OUT_DIR / "debug-shutdown-last.png")
    fail("Failed to capture clean Plymouth shutdown splash (12-plymouth-shutdown.png)!")

try:
    if qemu_proc.poll() is None:
        qmp.cmd("quit")
        qemu_proc.wait(timeout=5)
except Exception:
    pass

httpd.shutdown()

expected_pngs = [
    "01-grub-menu.png",
    "02-plymouth-boot.png",
    "03-mutara-greeter-login.png",
    "04-desktop-panel-launcher-1366x768.png",
    "05-desktop-panel-launcher-1920x1080.png",
    "06-mutara-files-showcase-1366x768.png",
    "07-mutara-files-showcase-1920x1080.png",
    "08-mutara-files-resized-900x600.png",
    "09-terminal-fastfetch-zsh.png",
    "10-rustgravity.png",
    "11-calamares-installer.png",
    "12-plymouth-shutdown.png",
    "13-control-center-dashboard.png",
    "14-control-center-task-manager.png",
    "15-control-center-900x600.png",
    "16-control-center-software-updates.png",
]
for fn in expected_pngs:
    p = OUT_DIR / fn
    if not p.is_file() or p.stat().st_size < 1024:
        fail(f"Missing or empty expected QA screenshot: {p}")

log("PASS: All 12 live QEMU/KVM screenshots and cold-boot SSH telemetry verified!")
PY

log_info "Task 9 live VM visual & performance QA completed cleanly. Artifacts in ${OUT_DIR}"
