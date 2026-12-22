// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

#[cfg(feature = "gui")]
pub mod app;
pub mod catalog;
pub mod config;
pub mod error;
pub mod package;
pub mod search;
pub mod security;
#[cfg(feature = "gui")]
pub mod ui;
