// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti
// MutaraOS KDE Dolphin Places/Devices Mount Capacity Tooltip Hook.

#include "places_tip.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/statvfs.h>
#include <vector>

class QToolTip {
public:
    static void showText(const QPoint &pos, const QString &text, QWidget *w);
    static void showText(const QPoint &pos, const QString &text, QWidget *w, const QRect &rect);
    static void showText(const QPoint &pos, const QString &text, QWidget *w, const QRect &rect, int msecShowTime);
};

namespace {

using DeallocFn = void (*)(QArrayData *, std::size_t, std::size_t);
using FromUtf8Fn = QString (*)(const char *, int);
using ToUtf8Fn = QByteArray (*)(const QString &);

void qt_dealloc(QArrayData *d, std::size_t elem_size) noexcept {
    if (!d) {
        return;
    }
    static DeallocFn fn = reinterpret_cast<DeallocFn>(
        dlsym(RTLD_DEFAULT, "_ZN10QArrayData10deallocateEPS_mm"));
    if (fn) {
        fn(d, elem_size, alignof(QArrayData));
    }
}

void scrub_self_from_ld_preload() noexcept {
    const char *cur = std::getenv("LD_PRELOAD");
    if (!cur || !*cur) {
        return;
    }
    const char *needle = "libmutara-dolphin-places-tip.so";
    if (!std::strstr(cur, needle)) {
        return;
    }

    std::string rebuilt;
    std::string raw(cur);
    std::size_t i = 0;
    while (i < raw.size()) {
        while (i < raw.size() && (raw[i] == ':' || raw[i] == ' ')) {
            ++i;
        }
        std::size_t start = i;
        while (i < raw.size() && raw[i] != ':' && raw[i] != ' ') {
            ++i;
        }
        if (i > start) {
            std::string tok = raw.substr(start, i - start);
            if (tok.find(needle) == std::string::npos) {
                if (!rebuilt.empty()) {
                    rebuilt.push_back(':');
                }
                rebuilt += tok;
            }
        }
    }

    if (rebuilt.empty()) {
        unsetenv("LD_PRELOAD");
    } else {
        setenv("LD_PRELOAD", rebuilt.c_str(), 1);
    }
}

__attribute__((constructor))
void mutara_places_tip_ctor() {
    scrub_self_from_ld_preload();
}

std::string unescape_mountinfo_field(const std::string &in) {
    std::string out;
    out.reserve(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '\\' && i + 3 < in.size() &&
            in[i + 1] >= '0' && in[i + 1] <= '3' &&
            in[i + 2] >= '0' && in[i + 2] <= '7' &&
            in[i + 3] >= '0' && in[i + 3] <= '7') {
            int val = ((in[i + 1] - '0') << 6) |
                      ((in[i + 2] - '0') << 3) |
                      (in[i + 3] - '0');
            out.push_back(static_cast<char>(val));
            i += 3;
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

int hex_nibble(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

std::string unescape_udev_label(const std::string &in) {
    std::string out;
    out.reserve(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '\\' && i + 3 < in.size() && in[i + 1] == 'x') {
            int hi = hex_nibble(in[i + 2]);
            int lo = hex_nibble(in[i + 3]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 3;
                continue;
            }
        }
        out.push_back(in[i]);
    }
    return out;
}

bool is_pseudo_fstype(const std::string &fstype) {
    static const char *const kPseudo[] = {
        "proc", "sysfs", "devtmpfs", "devpts", "cgroup", "cgroup2",
        "pstore", "efivarfs", "bpf", "autofs", "mqueue", "hugetlbfs",
        "debugfs", "tracefs", "securityfs", "configfs", "fusectl", "nsfs",
    };
    for (const char *p : kPseudo) {
        if (fstype == p) {
            return true;
        }
    }
    return false;
}

struct MountMatch {
    bool found = false;
    std::string fstype;
    std::string source;
};

MountMatch lookup_mountpoint(const std::string &norm_path, const char *mountinfo_path) {
    MountMatch best;
    if (!mountinfo_path || !*mountinfo_path) {
        return best;
    }
    std::ifstream f(mountinfo_path);
    if (!f.is_open()) {
        return best;
    }

    std::string line;
    while (std::getline(f, line)) {
        std::size_t sep = line.find(" - ");
        if (sep == std::string::npos) {
            continue;
        }
        std::istringstream lhs(line.substr(0, sep));
        std::string f0, f1, f2, f3, raw_mp;
        if (!(lhs >> f0 >> f1 >> f2 >> f3 >> raw_mp)) {
            continue;
        }
        std::string mp = unescape_mountinfo_field(raw_mp);
        if (mp != norm_path) {
            continue;
        }

        std::istringstream rhs(line.substr(sep + 3));
        std::string fstype, raw_src;
        if (!(rhs >> fstype >> raw_src)) {
            continue;
        }
        if (norm_path != "/" && is_pseudo_fstype(fstype)) {
            continue;
        }
        best.found = true;
        best.fstype = fstype;
        best.source = unescape_mountinfo_field(raw_src);
    }
    return best;
}

std::string lookup_disk_label(const std::string &mount_source, const char *by_label_dir) {
    if (mount_source.empty() || mount_source[0] != '/' || !by_label_dir || !*by_label_dir) {
        return std::string();
    }
    char src_real[PATH_MAX];
    if (!realpath(mount_source.c_str(), src_real)) {
        return std::string();
    }

    DIR *dir = opendir(by_label_dir);
    if (!dir) {
        return std::string();
    }

    std::string matched;
    while (struct dirent *ent = readdir(dir)) {
        if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        std::string candidate = std::string(by_label_dir) + "/" + ent->d_name;
        char lbl_real[PATH_MAX];
        if (realpath(candidate.c_str(), lbl_real) && std::strcmp(src_real, lbl_real) == 0) {
            std::string decoded = unescape_udev_label(ent->d_name);
            if (!decoded.empty() && decoded != "NO_LABEL") {
                matched = decoded;
                break;
            }
        }
    }
    closedir(dir);
    return matched;
}

std::string format_bytes_binary(std::uint64_t bytes) {
    char buf[64];
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = 1024.0 * 1024.0;
    constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
    constexpr double kTiB = 1024.0 * 1024.0 * 1024.0 * 1024.0;

    double b = static_cast<double>(bytes);
    if (bytes >= (1ULL << 40)) {
        std::snprintf(buf, sizeof(buf), "%.2f TiB", b / kTiB);
    } else if (bytes >= (1ULL << 30)) {
        std::snprintf(buf, sizeof(buf), "%.1f GiB", b / kGiB);
    } else if (bytes >= (1ULL << 20)) {
        std::snprintf(buf, sizeof(buf), "%.1f MiB", b / kMiB);
    } else {
        std::snprintf(buf, sizeof(buf), "%.1f KiB", b / kKiB);
    }
    return std::string(buf);
}

thread_local bool g_in_tooltip_hook = false;

} // namespace

void QByteArray::release() noexcept {
    if (!d) {
        return;
    }
    int c = __atomic_load_n(&d->ref, __ATOMIC_RELAXED);
    if (c == -1) {
        return;
    }
    if (c == 0 || __atomic_sub_fetch(&d->ref, 1, __ATOMIC_ACQ_REL) == 0) {
        qt_dealloc(d, 1);
    }
}

void QString::release() noexcept {
    if (!d) {
        return;
    }
    int c = __atomic_load_n(&d->ref, __ATOMIC_RELAXED);
    if (c == -1) {
        return;
    }
    if (c == 0 || __atomic_sub_fetch(&d->ref, 1, __ATOMIC_ACQ_REL) == 0) {
        qt_dealloc(d, 2);
    }
}

QString QString::fromUtf8(const char *str, int size) {
    if (!str) {
        return QString();
    }
    static FromUtf8Fn fn = reinterpret_cast<FromUtf8Fn>(
        dlsym(RTLD_DEFAULT, "_ZN7QString15fromUtf8_helperEPKci"));
    if (!fn) {
        return QString();
    }
    int len = size < 0 ? static_cast<int>(std::strlen(str)) : size;
    return fn(str, len);
}

QByteArray QString::toUtf8() const {
    static ToUtf8Fn fn = reinterpret_cast<ToUtf8Fn>(
        dlsym(RTLD_DEFAULT, "_ZN7QString13toUtf8_helperERKS_"));
    if (!fn) {
        return QByteArray();
    }
    return fn(*this);
}

std::string mutara_format_mount_tooltip_with_tables(
    const std::string &raw_utf8,
    const char *mountinfo_path,
    const char *by_label_dir) {
    if (raw_utf8.empty() || raw_utf8[0] != '/' || raw_utf8.find('\n') != std::string::npos) {
        return raw_utf8;
    }

    std::string norm = raw_utf8;
    while (norm.size() > 1 && norm.back() == '/') {
        norm.pop_back();
    }

    MountMatch mm = lookup_mountpoint(norm, mountinfo_path);
    if (!mm.found) {
        return raw_utf8;
    }

    struct statvfs st {};
    if (statvfs(norm.c_str(), &st) != 0 || st.f_blocks == 0) {
        return raw_utf8;
    }

    std::uint64_t frsize = st.f_frsize ? static_cast<std::uint64_t>(st.f_frsize)
                                       : static_cast<std::uint64_t>(st.f_bsize);
    std::uint64_t total_bytes = static_cast<std::uint64_t>(st.f_blocks) * frsize;
    std::uint64_t free_bytes = static_cast<std::uint64_t>(st.f_bavail) * frsize;
    if (total_bytes == 0) {
        return raw_utf8;
    }
    if (free_bytes > total_bytes) {
        free_bytes = total_bytes;
    }
    std::uint64_t used_bytes = total_bytes - free_bytes;
    int pct_used = static_cast<int>(
        (static_cast<double>(used_bytes) * 100.0 / static_cast<double>(total_bytes)) + 0.5);
    if (pct_used < 0) {
        pct_used = 0;
    } else if (pct_used > 100) {
        pct_used = 100;
    }

    std::string label = lookup_disk_label(mm.source, by_label_dir);
    if (label.empty()) {
        if (norm == "/") {
            label = "root";
        } else {
            std::size_t slash = norm.find_last_of('/');
            label = (slash != std::string::npos && slash + 1 < norm.size())
                        ? norm.substr(slash + 1)
                        : norm;
        }
    }

    return label + " (" + norm + ")\n" +
           format_bytes_binary(free_bytes) + " free of " +
           format_bytes_binary(total_bytes) + " (" +
           std::to_string(pct_used) + "% used)";
}

bool mutara_try_enrich_mount_tooltip(const QString &raw_text, std::string *out_utf8) {
    std::string raw_utf8 = raw_text.toStdString();
    if (raw_utf8.empty() || raw_utf8[0] != '/' || raw_utf8.find('\n') != std::string::npos) {
        return false;
    }
    std::string formatted = mutara_format_mount_tooltip_with_tables(
        raw_utf8, "/proc/self/mountinfo", "/dev/disk/by-label");
    if (formatted == raw_utf8) {
        return false;
    }
    if (out_utf8) {
        *out_utf8 = std::move(formatted);
    }
    return true;
}

QString mutara_format_mount_tooltip(const QString &raw_text) {
    std::string formatted;
    if (!mutara_try_enrich_mount_tooltip(raw_text, &formatted)) {
        return raw_text;
    }
    return QString::fromUtf8(formatted.c_str(), static_cast<int>(formatted.size()));
}

void QToolTip::showText(const QPoint &pos, const QString &text, QWidget *w) {
    using RealFn = void (*)(const QPoint &, const QString &, QWidget *);
    static RealFn real_fn = reinterpret_cast<RealFn>(
        dlsym(RTLD_NEXT, "_ZN8QToolTip8showTextERK6QPointRK7QStringP7QWidget"));
    if (!real_fn) {
        return;
    }
    if (g_in_tooltip_hook) {
        real_fn(pos, text, w);
        return;
    }
    g_in_tooltip_hook = true;
    std::string formatted;
    if (mutara_try_enrich_mount_tooltip(text, &formatted)) {
        QString enriched = QString::fromUtf8(formatted.c_str(), static_cast<int>(formatted.size()));
        real_fn(pos, enriched, w);
    } else {
        real_fn(pos, text, w);
    }
    g_in_tooltip_hook = false;
}

void QToolTip::showText(const QPoint &pos, const QString &text, QWidget *w, const QRect &rect) {
    using RealFn = void (*)(const QPoint &, const QString &, QWidget *, const QRect &);
    static RealFn real_fn = reinterpret_cast<RealFn>(
        dlsym(RTLD_NEXT, "_ZN8QToolTip8showTextERK6QPointRK7QStringP7QWidgetRK5QRect"));
    if (!real_fn) {
        return;
    }
    if (g_in_tooltip_hook) {
        real_fn(pos, text, w, rect);
        return;
    }
    g_in_tooltip_hook = true;
    std::string formatted;
    if (mutara_try_enrich_mount_tooltip(text, &formatted)) {
        QString enriched = QString::fromUtf8(formatted.c_str(), static_cast<int>(formatted.size()));
        real_fn(pos, enriched, w, rect);
    } else {
        real_fn(pos, text, w, rect);
    }
    g_in_tooltip_hook = false;
}

void QToolTip::showText(const QPoint &pos, const QString &text, QWidget *w, const QRect &rect, int msecShowTime) {
    using RealFn = void (*)(const QPoint &, const QString &, QWidget *, const QRect &, int);
    static RealFn real_fn = reinterpret_cast<RealFn>(
        dlsym(RTLD_NEXT, "_ZN8QToolTip8showTextERK6QPointRK7QStringP7QWidgetRK5QRecti"));
    if (!real_fn) {
        return;
    }
    if (g_in_tooltip_hook) {
        real_fn(pos, text, w, rect, msecShowTime);
        return;
    }
    g_in_tooltip_hook = true;
    std::string formatted;
    if (mutara_try_enrich_mount_tooltip(text, &formatted)) {
        QString enriched = QString::fromUtf8(formatted.c_str(), static_cast<int>(formatted.size()));
        real_fn(pos, enriched, w, rect, msecShowTime);
    } else {
        real_fn(pos, text, w, rect, msecShowTime);
    }
    g_in_tooltip_hook = false;
}
