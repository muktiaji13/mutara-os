## Summary

- What problem does this change solve, and how is it implemented?

## Verification Checklist

- [ ] `python3 -m unittest tests/test_repo_governance.py` passes
- [ ] `python3 -m unittest tests/test_design_system.py` passes (tokens, GTK3/4 CSS, Qt5 Dolphin QSS, stroke-free SVGs, zero emojis)
- [ ] `bash tests/test_v030_overlay_scripts.sh` & `bash tests/test_mutara_wine.sh` pass
- [ ] `make -C apps/mutara-greeter test` & `make -C apps/mutara-osd test` & `bash apps/mutara-osd/tests/test_osd_x11_e2e.sh` pass
- [ ] Zero background boot bloat introduced (`bluetooth`, `waydroid`, `wineserver`, auto-updaters remain `0 MB` at cold boot)
