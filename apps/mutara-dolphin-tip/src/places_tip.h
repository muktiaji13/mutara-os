// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti
// MutaraOS KDE Dolphin Places/Devices Mount Capacity Tooltip Hook.

#ifndef MUTARA_PLACES_TIP_H
#define MUTARA_PLACES_TIP_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

struct QPoint;
struct QRect;
class QWidget;

struct QArrayData {
    int ref;
    int size;
    unsigned int alloc_and_flags;
    std::ptrdiff_t offset;

    static QArrayData *sharedNull() noexcept {
        struct StaticEmpty {
            QArrayData header;
            std::uint16_t zero_pad;
        };
        static StaticEmpty empty{{-1, 0, 0, static_cast<std::ptrdiff_t>(sizeof(QArrayData))}, 0};
        return &empty.header;
    }
};

class QByteArray {
public:
    QArrayData *d;

    QByteArray() noexcept : d(QArrayData::sharedNull()) {}

    QByteArray(const QByteArray &other) noexcept
        : d(other.d ? other.d : QArrayData::sharedNull()) {
        int c = __atomic_load_n(&d->ref, __ATOMIC_RELAXED);
        if (c != -1 && c != 0) {
            __atomic_add_fetch(&d->ref, 1, __ATOMIC_RELAXED);
        }
    }

    QByteArray &operator=(const QByteArray &other) noexcept {
        if (this != &other) {
            release();
            d = other.d ? other.d : QArrayData::sharedNull();
            int c = __atomic_load_n(&d->ref, __ATOMIC_RELAXED);
            if (c != -1 && c != 0) {
                __atomic_add_fetch(&d->ref, 1, __ATOMIC_RELAXED);
            }
        }
        return *this;
    }

    ~QByteArray() noexcept {
        release();
    }

    const char *constData() const noexcept {
        if (!d || d->size <= 0) {
            return "";
        }
        return reinterpret_cast<const char *>(d) + d->offset;
    }

    int size() const noexcept {
        return d ? d->size : 0;
    }

    std::string toStdString() const {
        if (!d || d->size <= 0) {
            return std::string();
        }
        return std::string(reinterpret_cast<const char *>(d) + d->offset,
                           static_cast<std::size_t>(d->size));
    }

private:
    void release() noexcept;
};

class QString {
public:
    QArrayData *d;

    QString() noexcept : d(QArrayData::sharedNull()) {}

    QString(const QString &other) noexcept
        : d(other.d ? other.d : QArrayData::sharedNull()) {
        int c = __atomic_load_n(&d->ref, __ATOMIC_RELAXED);
        if (c != -1 && c != 0) {
            __atomic_add_fetch(&d->ref, 1, __ATOMIC_RELAXED);
        }
    }

    QString &operator=(const QString &other) noexcept {
        if (this != &other) {
            release();
            d = other.d ? other.d : QArrayData::sharedNull();
            int c = __atomic_load_n(&d->ref, __ATOMIC_RELAXED);
            if (c != -1 && c != 0) {
                __atomic_add_fetch(&d->ref, 1, __ATOMIC_RELAXED);
            }
        }
        return *this;
    }

    ~QString() noexcept {
        release();
    }

    static QString fromUtf8(const char *str, int size = -1);
    QByteArray toUtf8() const;

    std::string toStdString() const {
        if (!d || d->size <= 0) {
            return std::string();
        }
        return toUtf8().toStdString();
    }

private:
    void release() noexcept;
};

std::string mutara_format_mount_tooltip_with_tables(
    const std::string &raw_utf8,
    const char *mountinfo_path,
    const char *by_label_dir);

bool mutara_try_enrich_mount_tooltip(const QString &raw_text, std::string *out_utf8);
QString mutara_format_mount_tooltip(const QString &raw_text);

#endif
