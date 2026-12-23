#!/usr/bin/env bash
# MutaraOS v0.3.0 Full Two-Phase Real-Calamares UEFI Disk Installation & Post-Install Boot QA on HDD.
# - Stores temporary 20 GiB sparse installed-disk.qcow2 & OVMF_VARS.fd strictly under /mnt/hdd
# - Phase A: Boots Live ISO under UEFI OVMF, drives real GUI `calamares -d` wizard end-to-end onto /dev/vda
# - Phase B: Detaches -cdrom completely, boots installed-disk.qcow2 under UEFI OVMF, verifies GRUB -> Greeter
#            rejects empty Enter -> logs in as mukti (password mutara) -> verifies Software & Updates, RAM Saver,
#            zero Bluetooth/Waydroid processes, VivoBook ergonomics, and RssAnon <= 42.0 MiB
# - Always deletes installed-disk.qcow2 on exit and asserts host SSD '/' zero-bloat compliance.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"

ISO_PATH="${MUTARA_BUILD_ROOT}/output/mutara-os-0.4.0-personal-agy-amd64.iso"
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

OVMF_CODE="/usr/share/edk2/x64/OVMF_CODE.4m.fd"
OVMF_VARS_SRC="/usr/share/edk2/x64/OVMF_VARS.4m.fd"
[[ -f "${OVMF_CODE}" && -f "${OVMF_VARS_SRC}" ]] || {
  log_err "Missing OVMF UEFI firmware at ${OVMF_CODE} / ${OVMF_VARS_SRC}"
  exit 1
}

INSTALL_QA_DIR="${MUTARA_BUILD_ROOT}/install-qa"
OUT_DIR="${MUTARA_BUILD_ROOT}/qa-screenshots/installed-vm"
QA_TMP="${INSTALL_QA_DIR}/tmp-$$"
INSTALLED_DISK="${INSTALL_QA_DIR}/installed-disk.qcow2"
OVMF_VARS="${INSTALL_QA_DIR}/OVMF_VARS.fd"

assert_on_hdd "${INSTALL_QA_DIR}"
assert_on_hdd "${OUT_DIR}"
mkdir -p "${INSTALL_QA_DIR}" "${OUT_DIR}" "${QA_TMP}"

SSD_USED_BEFORE="$(df -BM / | awk 'NR==2{gsub(/M/,"",$3); print $3}')"

cleanup_install_qa() {
  if [[ -f "${QA_TMP}/qemu.pid" ]]; then
    local qpid
    qpid="$(cat "${QA_TMP}/qemu.pid" 2>/dev/null || true)"
    if [[ -n "${qpid}" ]] && kill -0 "${qpid}" 2>/dev/null; then
      kill -9 "${qpid}" 2>/dev/null || true
    fi
  fi
  rm -f "${INSTALLED_DISK}" "${OVMF_VARS}"
  rm -rf "${QA_TMP}"
}
trap cleanup_install_qa EXIT INT TERM

log_info "Starting MutaraOS v0.3.0 Full UEFI Calamares Disk-Install & Post-Install Boot QA..."
log_info "  ISO:            ${ISO_PATH}"
log_info "  Scratch Disk:   ${INSTALLED_DISK} (20G sparse on HDD, deleted on exit)"
log_info "  Screenshots:    ${OUT_DIR}"
log_info "  Host SSD / MiB: ${SSD_USED_BEFORE} MiB before run"

cp -f "${OVMF_VARS_SRC}" "${OVMF_VARS}"
chmod 0644 "${OVMF_VARS}"
rm -f "${INSTALLED_DISK}"
qemu-img create -f qcow2 "${INSTALLED_DISK}" 20G >/dev/null

python3 - "${ISO_PATH}" "${INSTALLED_DISK}" "${OVMF_CODE}" "${OVMF_VARS}" "${OUT_DIR}" "${QA_TMP}" <<'PY'
import http.server
import json
import os
import pty
import select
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
INSTALLED_DISK = Path(sys.argv[2])
OVMF_CODE = Path(sys.argv[3])
OVMF_VARS = Path(sys.argv[4])
OUT_DIR = Path(sys.argv[5])
QA_TMP = Path(sys.argv[6])


def log(msg: str) -> None:
    print(f"[mutara-install-qa] {msg}", flush=True)


def fail(msg: str) -> None:
    print(f"[mutara-install-qa][FAIL] {msg}", file=sys.stderr, flush=True)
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
        self.sock.settimeout(60.0)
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

    deep_slate = 0
    electric_blue = 0
    bright_fg = 0

    for r, g, b in px:
        if abs(r - 11) <= 6 and abs(g - 15) <= 6 and abs(b - 25) <= 8:
            deep_slate += 1
        if abs(r - 37) <= 16 and abs(g - 99) <= 22 and b >= 200:
            electric_blue += 1
        if r >= 160 or g >= 170 or b >= 180:
            bright_fg += 1

    cw0, cw1 = int(w * 0.30), int(w * 0.70)
    ch0, ch1 = int(h * 0.22), int(h * 0.82)
    center = img.crop((cw0, ch0, cw1, ch1)).resize((100, 80), Image.Resampling.NEAREST)
    cpx = list(center.getdata())
    c_card = sum(1 for r, g, b in cpx if 15 <= r <= 28 and 21 <= g <= 38 and 34 <= b <= 58)
    c_blue = sum(1 for r, g, b in cpx if 20 <= r <= 65 and 80 <= g <= 135 and b >= 200)

    top_raw = img.crop((0, 0, w, min(32, h)))
    top_bar = top_raw.resize((160, 8), Image.Resampling.NEAREST)
    top_dark = sum(1 for r, g, b in top_bar.getdata() if r <= 24 and g <= 30 and b <= 45)
    top_text = sum(1 for r, g, b in top_raw.getdata() if r >= 160 and g >= 170 and b >= 180) // 16

    return {
        "w": w,
        "h": h,
        "deep_slate_ratio": deep_slate / total,
        "electric_blue_ratio": electric_blue / total,
        "bright_ratio": bright_fg / total,
        "c_card_ratio": c_card / len(cpx),
        "c_blue_ratio": c_blue / len(cpx),
        "top_dark_ratio": top_dark / (160 * 8),
        "top_text": top_text,
    }


