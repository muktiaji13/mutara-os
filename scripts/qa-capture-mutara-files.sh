#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"

export NO_AT_BRIDGE=1
export GTK_A11Y=none
export GSK_RENDERER=cairo
export LIBGL_ALWAYS_SOFTWARE=1

cargo build --offline --manifest-path "${MUTARA_REPO_ROOT}/apps/mutara-files/Cargo.toml" --bin mutara-files
BIN="${CARGO_TARGET_DIR}/debug/mutara-files"

DEMO_DIR="${MUTARA_BUILD_ROOT}/tmp/mutara-files-showcase"
rm -rf "${DEMO_DIR}"
mkdir -p "${DEMO_DIR}/home/Desktop" "${DEMO_DIR}/home/Documents" "${DEMO_DIR}/home/Downloads" "${DEMO_DIR}/home/Projects/MutaraOS/design-system" "${DEMO_DIR}/home/Projects/MutaraOS/scripts" "${DEMO_DIR}/cfg/mutara-files"
cat > "${DEMO_DIR}/cfg/mutara-files/config.toml" <<'EOF'
show_info_panel = true
show_preview_panel = true
enable_thumbnails = true
EOF
cat > "${DEMO_DIR}/home/Projects/architecture.rs" <<'EOF'
// MutaraOS Centralized Design System Runtime
pub struct DesignTokens {
    pub bg_primary: &'static str,
    pub accent_primary: &'static str,
}
EOF
printf '# MutaraOS Roadmap\nAll 12 QA checks active.\n' > "${DEMO_DIR}/home/Projects/ROADMAP.md"
tar -czf "${DEMO_DIR}/home/Projects/mutara-sdk-0.1.0.tar.gz" -C "${DEMO_DIR}/home/Projects" ROADMAP.md
# Wide 1200x320 banner PNG to verify strict 64x64 thumbnail frame clamping
python3 - "${DEMO_DIR}/home/Projects/mutara_banner_1200x320.png" <<'PY'
import sys
from PIL import Image, ImageDraw
img = Image.new("RGB", (1200, 320), (24, 34, 53))
d = ImageDraw.Draw(img)
d.rectangle([20, 20, 1180, 300], outline=(59, 130, 246), width=8)
d.rectangle([120, 110, 1080, 210], fill=(37, 99, 235))
img.save(sys.argv[1])
PY

# Ready binary path
: "${BIN:=${CARGO_TARGET_DIR}/debug/mutara-files}"

capture_at_res() {
  local res="$1"
  local w_cfg="$2"
  local h_cfg="$3"
  local max_flag="$4"
  local out_png="$5"
  cat > "${DEMO_DIR}/cfg/mutara-files/config.toml" <<EOF
show_info_panel = true
show_preview_panel = true
enable_thumbnails = true
window_width = ${w_cfg}
window_height = ${h_cfg}
EOF
  mkdir -p "${DEMO_DIR}/home/.themes" "${DEMO_DIR}/home/.icons"
  ln -sfn "${MUTARA_BUILD_ROOT}/design-out/usr/share/themes/Mutara-Dark" "${DEMO_DIR}/home/.themes/Mutara-Dark"
  ln -sfn "${MUTARA_BUILD_ROOT}/design-out/usr/share/icons/Mutara-Icons" "${DEMO_DIR}/home/.icons/Mutara-Icons"

  HOME="${DEMO_DIR}/home" \
  XDG_CONFIG_HOME="${DEMO_DIR}/cfg" \
  XDG_DATA_HOME="${DEMO_DIR}/data" \
  XDG_CACHE_HOME="${DEMO_DIR}/cache" \
  GTK_THEME="Mutara-Dark" \
  BANYUX_FILES_NON_UNIQUE=1 \
  xvfb-run -a -s "-screen 0 ${res}x24" bash -c "
    xfwm4 --compositor=off >/dev/null 2>&1 &
    WM_PID=\$!
    sleep 0.5
    '${BIN}' ${max_flag} --demo-icons '${DEMO_DIR}/home/Projects' --screenshot-out '${out_png}' --quit-after-ms 1600
    kill \${WM_PID} 2>/dev/null || true
  "
  echo "CAPTURED: ${out_png}"
}

capture_at_res "1366x768" 1366 738 "--maximize" "${MUTARA_BUILD_ROOT}/qa-screenshots/phase1-mutara-files-1366x768.png"
capture_at_res "1024x700" 900 600 "--no-maximize" "${MUTARA_BUILD_ROOT}/qa-screenshots/phase1-mutara-files-900x600.png"
