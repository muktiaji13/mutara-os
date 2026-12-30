#!/usr/bin/env bash
# End-to-End Xvfb + xfwm4 verification for mutara-osd Workspace Overview, Switcher, & Previews
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${APP_DIR}/../.." && pwd)"
BUILD_TMP_ROOT="${MUTARA_BUILD_TMP:-/tmp}"
mkdir -p "${BUILD_TMP_ROOT}"
BIN="${BUILD_TMP_ROOT}/mutara-osd-build/mutara-osd"
GREETER_BIN="${BUILD_TMP_ROOT}/mutara-greeter-build/mutara-greeter"
SANDBOX="$(mktemp -d "${BUILD_TMP_ROOT}/osd-x11-e2e.XXXXXX")"
trap 'rm -rf "${SANDBOX}"' EXIT

MUTARA_BUILD_TMP="${BUILD_TMP_ROOT}" make -C "${APP_DIR}" release >/dev/null
MUTARA_BUILD_TMP="${BUILD_TMP_ROOT}" make -C "${REPO_ROOT}/apps/mutara-greeter" release >/dev/null

# OS-04: Zero hardcoded developer /home/ or /mnt/hdd/home/mukti paths inside compiled release binaries
for elf_bin in "${BIN}" "${GREETER_BIN}"; do
  if strings "${elf_bin}" | grep -qE '(/mnt/hdd/home/mukti|/home/mukti)'; then
    echo "FAIL: Hardcoded developer home path leaked in ${elf_bin}"
    strings "${elf_bin}" | grep -E '(/mnt/hdd/home/mukti|/home/mukti)' | head -n 5
    exit 1
  fi
done

# 1. Verify CLI preview screenshots in Solid, Glass, Compact, and Live Preview modes
for spec in \
  "--preview-workspace-overview:solid:${SANDBOX}/ov-solid.png" \
  "--preview-workspace-overview:glass:${SANDBOX}/ov-glass.png" \
  "--preview-switcher-compact:glass:${SANDBOX}/sw-compact.png" \
  "--preview-switcher-live:glass:${SANDBOX}/sw-live.png" \
  "--preview-launchpad:glass:${SANDBOX}/lp-glass.png" \
  "--preview-launchpad:solid:${SANDBOX}/lp-solid.png" \
  "--preview-dock:glass:${SANDBOX}/dock-glass.png" \
  "--preview-dock:solid:${SANDBOX}/dock-solid.png"; do
  IFS=: read -r flag mode out_png <<< "${spec}"
  NO_AT_BRIDGE=1 GTK_A11Y=none timeout 10 xvfb-run -a -s "-screen 0 1366x768x24" \
    "${BIN}" "${flag}" "${mode}" "${out_png}"
  python3 - "${out_png}" "${flag}" <<'PY'
import sys
import gi
gi.require_version("GdkPixbuf", "2.0")
from gi.repository import GdkPixbuf

pb = GdkPixbuf.Pixbuf.new_from_file(sys.argv[1])
assert pb.get_width() == 1366 and pb.get_height() == 768, (pb.get_width(), pb.get_height())
if sys.argv[2] == "--preview-dock":
    # Verify bottom 10px gap (y=759..767) at screen center (x=683) remains pure backdrop (#0E1117), not covered by dock!
    rs, nch, pix = pb.get_rowstride(), pb.get_n_channels(), pb.get_pixels()
    idx_gap = 764 * rs + 683 * nch
    r_gap, g_gap, b_gap = pix[idx_gap], pix[idx_gap + 1], pix[idx_gap + 2]
    assert abs(r_gap - 14) <= 6 and abs(g_gap - 17) <= 6 and abs(b_gap - 23) <= 6, (
        f"Expected unoccluded 12px bottom gap below floating dock, got RGB={(r_gap, g_gap, b_gap)}"
    )
PY
done

# 2. Verify live Xvfb + xfwm4 Alt+Tab (active-ws only), Super+Tab Overview, and Super+D/Super_L parity
cat > "${SANDBOX}/test_apps.py" <<'PY'
import sys, gi
gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gtk, Gdk, GLib

