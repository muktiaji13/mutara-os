// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti
//
// Lightweight GObject model item wrapping `FileEntry` for GTK4's virtualized
// `gio::ListStore` + `gtk4::ColumnView` / `gtk4::GridView` views.

use files_core::fs_listing::{EntryCategory, FileEntry};
use glib::subclass::prelude::*;
use std::cell::{Cell, RefCell};
use std::path::PathBuf;

mod imp {
    use super::*;

    #[derive(Default)]
    pub struct FileEntryObject {
        pub entry: RefCell<Option<FileEntry>>,
        pub cut_pending: Cell<bool>,
    }

    #[glib::object_subclass]
    impl ObjectSubclass for FileEntryObject {
        const NAME: &'static str = "BanyuxFileEntryObject";
        type Type = super::FileEntryObject;
    }

    impl ObjectImpl for FileEntryObject {}
}

glib::wrapper! {
    pub struct FileEntryObject(ObjectSubclass<imp::FileEntryObject>);
}

impl FileEntryObject {
    pub fn new(entry: FileEntry) -> Self {
        Self::new_with_cut(entry, false)
    }

    pub fn new_with_cut(entry: FileEntry, is_cut_pending: bool) -> Self {
        let obj: Self = glib::Object::new();
        *obj.imp().entry.borrow_mut() = Some(entry);
        obj.imp().cut_pending.set(is_cut_pending);
        obj
    }

    pub fn is_cut_pending(&self) -> bool {
        self.imp().cut_pending.get()
    }

    pub fn entry(&self) -> FileEntry {
        self.imp()
            .entry
            .borrow()
            .clone()
            .unwrap_or_else(|| FileEntry {
                name: String::new(),
                path: PathBuf::new(),
                category: EntryCategory::RegularFile,
                mime_type: "application/octet-stream".to_string(),
                size_bytes: 0,
                folder_item_count: None,
                modified_epoch: 0,
                accessed_epoch: 0,
                created_epoch: None,
                mode_raw: 0o644,
                permissions_rwx: "-rw-r--r--".to_string(),
                owner_uid: 0,
                group_gid: 0,
                owner_name: String::new(),
                group_name: String::new(),
                is_dir: false,
                is_hidden: false,
                is_symlink: false,
                is_broken_symlink: false,
                symlink_target: None,
                is_special_file: false,
                trash_id: None,
                trash_original_path: None,
            })
    }
}
