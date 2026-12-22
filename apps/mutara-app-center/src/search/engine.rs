// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::schema::CatalogCategory;
use crate::package::model::{BackendKind, PackageKind};
use crate::search::merger::UnifiedAppEntry;
use crate::search::ranking::{score_with_tokens, PrecomputedTokens, SearchScoreTier};
use std::collections::HashMap;

#[derive(Debug, Clone, Default)]
pub struct SearchFilter {
    pub query: String,
    pub category: Option<CatalogCategory>,
    pub backend: Option<BackendKind>,
    pub include_all_packages: bool,
    pub installed_only: bool,
}

pub struct SearchEngine {
    entries: Vec<UnifiedAppEntry>,
    tokens: Vec<PrecomputedTokens>,
    by_id: HashMap<String, usize>,
}

impl SearchEngine {
    pub fn new(entries: Vec<UnifiedAppEntry>) -> Self {
        let tokens: Vec<PrecomputedTokens> =
            entries.iter().map(PrecomputedTokens::from_entry).collect();
        let by_id: HashMap<String, usize> = entries
            .iter()
            .enumerate()
            .map(|(i, e)| (e.id.clone(), i))
            .collect();
        Self {
            entries,
            tokens,
            by_id,
        }
    }

    pub fn entries(&self) -> &[UnifiedAppEntry] {
        &self.entries
    }

    pub fn search(&self, filter: &SearchFilter) -> Vec<&UnifiedAppEntry> {
        let q = filter.query.trim().to_ascii_lowercase();
        let q_tokens: Vec<&str> = q.split_whitespace().collect();

        let mut scored: Vec<(SearchScoreTier, i64, usize)> = Vec::new();
        for (idx, entry) in self.entries.iter().enumerate() {
            if !filter.include_all_packages && entry.kind != PackageKind::DesktopApp {
                continue;
            }
            if filter.installed_only && !entry.is_installed() {
                continue;
            }
            if let Some(cat) = filter.category {
                if !entry.categories.contains(&cat) {
                    continue;
                }
            }
            if let Some(bk) = filter.backend {
                if !entry.sources.iter().any(|s| s.backend == bk) {
                    continue;
                }
            }
            if let Some((tier, bonus)) = score_with_tokens(entry, &self.tokens[idx], &q, &q_tokens)
            {
                scored.push((tier, bonus, idx));
            }
        }

        scored.sort_by(|a, b| {
            a.0.cmp(&b.0)
                .then_with(|| b.1.cmp(&a.1))
                .then_with(|| self.entries[a.2].name.cmp(&self.entries[b.2].name))
        });

        scored
            .into_iter()
            .map(|(_, _, idx)| &self.entries[idx])
            .collect()
    }

    pub fn by_category(&self, cat: CatalogCategory) -> Vec<&UnifiedAppEntry> {
        self.search(&SearchFilter {
            category: Some(cat),
            include_all_packages: false,
            ..SearchFilter::default()
        })
    }

    pub fn featured(&self) -> Vec<&UnifiedAppEntry> {
        self.entries.iter().filter(|e| e.featured).collect()
    }

    pub fn recommended(&self) -> Vec<&UnifiedAppEntry> {
        self.entries.iter().filter(|e| e.recommended).collect()
    }

    pub fn get_by_id(&self, app_id: &str) -> Option<&UnifiedAppEntry> {
        self.by_id.get(app_id).map(|&idx| &self.entries[idx])
    }
}