for idx, (title, x, y, r, g, b) in enumerate([
    ("Alpha App - Tab 1", 20, 20, 0.14, 0.39, 0.92),
    ("Beta Player - YouTube", 260, 20, 0.02, 0.71, 0.83),
    ("Gamma OtherWorkspace", 500, 20, 0.86, 0.15, 0.15),
]):
    w = Gtk.Window(title=title)
    w.set_default_size(220, 160)
    w.move(x, y)
    da = Gtk.DrawingArea()
    def on_draw(widget, cr, col=(r, g, b)):
        cr.set_source_rgb(*col)
        cr.paint()
        return False
    da.connect("draw", on_draw)
    w.add(da)
    w.show_all()

Gtk.main()
PY

cat > "${SANDBOX}/e2e_runner.sh" <<EOF
#!/usr/bin/env bash
set -euo pipefail
export HOME="${SANDBOX}/home"
export XDG_CONFIG_HOME="${SANDBOX}/home/.config"
export NO_AT_BRIDGE=1
export GTK_A11Y=none
mkdir -p "\${XDG_CONFIG_HOME}/mutara" "\${HOME}/.cache" "\${XDG_CONFIG_HOME}/xfce4/xfconf/xfce-perchannel-xml"

cat > "\${XDG_CONFIG_HOME}/mutara/desktop-ui.conf" <<'CONF'
visual_style=glass
switcher_mode=live_preview
touchpad_gestures=true
CONF
echo "daily" > "\${XDG_CONFIG_HOME}/mutara/active-profile"

cp "${REPO_ROOT}/rootfs-overlay/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml" \
   "\${XDG_CONFIG_HOME}/xfce4/xfconf/xfce-perchannel-xml/xfce4-keyboard-shortcuts.xml"

xfwm4 --compositor=on --vblank=off >/dev/null 2>&1 &
XFWM_PID=\$!
sleep 1.2

# Ensure xfwm4 releases default Alt+Tab / Alt+Shift+Tab / Super+Tab from /etc/xdg merge
xfconf-query -c xfce4-keyboard-shortcuts -p "/xfwm4/custom/<Alt>Tab" -r 2>/dev/null || true
xfconf-query -c xfce4-keyboard-shortcuts -p "/xfwm4/custom/<Alt><Shift>Tab" -r 2>/dev/null || true
xfconf-query -c xfce4-keyboard-shortcuts -p "/xfwm4/custom/<Super>Tab" -r 2>/dev/null || true
sleep 0.2

python3 "${SANDBOX}/test_apps.py" >/dev/null 2>&1 &
APPS_PID=\$!

# Wait for all 3 windows to map
for _ in \$(seq 1 40); do
  cnt=\$(wmctrl -l 2>/dev/null | grep -cE 'Alpha App|Beta Player|Gamma OtherWorkspace' || true)
  [[ "\${cnt}" -ge 3 ]] && break
  sleep 0.15
done

WIN_A=\$(wmctrl -l | awk '/Alpha App/{print \$1; exit}')
WIN_B=\$(wmctrl -l | awk '/Beta Player/{print \$1; exit}')
WIN_G=\$(wmctrl -l | awk '/Gamma OtherWorkspace/{print \$1; exit}')
[[ -n "\${WIN_A}" && -n "\${WIN_B}" && -n "\${WIN_G}" ]] || { echo "Missing test windows"; wmctrl -l; exit 1; }

# Move Gamma to Workspace 1 (2nd screen), keep Alpha + Beta on Workspace 0
wmctrl -i -r "\${WIN_G}" -t 1
wmctrl -s 0
wmctrl -i -a "\${WIN_A}"
sleep 0.3
wmctrl -i -a "\${WIN_B}"
sleep 0.4

WHISKER_LOG="${SANDBOX}/whisker.log"
mkdir -p "${SANDBOX}/bin"
cat > "${SANDBOX}/bin/xfce4-popup-whiskermenu" <<'WSH'
#!/usr/bin/env bash
echo "WHISKER_OPENED" >> "${SANDBOX}/whisker.log"
WSH
chmod +x "${SANDBOX}/bin/xfce4-popup-whiskermenu"
export PATH="${SANDBOX}/bin:\${PATH}"

"${BIN}" --daemon >/tmp/mutara-osd-e2e.log 2>&1 &
OSD_PID=\$!
sleep 1.0