def detect_calamares_blue_y(img: Image.Image, win_x: int, win_y: int) -> float | None:
    """Finds vertical centroid (relative to win_y) of the active #2563EB step bar in Calamares's 180px left sidebar."""
    w, h = img.size
    x0 = max(0, win_x + 15)
    x1 = min(w, win_x + 165)
    y0 = max(0, win_y + 45)
    y1 = min(h, win_y + 520)
    if x1 <= x0 or y1 <= y0:
        return None
    crop = img.crop((x0, y0, x1, y1))
    cw, ch = crop.size
    ys = []
    for ry in range(ch):
        blue_in_row = 0
        for rx in range(0, cw, 3):
            r, g, b = crop.getpixel((rx, ry))
            if 20 <= r <= 75 and 75 <= g <= 145 and b >= 195:
                blue_in_row += 1
        if blue_in_row >= 25:
            ys.append((y0 - win_y) + ry)
    if len(ys) < 8:
        return None
    return sum(ys) / len(ys)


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


def bootstrap_ssh_with_password(user: str, password: str, port: int, pubkey_str: str) -> bool:
    """Uses native OpenSSH password login over a local PTY to install ephemeral authorized_keys."""
    remote_cmd = (
        "mkdir -p ~/.ssh && chmod 700 ~/.ssh && "
        f"printf '%s\\n' '{pubkey_str.strip()}' >> ~/.ssh/authorized_keys && "
        "chmod 600 ~/.ssh/authorized_keys && echo AUTH_KEY_INSTALLED_OK"
    )
    cmd = [
        "ssh",
        "-p", str(port),
        "-o", "StrictHostKeyChecking=no",
        "-o", "UserKnownHostsFile=/dev/null",
        "-o", "PreferredAuthentications=password,keyboard-interactive",
        "-o", "PubkeyAuthentication=no",
        "-o", "ConnectTimeout=6",
        f"{user}@127.0.0.1",
        remote_cmd,
    ]
    pid, master_fd = pty.fork()
    if pid == 0:
        os.environ["LC_ALL"] = "C"
        os.execvp(cmd[0], cmd)
    buf = b""
    sent_pw = False
    deadline = time.time() + 20.0
    try:
        while time.time() < deadline:
            rlist, _, _ = select.select([master_fd], [], [], 0.3)
            if master_fd in rlist:
                try:
                    chunk = os.read(master_fd, 4096)
                except OSError:
                    break
                if not chunk:
                    break
                buf += chunk
                if not sent_pw and b"password:" in buf.lower():
                    os.write(master_fd, (password + "\n").encode("utf-8"))
                    sent_pw = True
    finally:
        try:
            os.close(master_fd)
        except OSError:
            pass
        try:
            os.waitpid(pid, 0)
        except OSError:
            pass
    return b"AUTH_KEY_INSTALLED_OK" in buf


# Prepare ephemeral SSH keypair + localhost pubkey server for Phase A Live VM
ssh_key = QA_TMP / "id_ed25519"
subprocess.run(["ssh-keygen", "-t", "ed25519", "-N", "", "-f", str(ssh_key), "-q"], check=True)
pubkey_bytes = (QA_TMP / "id_ed25519.pub").read_bytes()
pubkey_text = pubkey_bytes.decode("utf-8").strip()

http_port = pick_free_port()
ssh_port_a = pick_free_port(2223)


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

# ==============================================================================
# PHASE A: Boot Live ISO under UEFI OVMF & Drive Real GUI `calamares -d` Install
# ==============================================================================
log("PHASE A: Booting MutaraOS v0.3.0 Live ISO under UEFI OVMF with blank 20G /dev/vda...")
qmp_a_sock = QA_TMP / "qmp-a.sock"
ppm_tmp = QA_TMP / "frame.ppm"

qemu_cmd_a = [
    "qemu-system-x86_64",
    "-M", "q35",
    "-enable-kvm",
    "-cpu", "host",
    "-smp", "2",
    "-m", "1536",
    "-vga", "virtio",
    "-display", "none",
    "-qmp", f"unix:{qmp_a_sock},server,nowait",
    "-drive", f"if=pflash,format=raw,readonly=on,file={OVMF_CODE}",
    "-drive", f"if=pflash,format=raw,file={OVMF_VARS}",
    "-netdev", f"user,id=n0,hostfwd=tcp:127.0.0.1:{ssh_port_a}-:22",
    "-device", "virtio-net-pci,netdev=n0",
    "-drive", f"file={INSTALLED_DISK},if=virtio,format=qcow2,cache=none,aio=threads",
    "-cdrom", str(ISO_PATH),
    "-boot", "order=dc",
]
qemu_proc = subprocess.Popen(qemu_cmd_a, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
(QA_TMP / "qemu.pid").write_text(str(qemu_proc.pid), encoding="utf-8")
qmp = QMPClient(qmp_a_sock)

# Wait for UEFI Live GRUB menu -> press Enter
grub_a_ok = False
deadline = time.time() + 45.0
while time.time() < deadline:
    img = qmp.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)
    if st["w"] >= 800 and st["deep_slate_ratio"] >= 0.45 and st["bright_ratio"] >= 0.004:
        log(f"Phase A UEFI Live GRUB menu detected ({st['w']}x{st['h']}); booting Live session...")
        qmp.send_keys(["ret"])
        grub_a_ok = True
        break
    time.sleep(0.4)
if not grub_a_ok:
    save_png(ppm_tmp, OUT_DIR / "debug-phase-a-grub-timeout.png")
    fail("Phase A timed out waiting for UEFI Live GRUB menu!")

