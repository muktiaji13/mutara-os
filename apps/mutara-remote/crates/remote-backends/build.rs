// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

fn main() {
    println!("cargo:rerun-if-changed=csrc/codec_shim.c");
    println!("cargo:rerun-if-changed=csrc/x11_capture_shim.c");
    println!("cargo:rerun-if-changed=csrc/x11_input_shim.c");

    let mut build = cc::Build::new();
    build
        .file("csrc/codec_shim.c")
        .file("csrc/x11_capture_shim.c")
        .file("csrc/x11_input_shim.c")
        .opt_level(2)
        .warnings(false);

    for pkg in [
        "openh264",
        "libturbojpeg",
        "libzstd",
        "x11",
        "xext",
        "xdamage",
        "xfixes",
        "xrandr",
        "xtst",
    ] {
        match pkg_config::Config::new().probe(pkg) {
            Ok(lib) => {
                for inc in &lib.include_paths {
                    build.include(inc);
                }
            }
            Err(e) => match pkg {
                "openh264" => println!("cargo:rustc-link-lib=openh264"),
                "libturbojpeg" => println!("cargo:rustc-link-lib=turbojpeg"),
                "libzstd" => println!("cargo:rustc-link-lib=zstd"),
                _ => panic!("Required system library '{pkg}' missing via pkg-config: {e}"),
            },
        }
    }

    build.compile("bdr_backends_shim");
}