# Test Alt+Tab cycles ONLY between Beta & Alpha on Workspace 0 (never Gamma on WS 1)
# AND verify Live Preview renders real XComposite window pixels (blue Alpha + cyan Beta)
BEFORE_ACTIVE=\$(xprop -root -f _NET_ACTIVE_WINDOW 32x ' \$0\n' _NET_ACTIVE_WINDOW | awk '{print tolower(\$2)}')
xdotool keydown Alt_L key Tab
sleep 0.45
python3 - "${SANDBOX}/live-alt-tab.png" <<'PY'
import sys, gi
gi.require_version("Gdk", "3.0")
gi.require_version("GdkPixbuf", "2.0")
from gi.repository import Gdk

root = Gdk.get_default_root_window()
pb = Gdk.pixbuf_get_from_window(root, 0, 0, root.get_width(), root.get_height())
assert pb is not None
pb.savev(sys.argv[1], "png", [], [])

w, h, rs, nch = pb.get_width(), pb.get_height(), pb.get_rowstride(), pb.get_n_channels()
pixels = pb.get_pixels()
# Sample center strip where Alt+Tab Live Preview switcher appears (~x 350..1016, y 280..480)
blue_hits = 0
cyan_hits = 0
for y in range(280, min(h, 480), 4):
    off = y * rs
    for x in range(360, min(w, 1000), 4):
        idx = off + x * nch
        r, g, b = pixels[idx], pixels[idx + 1], pixels[idx + 2]
        if abs(r - 36) < 20 and abs(g - 99) < 20 and abs(b - 235) < 20:
            blue_hits += 1
        elif abs(r - 5) < 20 and abs(g - 181) < 20 and abs(b - 212) < 20:
            cyan_hits += 1
print(f"LIVE_SWITCHER_THUMBNAIL_PIXELS blue={blue_hits} cyan={cyan_hits}")
assert blue_hits >= 120 and cyan_hits >= 120, f"Live Preview missing real XComposite pixels (blue={blue_hits}, cyan={cyan_hits})"
PY
xdotool keyup Alt_L
sleep 0.4
AFTER_ACTIVE=\$(xprop -root -f _NET_ACTIVE_WINDOW 32x ' \$0\n' _NET_ACTIVE_WINDOW | awk '{print tolower(\$2)}')
CUR_WS=\$(xprop -root _NET_CURRENT_DESKTOP | awk '{print \$3}')
echo "BEFORE=\${BEFORE_ACTIVE} AFTER=\${AFTER_ACTIVE} WIN_A=\${WIN_A} WIN_B=\${WIN_B} CUR_WS=\${CUR_WS}"
[[ "\${CUR_WS}" == "0" ]] || { echo "Alt+Tab switched workspaces unexpectedly: \${CUR_WS}"; exit 1; }
[[ "\${AFTER_ACTIVE}" != "\${BEFORE_ACTIVE}" ]] || { echo "Alt+Tab did not switch active window"; exit 1; }
[[ "\${AFTER_ACTIVE}" != "\$(printf '0x%x' "\$((WIN_G))")" ]] || { echo "Alt+Tab switched to other workspace window"; exit 1; }

# Test Super+Tab opens Overview, outside click dismisses synchronously without switching WS,
# then Right Right Return switches to WS 2 cleanly without triggering Whisker Menu
xdotool keydown Super_L key Tab keyup Super_L
sleep 0.35
xdotool key Right
sleep 0.15
xdotool mousemove 10 700 click 1
sleep 0.25
DISMISSED_WS=\$(xprop -root _NET_CURRENT_DESKTOP | awk '{print \$3}')
echo "AFTER_OUTSIDE_CLICK_WS=\${DISMISSED_WS}"
[[ "\${DISMISSED_WS}" == "0" ]] || { echo "Expected Overview outside-click dismissal to stay on WS 0, got \${DISMISSED_WS}"; exit 1; }

xdotool keydown Super_L key Tab keyup Super_L
sleep 0.35
xdotool key Right Right Return
sleep 0.4
NEW_WS=\$(xprop -root _NET_CURRENT_DESKTOP | awk '{print \$3}')
echo "AFTER_SUPER_TAB_WS=\${NEW_WS}"
[[ "\${NEW_WS}" == "2" ]] || { echo "Expected workspace 2 after Super+Tab -> Right Right Return, got \${NEW_WS}"; exit 1; }
if [[ -s "\${WHISKER_LOG}" ]]; then
  echo "FAIL: Super+Tab leaked solo Super_L tap to Whisker Menu"
  exit 1