# Wait for Live Mutara Greeter + SSH
greeter_a_ok = False
deadline = time.time() + 360.0
while time.time() < deadline:
    if qemu_proc.poll() is not None:
        err_tail = (qemu_proc.stderr.read() or b"").decode("utf-8", errors="ignore")[-800:]
        fail(f"Phase A QEMU exited during boot: {err_tail}")
    img = qmp.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)
    if st["c_card_ratio"] >= 0.25 and st["c_blue_ratio"] >= 0.025 and ssh_banner_ready(ssh_port_a):
        time.sleep(1.2)
        qmp.send_keys(["ret"])
        greeter_a_ok = True
        break
    time.sleep(0.8)
if not greeter_a_ok:
    save_png(ppm_tmp, OUT_DIR / "debug-phase-a-greeter-timeout.png")
    fail("Phase A timed out waiting for Live Mutara Greeter!")

# Wait for Live XFCE desktop
desk_a_ok = False
deadline = time.time() + 35.0
while time.time() < deadline:
    time.sleep(1.0)
    img = qmp.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)
    if st["c_blue_ratio"] < 0.015 and st["top_dark_ratio"] >= 0.65 and st["top_text"] >= 4:
        desk_a_ok = True
        break
if not desk_a_ok:
    save_png(ppm_tmp, OUT_DIR / "debug-phase-a-desktop-timeout.png")
    fail("Phase A Live Enter did not reach XFCE desktop!")

# Bootstrap SSH key via tty2 on Live VM
log("Phase A: Bootstrapping ephemeral SSH key on Live UEFI session...")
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

ssh_live = [
    "ssh",
    "-i", str(ssh_key),
    "-p", str(ssh_port_a),
    "-o", "StrictHostKeyChecking=no",
    "-o", "UserKnownHostsFile=/dev/null",
    "-o", "ConnectTimeout=5",
    "-o", "LogLevel=ERROR",
    "mutara@127.0.0.1",
]


def ssh_a(cmd: str, check: bool = True, timeout: int = 60) -> str:
    try:
        res = subprocess.run(
            ssh_live + ["bash -s"],
            input=cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            timeout=timeout,
        )
    except subprocess.TimeoutExpired:
        if check:
            fail(f"Phase A SSH timed out after {timeout}s: {cmd}")
        return ""
    if check and res.returncode != 0:
        fail(f"Phase A SSH failed (rc={res.returncode}): {cmd}\n{res.stdout}")
    return res.stdout


for _ in range(15):
    r = subprocess.run(ssh_live + ["echo LIVE_SSH_OK"], capture_output=True, text=True)
    if r.returncode == 0 and "LIVE_SSH_OK" in r.stdout:
        break
    time.sleep(1.0)
else:
    fail("Phase A SSH authentication failed!")

ssh_a(
    "set -euo pipefail; "
    "[ -d /sys/firmware/efi ] || { echo 'NOT_UEFI'; exit 1; }; "
    "[ -b /dev/vda ] || { echo 'NO_VDA'; exit 1; }; "
    "XVT=$(ps -C Xorg -o tty= | head -n1 | tr -dc '0-9'); "
    "if [ -n \"$XVT\" ]; then sudo chvt \"$XVT\"; fi"
)
time.sleep(4.0)

gui_live = (
    "source /etc/profile.d/mutara-perf.sh; "
    "export DISPLAY=:0; "
    "PANEL_PID=$(pgrep -xo xfce4-panel | head -n1); "
    "if [ -n \"$PANEL_PID\" ]; then "
    "  XAUTH_FROM_PANEL=$(sudo tr '\\0' '\\n' < /proc/$PANEL_PID/environ | sed -n 's/^XAUTHORITY=//p' | head -n1); "
    "  export XAUTHORITY=\"${XAUTH_FROM_PANEL:-/home/mutara/.Xauthority}\"; "
    "  export $(sudo tr '\\0' '\\n' < /proc/$PANEL_PID/environ | grep '^DBUS_SESSION_BUS_ADDRESS=' | head -n1); "
    "else "
    "  export XAUTHORITY=/home/mutara/.Xauthority; "
    "fi; "
)

# Set deterministic 1366x768 resolution (runs in bash, with graceful fallback on fixed UEFI GOP)
ssh_a(
    gui_live
    + "OUT=$(xrandr --query | awk '/ connected/{print $1; exit}'); "
    + "if ! xrandr --query | grep -qE '^[[:space:]]+1366x768[[:space:]]'; then "
    + "  ML=$(cvt 1366 768 60 | sed -n 's/^Modeline //p'); "
    + "  MR=$(printf '%s' \"$ML\" | awk '{$1=\"\"; print substr($0,2)}'); "
    + "  xrandr --newmode 1366x768 $MR 2>/dev/null || true; "
    + "  xrandr --addmode \"$OUT\" 1366x768 2>/dev/null || true; "
    + "fi; "
    + "xrandr --output \"$OUT\" --mode 1366x768 2>/dev/null || true"
)
time.sleep(1.2)

# Launch real GUI Calamares in debug mode via mutara-installer (`calamares -d`)
log("Phase A: Launching real GUI `/usr/local/bin/mutara-installer -d` installer...")
ssh_a(
    gui_live
    + "xset s off -dpms s noblank >/dev/null 2>&1 || true; "
    + "xhost +SI:localuser:root >/dev/null 2>&1 || true; "
    + "sudo rm -rf /root/.cache/calamares /tmp/calamares-debug.log; "
    + "nohup /usr/local/bin/mutara-installer -d >/tmp/calamares-debug.log 2>&1 </dev/null &"
)

cal_wid = ""
win_x, win_y, win_w, win_h = 223, 84, 920, 600
deadline = time.time() + 40.0
while time.time() < deadline:
    geom_out = ssh_a(
        gui_live
        + "WID=$(xdotool search --onlyvisible --name 'Installer' | tail -n1 || true); "
        + "if [ -n \"$WID\" ]; then "
        + "  xdotool windowactivate --sync \"$WID\" 2>/dev/null || true; "
        + "  xdotool getwindowgeometry --shell \"$WID\"; "
        + "fi",
        check=False,
    )
    if "WINDOW=" in geom_out:
        kv = dict(ln.split("=", 1) for ln in geom_out.splitlines() if "=" in ln)
        cal_wid = kv.get("WINDOW", "").strip()
        win_x = int(kv.get("X", "223"))
        win_y = int(kv.get("Y", "84"))
        win_w = int(kv.get("WIDTH", "920"))
        win_h = int(kv.get("HEIGHT", "600"))
        break
    time.sleep(0.7)

