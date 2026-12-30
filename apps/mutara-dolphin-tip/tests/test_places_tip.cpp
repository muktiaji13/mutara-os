// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti

#include "places_tip.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <fstream>
#include <iostream>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv) {
    assert(argc >= 2);
    const char *so_path = argv[1];

    // 1. Live root mountpoint "/" must be enriched with label + capacity summary
    QString null_q;
    assert(mutara_format_mount_tooltip(null_q).toStdString().empty());

    QString root_in = QString::fromUtf8("/");
    assert(root_in.toStdString() == "/");
    QString root_out = mutara_format_mount_tooltip(root_in);
    std::string root_s = root_out.toStdString();
    if (root_s.find("root (/)\n") == std::string::npos ||
        root_s.find(" free of ") == std::string::npos ||
        root_s.find("% used)") == std::string::npos) {
        std::cerr << "FAIL: expected enriched root tooltip, got: [" << root_s << "]\n";
        return 1;
    }

    // 2. Non-mountpoint paths, plain UI tooltips, and already-enriched strings must pass unchanged
    for (const char *unchanged : {
             "",
             "Split",
             "Open Menu",
             "/usr/bin",
             "/nonexistent/mutara/mount",
             "root (/)\n100.0 GiB free of 200.0 GiB (50% used)",
         }) {
        QString qin = QString::fromUtf8(unchanged);
        QString qout = mutara_format_mount_tooltip(qin);
        if (qout.toStdString() != std::string(unchanged)) {
            std::cerr << "FAIL: expected unchanged [" << unchanged << "], got ["
                      << qout.toStdString() << "]\n";
            return 1;
        }
    }

    // 3. Synthetic mountinfo + by-label table (including octal \040 escaped space)
    char tmp_tpl[] = "/tmp/mutara-tip-test.XXXXXX";
    char *tmp_dir = mkdtemp(tmp_tpl);
    assert(tmp_dir != nullptr);
    std::string base(tmp_dir);
    std::string mnt_space = base + "/My USB";
    std::string dev_dir = base + "/dev";
    std::string label_dir = base + "/by-label";
    assert(mkdir(mnt_space.c_str(), 0755) == 0);
    assert(mkdir(dev_dir.c_str(), 0755) == 0);
    assert(mkdir(label_dir.c_str(), 0755) == 0);

    std::string fake_dev = dev_dir + "/sdb1";
    {
        std::ofstream f(fake_dev);
        f << "block\n";
    }
    std::string label_link = label_dir + "/banyux_usb";
    assert(symlink(fake_dev.c_str(), label_link.c_str()) == 0);

    std::string mountinfo_file = base + "/mountinfo";
    {
        std::ofstream mf(mountinfo_file);
        mf << "901 31 8:17 / " << base << "/My\\040USB rw,relatime shared:1 - ext4 "
           << fake_dev << " rw\n";
    }

    std::string usb_out = mutara_format_mount_tooltip_with_tables(
        mnt_space, mountinfo_file.c_str(), label_dir.c_str());
    std::string expected_prefix = "banyux_usb (" + mnt_space + ")\n";
    if (usb_out.find(expected_prefix) != 0 || usb_out.find(" free of ") == std::string::npos) {
        std::cerr << "FAIL: expected prefix [" << expected_prefix << "], got [" << usb_out << "]\n";
        return 1;
    }

    // Cleanup temp dir
    unlink(label_link.c_str());
    unlink(fake_dev.c_str());
    unlink(mountinfo_file.c_str());
    rmdir(label_dir.c_str());
    rmdir(dev_dir.c_str());
    rmdir(mnt_space.c_str());
    rmdir(base.c_str());

    // 4. Shared library must export all 3 QToolTip::showText C++ ABI entrypoints
    void *h = dlopen(so_path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        std::cerr << "FAIL: dlopen failed: " << dlerror() << "\n";
        return 1;
    }
    for (const char *sym : {
             "_ZN8QToolTip8showTextERK6QPointRK7QStringP7QWidget",
             "_ZN8QToolTip8showTextERK6QPointRK7QStringP7QWidgetRK5QRect",
             "_ZN8QToolTip8showTextERK6QPointRK7QStringP7QWidgetRK5QRecti",
         }) {
        if (!dlsym(h, sym)) {
            std::cerr << "FAIL: missing exported hook symbol " << sym << "\n";
            dlclose(h);
            return 1;
        }
    }
    dlclose(h);

    // 5. Constructor must scrub libmutara-dolphin-places-tip.so from LD_PRELOAD so child processes stay clean
    std::string cmd = std::string("LD_PRELOAD='") + so_path + "' /usr/bin/printenv LD_PRELOAD >/dev/null 2>&1";
    int env_rc = std::system(cmd.c_str());
    if (env_rc == 0) {
        std::cerr << "FAIL: expected LD_PRELOAD to be scrubbed once loaded into target process\n";
        return 1;
    }

    // 6. Unsharable Qt5 QString (ref == 0) on non-mountpoint must return false without copying or freeing d
    struct UnsharableBuf {
        QArrayData hdr;
        char16_t chars[6];
    } unsh = {{0, 5, 0, static_cast<std::ptrdiff_t>(sizeof(QArrayData))}, {u'S', u'p', u'l', u'i', u't', 0}};
    QString unsh_q;
    unsh_q.d = &unsh.hdr;
    std::string out_enriched;
    bool changed = mutara_try_enrich_mount_tooltip(unsh_q, &out_enriched);
    unsh_q.d = QArrayData::sharedNull(); // detach stack buffer before destructor runs
    if (changed || unsh.hdr.ref != 0) {
        std::cerr << "FAIL: unsharable non-mountpoint QString must not be marked changed or mutated\n";
        return 1;
    }

    std::cout << "ALL MUTARA DOLPHIN PLACES TIP TESTS PASSED.\n";
    return 0;
}