fi

# Test --app-menu routing:
# 1) Default mutara_top -> triggers xfce4-popup-whiskermenu
"${BIN}" --app-menu
sleep 0.25
grep -q "WHISKER_OPENED" "\${WHISKER_LOG}" || { echo "FAIL: --app-menu in mutara_top did not invoke Whisker Menu"; exit 1; }
: > "\${WHISKER_LOG}"

# 2) desktop_layout=macos_dock WITHOUT plank installed -> falls back to mutara_top (Whisker Menu)
export MUTARA_MACOS_PACK_INSTALLED=0
kill "\${OSD_PID}" 2>/dev/null || true
wait "\${OSD_PID}" 2>/dev/null || true
cat > "\${XDG_CONFIG_HOME}/mutara/desktop-ui.conf" <<'CONF'
visual_style=glass
switcher_mode=live_preview
touchpad_gestures=true
desktop_layout=macos_dock
CONF
"${BIN}" --daemon >/tmp/mutara-osd-e2e-noplank.log 2>&1 &
OSD_PID=\$!
sleep 0.7
"${BIN}" --app-menu
sleep 0.25
grep -q "WHISKER_OPENED" "\${WHISKER_LOG}" || { echo "FAIL: macos_dock without plank did not fall back to Whisker Menu"; exit 1; }
: > "\${WHISKER_LOG}"

# 3) desktop_layout=macos_dock WITH plank installed -> opens native Mutara Launchpad (NOT Whisker Menu) and toggles closed via Alt+F1 and solo Super_L tap
assert_launchpad_visible() {
  local want="\$1"
  local label="\$2"
  python3 - "\${want}" "\${label}" <<'PY'
import ctypes, sys, time

want = int(sys.argv[1])
label = sys.argv[2]
x11 = ctypes.cdll.LoadLibrary("libX11.so.6")
x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
x11.XDefaultRootWindow.restype = ctypes.c_ulong
x11.XQueryTree.argtypes = [
    ctypes.c_void_p, ctypes.c_ulong,
    ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
    ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)), ctypes.POINTER(ctypes.c_uint),
]
x11.XFree.argtypes = [ctypes.c_void_p]
x11.XCloseDisplay.argtypes = [ctypes.c_void_p]

class XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int), ("y", ctypes.c_int),
        ("width", ctypes.c_int), ("height", ctypes.c_int),
        ("border_width", ctypes.c_int), ("depth", ctypes.c_int),
        ("visual", ctypes.c_void_p), ("root", ctypes.c_ulong),
        ("c_class", ctypes.c_int), ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int), ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong), ("backing_pixel", ctypes.c_ulong),
        ("save_under", ctypes.c_int), ("colormap", ctypes.c_ulong),
        ("map_installed", ctypes.c_int), ("map_state", ctypes.c_int),
        ("all_event_masks", ctypes.c_long), ("your_event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long), ("override_redirect", ctypes.c_int),
        ("screen", ctypes.c_void_p),
    ]

x11.XGetWindowAttributes.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(XWindowAttributes)]
dpy = x11.XOpenDisplay(None)
root = x11.XDefaultRootWindow(dpy)
vis = False
deadline = time.monotonic() + 2.5
while True:
    r_ret, p_ret = ctypes.c_ulong(), ctypes.c_ulong()
    children = ctypes.POINTER(ctypes.c_ulong)()
    nchild = ctypes.c_uint()
    x11.XQueryTree(dpy, root, ctypes.byref(r_ret), ctypes.byref(p_ret), ctypes.byref(children), ctypes.byref(nchild))
    vis = False
    for i in range(nchild.value):
        attr = XWindowAttributes()
        if x11.XGetWindowAttributes(dpy, children[i], ctypes.byref(attr)) != 0:
            if attr.map_state == 2 and attr.override_redirect == 1 and attr.width >= 600 and attr.height >= 400:
                vis = True
                break
    if children:
        x11.XFree(children)
    if int(vis) == want or time.monotonic() >= deadline:
        break
    time.sleep(0.08)
x11.XCloseDisplay(dpy)
if int(vis) != want:
    raise SystemExit(f"[{label}] Expected Launchpad visible={want}, got {int(vis)}")