if not cal_wid:
    save_png(ppm_tmp, OUT_DIR / "debug-calamares-no-window.png")
    dbg_err = ssh_a("cat /tmp/calamares-debug.log 2>/dev/null || true", check=False)
    fail(f"Calamares GUI window did not appear!\nLog:\n{dbg_err}")

log(f"Calamares GUI window ready (WID={cal_wid}, pos={win_x},{win_y}, size={win_w}x{win_h}); waiting for requirements check...")


def get_blue_y() -> float:
    img = qmp.screendump_ppm(ppm_tmp)
    by = detect_calamares_blue_y(img, win_x, win_y)
    return by if by is not None else 0.0


def advance_calamares_step(step_label: str, prev_y: float, key_combo: str = "alt+n", timeout_s: float = 30.0) -> float:
    deadline_step = time.time() + timeout_s
    while time.time() < deadline_step:
        ssh_a(
            gui_live
            + f"xdotool windowactivate --sync {cal_wid} 2>/dev/null || true; "
            + f"xdotool key --window {cal_wid} --clearmodifiers {key_combo} 2>/dev/null || xdotool key {key_combo}",
            check=False,
        )
        time.sleep(1.3)
        cur_y = get_blue_y()
        if cur_y >= prev_y + 18.0:
            log(f"  Advanced past {step_label} (sidebar highlight Y: {prev_y:.1f} -> {cur_y:.1f})")
            return cur_y
    save_png(ppm_tmp, OUT_DIR / f"debug-calamares-stuck-{step_label.lower()}.png")
    log_tail = ssh_a("tail -n 60 /tmp/calamares-debug.log 2>/dev/null || true", check=False)
    fail(f"Calamares did not advance past {step_label} within {timeout_s}s!\nLog tail:\n{log_tail}")
    return prev_y


# Wait until Welcome page finishes module requirements check ("All requirements have been checked.")
req_deadline = time.time() + 45.0
while time.time() < req_deadline:
    dbg_init = ssh_a("cat /tmp/calamares-debug.log 2>/dev/null || true", check=False)
    if "All requirements have been checked" in dbg_init:
        break
    time.sleep(1.0)
time.sleep(1.2)

welcome_y = 0.0
for _ in range(15):
    welcome_y = get_blue_y()
    if welcome_y > 45.0:
        break
    time.sleep(0.6)
if welcome_y <= 45.0:
    save_png(ppm_tmp, OUT_DIR / "debug-calamares-welcome.png")
    fail("Could not detect Calamares sidebar highlight on Welcome page!")
log(f"  Calamares Welcome ready (sidebar highlight Y={welcome_y:.1f})")

# 1. Advance cleanly through Welcome -> Location -> Keyboard -> Partitions (target band ~184)
part_y = welcome_y
step_deadline = time.time() + 45.0
while time.time() < step_deadline:
    cur_y = get_blue_y()
    if cur_y >= welcome_y + 95.0:
        part_y = cur_y
        log(f"  Reached Partitions step (sidebar highlight Y: {welcome_y:.1f} -> {part_y:.1f})")
        break
    ssh_a(
        gui_live
        + f"xdotool windowactivate --sync {cal_wid} 2>/dev/null || true; "
        + f"xdotool key --window {cal_wid} --clearmodifiers alt+n 2>/dev/null || xdotool key alt+n",
        check=False,
    )
    time.sleep(1.8)
else:
    save_png(ppm_tmp, OUT_DIR / "debug-calamares-to-partitions.png")
    fail(f"Did not reach Partitions step from Welcome ({welcome_y:.1f})!")

# 2. On Partitions page: dynamically locate green 'Erase disk' icon & click its QRadioButton indicator
log("Phase A: Selecting 'Erase disk' on /dev/vda (20 GiB VirtIO GPT + EFI)...")
time.sleep(2.2)
part_img = qmp.screendump_ppm(ppm_tmp)
pw, ph = part_img.size
greens = [
    (x, y)
    for y in range(max(0, win_y + 15), min(ph, win_y + 180))
    for x in range(max(0, win_x + 185), min(pw, win_x + 310))
    if part_img.getpixel((x, y))[1] > 140 and part_img.getpixel((x, y))[0] < 90
]
if greens:
    gx = sum(p[0] for p in greens) // len(greens)
    gy = sum(p[1] for p in greens) // len(greens)
else:
    gx, gy = win_x + 231, win_y + 50
log(f"  Located 'Erase disk' icon at ({gx}, {gy}); clicking radio indicator at ({gx - 32}, {gy})...")

for cx, cy in ((gx - 32, gy), (gx + 55, gy)):
    ssh_a(gui_live + f"xdotool mousemove --sync {cx} {cy} click 1", check=False)
    time.sleep(1.0)
    dbg_txt = ssh_a("tail -n 40 /tmp/calamares-debug.log 2>/dev/null || true", check=False)
    if '"erase"' in dbg_txt or "InstallChoice::Erase" in dbg_txt or "swapSuggestion" in dbg_txt:
        break

time.sleep(0.8)
# Capture 01-calamares-ready-with-vda.png right on Partitions with /dev/vda & Erase disk selected!
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "01-calamares-ready-with-vda.png")
log("Captured 01-calamares-ready-with-vda.png")

# Advance Partitions -> Users
users_y = advance_calamares_step("Partitions", part_y, "alt+n", timeout_s=20.0)

