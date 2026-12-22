// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::package::model::PackageKind;
use crate::search::merger::UnifiedAppEntry;

#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
pub enum SearchScoreTier {
    ExactAppName = 1,
    ExactAppId = 2,
    ExactPackageId = 3,
    CuratedMatch = 4,
    PartialAppName = 5,
    DescriptionOrMetaMatch = 6,
    OtherRepoPackage = 7,
}

#[derive(Debug, Clone)]
pub(crate) struct PrecomputedTokens {
    pub id_lower: String,
    pub name_lower: String,
    pub package_ids_lower: Vec<String>,
    pub meta_blob_lower: String,
    pub desc_lower: String,
}

impl PrecomputedTokens {
    pub fn from_entry(entry: &UnifiedAppEntry) -> Self {
        let id_lower = entry.id.to_ascii_lowercase();
        let name_lower = entry.name.to_ascii_lowercase();
        let package_ids_lower: Vec<String> = entry
            .sources
            .iter()
            .map(|s| s.package_id.to_ascii_lowercase())
            .collect();

        let mut meta_parts = Vec::with_capacity(6);
        meta_parts.push(entry.summary.to_ascii_lowercase());
        if let Some(dev) = &entry.developer {
            meta_parts.push(dev.to_ascii_lowercase());
        }
        for cat in &entry.categories {
            meta_parts.push(cat.label().to_ascii_lowercase());
        }
        for rc in &entry.raw_categories {
            meta_parts.push(rc.to_ascii_lowercase());
        }

        Self {
            id_lower,
            name_lower,
            package_ids_lower,
            meta_blob_lower: meta_parts.join(" "),
            desc_lower: entry.description.to_ascii_lowercase(),
        }
    }
}

pub(crate) fn score_with_tokens(
    entry: &UnifiedAppEntry,
    tok: &PrecomputedTokens,
    query_norm: &str,
    tokens: &[&str],
) -> Option<(SearchScoreTier, i64)> {
    if query_norm.is_empty() {
        let tier = if entry.curated {
            SearchScoreTier::CuratedMatch
        } else if entry.kind == PackageKind::DesktopApp {
            SearchScoreTier::PartialAppName
        } else {
            SearchScoreTier::OtherRepoPackage
        };
        return Some((tier, tie_bonus(entry)));
    }

    let tier = if tok.name_lower == query_norm {
        SearchScoreTier::ExactAppName
    } else if tok.id_lower == query_norm {
        SearchScoreTier::ExactAppId
    } else if tok.package_ids_lower.iter().any(|p| p == query_norm) {
        SearchScoreTier::ExactPackageId
    } else {
        let all_match = tokens.iter().all(|t| {
            tok.name_lower.contains(t)
                || tok.id_lower.contains(t)
                || tok.package_ids_lower.iter().any(|p| p.contains(t))
                || tok.meta_blob_lower.contains(t)
                || tok.desc_lower.contains(t)
        });
        if !all_match {
            return None;
        }

        if entry.curated {
            SearchScoreTier::CuratedMatch
        } else if entry.kind != PackageKind::DesktopApp {
            SearchScoreTier::OtherRepoPackage
        } else if tok.name_lower.contains(query_norm)
            || tokens.iter().all(|t| tok.name_lower.contains(t))
        {
            SearchScoreTier::PartialAppName
        } else {
            SearchScoreTier::DescriptionOrMetaMatch
        }
    };

    let mut bonus = tie_bonus(entry);
    if tok.name_lower.starts_with(query_norm) {
        bonus += 400;
    }
    if tok
        .package_ids_lower
        .iter()
        .any(|p| p.starts_with(query_norm))
    {
        bonus += 250;
    }
    bonus -= (entry.name.len() as i64).min(80);
    Some((tier, bonus))
}

fn tie_bonus(entry: &UnifiedAppEntry) -> i64 {
    let mut b = 0i64;
    if entry.is_installed() {
        b += 300;
    }
    if entry.featured {
        b += 200;
    }
    if entry.recommended {
        b += 100;
    }
    if entry
        .sources
        .iter()
        .any(|s| s.availability.is_installable())
    {
        b += 150;
    }
    b
}

pub fn score_entry(entry: &UnifiedAppEntry, query_norm: &str) -> Option<(SearchScoreTier, i64)> {
    let q = query_norm.trim().to_ascii_lowercase();
    let tokens: Vec<&str> = q.split_whitespace().collect();
    let pre = PrecomputedTokens::from_entry(entry);
    score_with_tokens(entry, &pre, &q, &tokens)
}