PY
}

# 3) desktop_layout=macos_dock WITH native macos-glass.stamp (NO /usr/bin/plank!) -> opens native Mutara Launchpad (NOT Whisker Menu)
unset MUTARA_MACOS_PACK_INSTALLED
touch "${SANDBOX}/macos-glass.stamp"
export MUTARA_MACOS_STAMP_PATH="${SANDBOX}/macos-glass.stamp"
export MUTARA_PLANK_BIN="${SANDBOX}/nonexistent-plank"
kill "\${OSD_PID}" 2>/dev/null || true
wait "\${OSD_PID}" 2>/dev/null || true
"${BIN}" --daemon >/tmp/mutara-osd-e2e-macos.log 2>&1 &
OSD_PID=\$!
sleep 0.7
"${BIN}" --app-menu
sleep 0.35
if [[ -s "\${WHISKER_LOG}" ]]; then
  echo "FAIL: --app-menu in macos_dock invoked Whisker Menu instead of Mutara Launchpad"
  exit 1
fi
assert_launchpad_visible 1 "after_app_menu_open"
xdotool key Alt+F1
sleep 0.25
assert_launchpad_visible 0 "after_alt_f1_close"

# Solo Super_L tap opens Launchpad, and a second solo Super_L tap toggles it closed
xdotool key Super_L
sleep 0.35
assert_launchpad_visible 1 "after_super_tap_open"
xdotool key Super_L
sleep 0.35
assert_launchpad_visible 0 "after_super_tap_close"

# Verify native floating Mutara Dock maps in macos_dock with 12px bottom gap (y + h == 756 < 768),
# intelligently auto-hides when an active-workspace window overlaps the bottom dock zone,
# reveals when pointer touches bottom screen edge (y=767), and hides when switched back to mutara_top
assert_dock_visible() {
  local want="\$1"
  local label="\$2"
  python3 - "\${want}" "\${label}" <<'PY'
import ctypes, sys, time

want = int(sys.argv[1])
label = sys.argv[2]
x11 = ctypes.cdll.LoadLibrary("libX11.so.6")
x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
x11.XDefaultRootWindow.restype = ctypes.c_ulong
x11.XQueryTree.argtypes = [
    ctypes.c_void_p, ctypes.c_ulong,
    ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
    ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)), ctypes.POINTER(ctypes.c_uint),
]
x11.XFree.argtypes = [ctypes.c_void_p]
x11.XCloseDisplay.argtypes = [ctypes.c_void_p]

class XClassHint(ctypes.Structure):
    _fields_ = [("res_name", ctypes.c_char_p), ("res_class", ctypes.c_char_p)]

class XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int), ("y", ctypes.c_int),
        ("width", ctypes.c_int), ("height", ctypes.c_int),
        ("border_width", ctypes.c_int), ("depth", ctypes.c_int),
        ("visual", ctypes.c_void_p), ("root", ctypes.c_ulong),
        ("c_class", ctypes.c_int), ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int), ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong), ("backing_pixel", ctypes.c_ulong),
        ("save_under", ctypes.c_int), ("colormap", ctypes.c_ulong),
        ("map_installed", ctypes.c_int), ("map_state", ctypes.c_int),
        ("all_event_masks", ctypes.c_long), ("your_event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long), ("override_redirect", ctypes.c_int),
        ("screen", ctypes.c_void_p),
    ]

x11.XGetWindowAttributes.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(XWindowAttributes)]
x11.XGetClassHint.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(XClassHint)]
dpy = x11.XOpenDisplay(None)
root = x11.XDefaultRootWindow(dpy)
vis = False
dock_geom = None
deadline = time.monotonic() + 2.5
while True:
    r_ret, p_ret = ctypes.c_ulong(), ctypes.c_ulong()
    children = ctypes.POINTER(ctypes.c_ulong)()
    nchild = ctypes.c_uint()
    x11.XQueryTree(dpy, root, ctypes.byref(r_ret), ctypes.byref(p_ret), ctypes.byref(children), ctypes.byref(nchild))
    vis = False
    for i in range(nchild.value):
        attr = XWindowAttributes()
        if x11.XGetWindowAttributes(dpy, children[i], ctypes.byref(attr)) != 0 and attr.map_state == 2:
            ch = XClassHint()
            if x11.XGetClassHint(dpy, children[i], ctypes.byref(ch)) != 0:
                rc = ch.res_class.decode("utf-8", "ignore") if ch.res_class else ""
                if rc == "Mutara-dock":
                    vis = True
                    dock_geom = (attr.x, attr.y, attr.width, attr.height)
                    break
    if children:
        x11.XFree(children)
    if int(vis) == want or time.monotonic() >= deadline:
        break
    time.sleep(0.08)