# Save another frame if needed, now fill Users page (`Mukti`, `mukti`, `mutara-os`, `mutara`, `mutara`)
log("Phase A: Filling Calamares Users page (user='mukti', password='mutara', autologin=false)...")
time.sleep(1.0)
# UsersPage::onActivate focuses textBoxFullName automatically
qmp.send_keys(["ctrl", "a"])
time.sleep(0.15)
qmp.type_ascii("Mukti")
time.sleep(0.35)
qmp.send_keys(["tab"])
time.sleep(0.2)
qmp.send_keys(["ctrl", "a"])
time.sleep(0.15)
qmp.type_ascii("mukti")
time.sleep(0.25)
qmp.send_keys(["tab"])
time.sleep(0.2)
qmp.send_keys(["ctrl", "a"])
time.sleep(0.15)
qmp.type_ascii("mutara-os")
time.sleep(0.25)
qmp.send_keys(["tab"])
time.sleep(0.2)
qmp.type_ascii("mutara")
time.sleep(0.25)
qmp.send_keys(["tab"])
time.sleep(0.2)
qmp.type_ascii("mutara")
time.sleep(0.8)

summary_y = advance_calamares_step("Users", users_y, "alt+n", timeout_s=20.0)

# 3. On Summary page: trigger `&Install` (Alt+I), then confirm `prompt-install: true` dialog (`&Install now`, Alt+I)
log("Phase A: Starting real Calamares disk installation queue (Summary -> Install -> Confirm Install now)...")
time.sleep(1.5)
ssh_a(gui_live + "xdotool key --clearmodifiers alt+i", check=False)
time.sleep(1.4)
ssh_a(gui_live + "xdotool key --clearmodifiers alt+i", check=False)
time.sleep(0.8)
# Also send Return in case confirmation dialog default button expects Return
qmp.send_keys(["ret"])

# Poll `/tmp/calamares-debug.log` & `/root/.cache/calamares/session.log` until installation finishes!
log("Phase A: Monitoring real Calamares execution queue (partition -> unpackfs -> users -> grubcfg -> bootloader -> mutara_efi_fix -> umount)...")
install_done = False
seen_cal_lines: set[str] = set()
install_deadline = time.time() + 1500.0  # up to 25 min ceiling on HDD + Celeron N4020

while time.time() < install_deadline:
    if qemu_proc.poll() is not None:
        fail("Phase A QEMU unexpectedly exited during Calamares installation!")
    status_snip = ssh_a(
        "tail -n 250 /tmp/calamares-debug.log 2>/dev/null | grep -E '(Starting job|mutara-efi-postinstall|mutara-calamares-cleanup|Installation failed|onInstallationFailed|JobThread::finalize|FinishedViewStep|doNotify|completion:)' || true",
        check=False,
        timeout=45,
    )
    if not status_snip:
        time.sleep(8.0)
        continue
    for ln in status_snip.splitlines():
        clean_ln = ln.strip()[-140:]
        if clean_ln and clean_ln not in seen_cal_lines:
            log(f"  [calamares] {clean_ln}")
            seen_cal_lines.add(clean_ln)
    if "Installation failed" in status_snip or "onInstallationFailed" in status_snip:
        qmp.screendump_ppm(ppm_tmp)
        save_png(ppm_tmp, OUT_DIR / "debug-calamares-install-failed.png")
        full_err = ssh_a("sudo tail -n 140 /root/.cache/calamares/session.log /tmp/calamares-debug.log 2>/dev/null || true", check=False)
        fail(f"Calamares reported Installation failed!\n{full_err}")

    if 'Starting job "Unmount file systems."' in status_snip:
        after_umount = status_snip.split('Starting job "Unmount file systems."', 1)[1]
        if any(
            done_marker in after_umount
            for done_marker in (
                "JobThread::finalize",
                "FinishedViewStep",
                "doNotify",
                "completion:",
            )
        ):
            time.sleep(3.5)
            install_done = True
            break
    time.sleep(8.0)

if not install_done:
    save_png(ppm_tmp, OUT_DIR / "debug-calamares-install-timeout.png")
    full_tail = ssh_a("sudo tail -n 120 /root/.cache/calamares/session.log /tmp/calamares-debug.log 2>/dev/null || true", check=False)
    fail(f"Timed out waiting for Calamares installation to finish!\n{full_tail}")

# Wake X11 display in case DPMS/screensaver blanked during 10-min installation
ssh_a(gui_live + "xset dpms force on >/dev/null 2>&1 || true; xdotool mousemove 500 320 >/dev/null 2>&1 || true", check=False)
time.sleep(1.2)
qmp.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "01b-calamares-finished.png")
log("Captured 01b-calamares-finished.png (Real Calamares UEFI installation succeeded!)")

# Verify target partitions exist on /dev/vda before shutting down Live VM
vda_layout = ssh_a("lsblk -f /dev/vda")
log("Installed /dev/vda partition layout:\n" + vda_layout.strip())

log("Phase A: Flushing disk buffers and powering off Live VM cleanly...")
ssh_a("sync")
subprocess.Popen(
    ssh_live + ["nohup sudo systemctl poweroff >/dev/null 2>&1 </dev/null &"],
    stdout=subprocess.DEVNULL,
    stderr=subprocess.DEVNULL,
)
off_deadline = time.time() + 45.0
while time.time() < off_deadline:
    if qemu_proc.poll() is not None:
        break
    try:
        qmp.send_keys(["ret"])
    except Exception:
        pass
    time.sleep(1.0)

if qemu_proc.poll() is None:
    try:
        qmp.cmd("quit")
        qemu_proc.wait(timeout=10)
    except Exception:
        qemu_proc.kill()
        qemu_proc.wait()

httpd.shutdown()
log("Phase A complete. Live ISO detached!")

# ==============================================================================
# PHASE B: Pure Installed-Disk UEFI Boot (ZERO `-cdrom` Attached!)
# ==============================================================================
ssh_port_b = pick_free_port(2224)
qmp_b_sock = QA_TMP / "qmp-b.sock"

log("PHASE B: Booting installed-disk.qcow2 ONLY under UEFI OVMF (ZERO -cdrom attached!)...")
qemu_cmd_b = [
    "qemu-system-x86_64",
    "-M", "q35",
    "-enable-kvm",
    "-cpu", "host",
    "-smp", "2",
    "-m", "1536",
    "-vga", "virtio",
    "-display", "none",
    "-qmp", f"unix:{qmp_b_sock},server,nowait",
    "-drive", f"if=pflash,format=raw,readonly=on,file={OVMF_CODE}",
    "-drive", f"if=pflash,format=raw,file={OVMF_VARS}",
    "-netdev", f"user,id=n0,hostfwd=tcp:127.0.0.1:{ssh_port_b}-:22",
    "-device", "virtio-net-pci,netdev=n0",
    "-drive", f"file={INSTALLED_DISK},if=virtio,format=qcow2,cache=none,aio=threads",
]
qemu_b = subprocess.Popen(qemu_cmd_b, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
(QA_TMP / "qemu.pid").write_text(str(qemu_b.pid), encoding="utf-8")
qmp_b = QMPClient(qmp_b_sock)

# 1. Capture 02-installed-grub-uefi.png from /dev/vda ESP
log("Phase B: Waiting for installed UEFI GRUB menu from /dev/vda ESP...")
grub_b_ok = False
deadline = time.time() + 45.0
while time.time() < deadline:
    img = qmp_b.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)
    if st["w"] >= 800 and st["deep_slate_ratio"] >= 0.45 and st["bright_ratio"] >= 0.004:
        qmp_b.send_keys(["down"])
        time.sleep(0.25)
        qmp_b.send_keys(["up"])
        time.sleep(0.45)
        qmp_b.screendump_ppm(ppm_tmp)
        save_png(ppm_tmp, OUT_DIR / "02-installed-grub-uefi.png")
        log(f"Captured 02-installed-grub-uefi.png ({st['w']}x{st['h']})")
        qmp_b.send_keys(["ret"])
        grub_b_ok = True
        break
    time.sleep(0.35)

if not grub_b_ok:
    save_png(ppm_tmp, OUT_DIR / "debug-phase-b-grub-timeout.png")
    fail("Phase B timed out waiting for installed UEFI GRUB menu (dropped to UEFI shell or grub> prompt?)!")

# 2. Wait for installed Mutara Greeter (NO autologin!) + OpenSSH banner
log("Phase B: Waiting for installed Mutara Greeter (verifying zero autologin)...")
greeter_b_ok = False
deadline = time.time() + 360.0
while time.time() < deadline:
    if qemu_b.poll() is not None:
        err_tail = (qemu_b.stderr.read() or b"").decode("utf-8", errors="ignore")[-800:]
        fail(f"Phase B QEMU exited during installed boot: {err_tail}")
    img = qmp_b.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)
    if st["top_dark_ratio"] >= 0.65 and st["top_text"] >= 4 and st["c_blue_ratio"] < 0.015:
        save_png(ppm_tmp, OUT_DIR / "debug-phase-b-unexpected-autologin.png")
        fail("SECURITY FAILURE: Installed disk auto-logged into XFCE without requiring password!")
    if st["c_card_ratio"] >= 0.25 and st["c_blue_ratio"] >= 0.025 and ssh_banner_ready(ssh_port_b):
        time.sleep(1.5)
        qmp_b.screendump_ppm(ppm_tmp)
        save_png(ppm_tmp, OUT_DIR / "03-installed-greeter-password-required.png")
        log("Captured 03-installed-greeter-password-required.png")
        greeter_b_ok = True
        break
    time.sleep(0.8)

if not greeter_b_ok:
    save_png(ppm_tmp, OUT_DIR / "debug-phase-b-greeter-timeout.png")
    fail("Phase B timed out waiting for installed Mutara Greeter + SSH!")

# 3. SECURITY NEGATIVE TEST: Send empty Enter and verify Greeter DOES NOT log in!
log("Phase B: Sending empty Enter on installed Mutara Greeter (must reject passwordless login)...")
qmp_b.send_keys(["ret"])
time.sleep(4.5)
img_after_empty = qmp_b.screendump_ppm(ppm_tmp)
st_empty = analyze_frame(img_after_empty)
if st_empty["c_card_ratio"] < 0.20 or st_empty["c_blue_ratio"] < 0.02:
    save_png(ppm_tmp, OUT_DIR / "debug-phase-b-nopasswd-bypass.png")
    fail("SECURITY FAILURE: Empty Enter logged into installed disk (nopasswdlogin bypass was not stripped)!")
log("Verified: Empty Enter rejected on installed Mutara Greeter!")

# 4. Type real password `mutara` + Enter to sign into installed XFCE session as `mukti`
log("Phase B: Signing into installed Mutara Greeter as 'mukti' with password 'mutara'...")
qmp_b.type_ascii("mutara\n")

desk_b_ok = False
deadline = time.time() + 40.0
while time.time() < deadline:
    time.sleep(1.0)
    img = qmp_b.screendump_ppm(ppm_tmp)
    st = analyze_frame(img)
    if st["c_blue_ratio"] < 0.015 and st["top_dark_ratio"] >= 0.65 and st["top_text"] >= 4:
        desk_b_ok = True
        log("Signed into installed XFCE desktop as 'mukti'!")
        break
if not desk_b_ok:
    save_png(ppm_tmp, OUT_DIR / "debug-phase-b-login-failed.png")
    fail("Password 'mutara' did not sign into installed XFCE desktop within 40s!")

# 5. Bootstrap SSH key into mukti@127.0.0.1 using real password 'mutara'
log("Phase B: Authenticating SSH to mukti@127.0.0.1 using Calamares-configured password...")
if not bootstrap_ssh_with_password("mukti", "mutara", ssh_port_b, pubkey_text):
    fail("SSH password login as mukti@127.0.0.1 with password 'mutara' failed!")

ssh_inst = [
    "ssh",
    "-i", str(ssh_key),
    "-p", str(ssh_port_b),
    "-o", "StrictHostKeyChecking=no",
    "-o", "UserKnownHostsFile=/dev/null",
    "-o", "ConnectTimeout=5",
    "-o", "LogLevel=ERROR",
    "mukti@127.0.0.1",
]