x11.XCloseDisplay(dpy)
if int(vis) != want:
    r_ret, p_ret = ctypes.c_ulong(), ctypes.c_ulong()
    children = ctypes.POINTER(ctypes.c_ulong)()
    nchild = ctypes.c_uint()
    dpy2 = x11.XOpenDisplay(None)
    x11.XQueryTree(dpy2, x11.XDefaultRootWindow(dpy2), ctypes.byref(r_ret), ctypes.byref(p_ret), ctypes.byref(children), ctypes.byref(nchild))
    dbg = []
    for i in range(nchild.value):
        attr = XWindowAttributes()
        if x11.XGetWindowAttributes(dpy2, children[i], ctypes.byref(attr)) != 0 and attr.map_state == 2:
            ch = XClassHint()
            rc = ""
            if x11.XGetClassHint(dpy2, children[i], ctypes.byref(ch)) != 0 and ch.res_class:
                rc = ch.res_class.decode("utf-8", "ignore")
            dbg.append((hex(children[i]), rc, attr.x, attr.y, attr.width, attr.height, attr.override_redirect))
    x11.XCloseDisplay(dpy2)
    raise SystemExit(f"[{label}] Expected Mutara-dock visible={want}, got {int(vis)}; mapped={dbg}")
if want == 1 and dock_geom is not None:
    dx, dy, dw, dh = dock_geom
    assert dy + dh == 768 - 12, f"[{label}] Expected floating dock bottom at y=756 (12px gap), got geom={dock_geom}"
PY
}

wmctrl -s 0
wmctrl -i -a "\${WIN_B}"
xdotool mousemove 200 200
sleep 0.35
assert_dock_visible 1 "macos_dock_initial_floating"

# Unfocused background window (Alpha App) overlapping bottom dock zone must NOT hide dock while focused window (Beta) is clear
wmctrl -i -r "\${WIN_A}" -e 0,540,650,300,110
sleep 0.45
assert_dock_visible 1 "macos_dock_stays_visible_over_unfocused_overlap"

# Focusing Alpha App at bottom dock zone -> intelligent auto-hide hides Mutara-dock
wmctrl -i -a "\${WIN_A}"
sleep 0.45
assert_dock_visible 0 "macos_dock_autohide_on_focused_overlap"

# Touch bottom monitor edge (x=683, y=767) -> dock reveals over overlapping window
xdotool mousemove 683 767
sleep 0.40
assert_dock_visible 1 "macos_dock_bottom_edge_reveal"

# Switch back to mutara_top -> Mutara-dock unmaps immediately
sed -i 's/desktop_layout=macos_dock/desktop_layout=mutara_top/' "\${XDG_CONFIG_HOME}/mutara/desktop-ui.conf"
sleep 0.35
assert_dock_visible 0 "mutara_top_hides_dock"

# Live toggle touchpad_gestures false -> true exercises dynamic XInput 2.4 ungrab/re-grab cleanly
sed -i 's/touchpad_gestures=true/touchpad_gestures=false/' "\${XDG_CONFIG_HOME}/mutara/desktop-ui.conf"
sleep 0.25
sed -i 's/touchpad_gestures=false/touchpad_gestures=true/' "\${XDG_CONFIG_HOME}/mutara/desktop-ui.conf"
sleep 0.25
kill -0 "\${OSD_PID}" || { echo "FAIL: mutara-osd exited during live gesture config reload"; exit 1; }

kill "\${OSD_PID}" "\${APPS_PID}" "\${XFWM_PID}" 2>/dev/null || true
EOF
chmod +x "${SANDBOX}/e2e_runner.sh"

xvfb-run -a -s "-screen 0 1366x768x24" dbus-run-session -- "${SANDBOX}/e2e_runner.sh"
echo "ALL MUTARA-OSD X11 E2E TESTS PASSED."