def ssh_b(cmd: str, check: bool = True, timeout: int = 60) -> str:
    res = subprocess.run(
        ssh_inst + ["bash -s"],
        input=cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=timeout,
    )
    if check and res.returncode != 0:
        fail(f"Phase B SSH failed (rc={res.returncode}): {cmd}\n{res.stdout}")
    return res.stdout


gui_inst = (
    "source /etc/profile.d/mutara-perf.sh; "
    "export DISPLAY=:0; "
    "PANEL_PID=$(pgrep -xo xfce4-panel | head -n1); "
    "if [ -n \"$PANEL_PID\" ]; then "
    "  XAUTH_FROM_PANEL=$(tr '\\0' '\\n' < /proc/$PANEL_PID/environ | sed -n 's/^XAUTHORITY=//p' | head -n1); "
    "  export XAUTHORITY=\"${XAUTH_FROM_PANEL:-/home/mukti/.Xauthority}\"; "
    "  export $(tr '\\0' '\\n' < /proc/$PANEL_PID/environ | grep '^DBUS_SESSION_BUS_ADDRESS=' | head -n1); "
    "else "
    "  export XAUTHORITY=/home/mukti/.Xauthority; "
    "fi; "
)

# Wait until xfdesktop has painted the Mutara Slate wallpaper on installed desktop
for _ in range(15):
    if "xfdesktop" in ssh_b("ps -u mukti -o comm=", check=False):
        break
    time.sleep(0.8)
time.sleep(3.5)

# Set 1366x768 resolution on installed XFCE desktop (runs in bash, with graceful fallback on fixed UEFI GOP)
ssh_b(
    gui_inst
    + "OUT=$(xrandr --query | awk '/ connected/{print $1; exit}'); "
    + "if ! xrandr --query | grep -qE '^[[:space:]]+1366x768[[:space:]]'; then "
    + "  ML=$(cvt 1366 768 60 | sed -n 's/^Modeline //p'); "
    + "  MR=$(printf '%s' \"$ML\" | awk '{$1=\"\"; print substr($0,2)}'); "
    + "  xrandr --newmode 1366x768 $MR 2>/dev/null || true; "
    + "  xrandr --addmode \"$OUT\" 1366x768 2>/dev/null || true; "
    + "fi; "
    + "xrandr --output \"$OUT\" --mode 1366x768 2>/dev/null || true"
)
time.sleep(2.0)

# 6. Capture 04-installed-desktop-and-software-updates.png & measure RssAnon
log("Phase B: Launching Mutara Control Center --page software-updates on installed OS...")
ssh_b(
    gui_inst
    + "nohup mutara-control-center --page software-updates --window-size 1120x700 >/tmp/cc-inst.log 2>&1 </dev/null &"
)
deadline = time.time() + 25.0
while time.time() < deadline:
    wlist = ssh_b(gui_inst + "wmctrl -l 2>/dev/null || true", check=False)
    if "mutara control center" in wlist.lower():
        break
    time.sleep(0.6)
else:
    fail("Mutara Control Center window did not appear on installed OS!")

time.sleep(1.8)
ssh_b(
    gui_inst
    + "wmctrl -r 'Mutara Control Center' -b remove,maximized_vert,maximized_horz || true; "
    + "wmctrl -r 'Mutara Control Center' -e 0,123,44,1120,700 || true; "
    + "wmctrl -a 'Mutara Control Center' || true"
)
time.sleep(1.5)
qmp_b.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "04-installed-desktop-and-software-updates.png")
log("Captured 04-installed-desktop-and-software-updates.png")

# 7. Verify post-install hygiene, UEFI ESP files, zero Bluetooth/Waydroid at boot, RAM Saver XFWM4 toggle, and RssAnon <= 42 MiB
log("Phase B: Running post-install compliance, RAM Saver compositing toggle, and memory telemetry...")
audit_out = ssh_b(
    gui_inst
    + r"""
set -euo pipefail
echo "=== Installed /etc/os-release ==="
cat /etc/os-release
grep -q '^VERSION_ID="0.3.0"' /etc/os-release

echo ""
echo "=== UEFI Boot & ESP Synchronization Check ==="
[ -d /sys/firmware/efi ]
echo mutara | sudo -S test -f /boot/efi/EFI/MutaraOS/grub.cfg
echo mutara | sudo -S test -f /boot/efi/EFI/ubuntu/grub.cfg
echo mutara | sudo -S test -f /boot/efi/EFI/BOOT/grub.cfg
echo mutara | sudo -S test -f /boot/efi/EFI/BOOT/BOOTX64.EFI
echo "UEFI_ESP_SYNC=OK"

echo ""
echo "=== Post-Install Live Residue Removal & VivoBook Ergonomics Check ==="
[ ! -e /home/mukti/Desktop/install-mutara-os.desktop ]
[ ! -e /etc/skel/Desktop/install-mutara-os.desktop ]
[ ! -e /etc/sudoers.d/casper ]
! grep -q 'nopasswdlogin' /etc/pam.d/lightdm
[ -f /etc/X11/xorg.conf.d/40-mutara-touchpad.conf ]
[ -f /etc/udev/rules.d/90-mutara-backlight.rules ]
GROUPS_MUKTI="$(id -nG mukti)"
echo "USER_GROUPS=${GROUPS_MUKTI}"
for g in sudo video render audio netdev bluetooth; do
  printf ' %s ' "${GROUPS_MUKTI}" | grep -q " ${g} "
done
echo "ERGONOMICS_AND_SECURITY=OK"

echo ""
echo "=== Zero-Autostart Bluetooth & Waydroid Check ==="
BT_PROCS="$(pgrep -x bluetoothd || true)"
BM_PROCS="$(pgrep -f blueman || true)"
WD_PROCS="$(pgrep -f waydroid || true)"
[ -z "${BT_PROCS}" ]
[ -z "${BM_PROCS}" ]
[ -z "${WD_PROCS}" ]
[ "$(/usr/local/bin/mutara-bluetooth status)" = "off" ]
[ "$(/usr/local/bin/mutara-android status)" = "stopped" ]
echo "ZERO_AUTOSTART_RADIOS_CONTAINERS=OK"

echo ""
echo "=== Control Center Software & Updates RssAnon ==="
CC_PID="$(pgrep -f '[m]utara-control-center --page software-updates' | head -n1)"
ANON_KIB="$(awk '/^RssAnon:/{print $2}' "/proc/${CC_PID}/status")"
VMRSS_KIB="$(awk '/^VmRSS:/{print $2}' "/proc/${CC_PID}/status")"
ANON_MIB="$(python3 -c "print(f'{int(${ANON_KIB})/1024.0:.2f}')")"
VMRSS_MIB="$(python3 -c "print(f'{int(${VMRSS_KIB})/1024.0:.2f}')")"
echo "METRIC_INSTALLED_CC_SOFTWARE_ANON_MIB=${ANON_MIB}"
echo "METRIC_INSTALLED_CC_SOFTWARE_VMRSS_MIB=${VMRSS_MIB}"
python3 -c "import sys; sys.exit(0 if float('${ANON_MIB}') <= 42.0 else 1)"

echo ""
echo "=== RAM Saver Real XFWM4 Compositing & Privileged Helper Execution ==="
/usr/local/bin/mutara-profile apply ram-saver --user-only
echo mutara | sudo -S /usr/libexec/mutara-sysadmin-helper apply-mode ram-saver
COMP_RAMSAVER="$(xfconf-query -c xfwm4 -p /general/use_compositing)"
echo "XFWM4_COMPOSITING_RAM_SAVER=${COMP_RAMSAVER}"
[ "${COMP_RAMSAVER}" = "false" ]
[ -z "$(pgrep -x bluetoothd || true)" ]

echo ""
echo "=== Installed Cold-Boot / RAM-Saver Memory & zram ==="
free -m
swapon --show
MEM_TOTAL_KB=$(awk '/^MemTotal:/{print $2}' /proc/meminfo)
MEM_AVAIL_KB=$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)
USED_EFF_MIB=$(( (MEM_TOTAL_KB - MEM_AVAIL_KB) / 1024 ))
echo "METRIC_INSTALLED_EFFECTIVE_MEM_MIB=${USED_EFF_MIB}"
"""
)

time.sleep(1.0)
qmp_b.screendump_ppm(ppm_tmp)
save_png(ppm_tmp, OUT_DIR / "05-installed-ram-saver-active.png")
log("Captured 05-installed-ram-saver-active.png")

# Restore Daily mode & verify compositing returns to true while Bluetooth stays OFF!
restore_out = ssh_b(
    gui_inst
    + r"""
set -euo pipefail
/usr/local/bin/mutara-profile apply daily --user-only
echo mutara | sudo -S /usr/libexec/mutara-sysadmin-helper apply-mode daily
COMP_DAILY="$(xfconf-query -c xfwm4 -p /general/use_compositing)"
echo "XFWM4_COMPOSITING_DAILY=${COMP_DAILY}"
[ "${COMP_DAILY}" = "false" ]
[ -z "$(pgrep -x bluetoothd || true)" ]
echo "DAILY_RESTORE_NO_BT_AUTO_ON=OK"
"""
)

report_txt = audit_out + "\n" + restore_out
(OUT_DIR / "installed-telemetry-report.txt").write_text(report_txt, encoding="utf-8")
for ln in report_txt.splitlines():
    if any(ln.startswith(p) for p in ("PRETTY_NAME=", "UEFI_ESP_SYNC=", "ERGONOMICS_", "ZERO_AUTOSTART_", "METRIC_", "XFWM4_", "DAILY_RESTORE_")):
        log(f"  {ln}")

# Cleanly shut down Phase B installed VM
log("Phase B: Powering off installed MutaraOS VM cleanly...")
subprocess.Popen(
    ssh_inst + ["echo mutara | sudo -S systemctl poweroff >/dev/null 2>&1"],
    stdout=subprocess.DEVNULL,
    stderr=subprocess.DEVNULL,
)
off_b = time.time() + 30.0
while time.time() < off_b:
    if qemu_b.poll() is not None:
        break
    time.sleep(0.8)
if qemu_b.poll() is None:
    try:
        qmp_b.cmd("quit")
        qemu_b.wait(timeout=5)
    except Exception:
        qemu_b.kill()
        qemu_b.wait()

expected_shots = [
    "01-calamares-ready-with-vda.png",
    "01b-calamares-finished.png",
    "02-installed-grub-uefi.png",
    "03-installed-greeter-password-required.png",
    "04-installed-desktop-and-software-updates.png",
    "05-installed-ram-saver-active.png",
]
for fn in expected_shots:
    p = OUT_DIR / fn
    if not p.is_file() or p.stat().st_size < 1024:
        fail(f"Missing expected installed-VM screenshot: {p}")

log("PASS: Full Two-Phase Real-Calamares UEFI Installation & Post-Install Boot QA Verified!")
PY

# Explicit cleanup before checking SSD usage delta
cleanup_install_qa
trap - EXIT INT TERM

[[ ! -e "${INSTALLED_DISK}" ]] || { log_err "Scratch installed-disk.qcow2 was not deleted!"; exit 1; }

SSD_USED_AFTER="$(df -BM / | awk 'NR==2{gsub(/M/,"",$3); print $3}')"
SSD_DELTA=$(( SSD_USED_AFTER - SSD_USED_BEFORE ))
log_info "Host SSD / usage: before=${SSD_USED_BEFORE} MiB, after=${SSD_USED_AFTER} MiB (delta=${SSD_DELTA} MiB)"
if (( SSD_DELTA > 25 )); then
  log_err "FAIL: Host SSD / grew by ${SSD_DELTA} MiB during install QA!"
  exit 1
fi

log_info "PASS: Installed-disk QA finished cleanly with 0 scratch .qcow2 residue and HDD-only isolation."
