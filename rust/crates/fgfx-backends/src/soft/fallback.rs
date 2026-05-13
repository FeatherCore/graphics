//! FGFX source note / FGFX 源码说明:
//! Rust software oracle renderer and generated-vector test surface.
//! Rust 软件 oracle 渲染器及生成 vector 测试入口。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::*;

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct ExecutorStats {
    pub native_soft_emulated_passes: u32,
    pub independent_fallback_passes: u32,
    pub ordered_direct_passes: u32,
    pub unsupported_passes: u32,
    pub layer_passes: u32,
    pub layer_fallback_passes: u32,
    pub fallback_downgrades: u32,
    pub executed_path_fallbacks: u32,
    pub downgraded_unsafe_fallbacks: u32,
    pub scratch_downgrades: u32,
    pub cache_hits: u32,
    pub cache_misses: u32,
    pub cache_stores: u32,
    pub cache_evictions: u32,
    pub cache_store_failures: u32,
    pub cache_policy_bypasses: u32,
    pub cache_policy_rejects: u32,
    pub cache_policy_pinned_skips: u32,
    pub cache_policy_budget_failures: u32,
    pub cache_bytes_used: usize,
    pub temporary_bytes_used: u32,
    pub high_watermark: usize,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PlannedRenderError {
    pub error: FgfxError,
    pub stats: ExecutorStats,
}

impl PlannedRenderError {
    pub const fn status(&self) -> FgfxStatus {
        self.error.status
    }

    pub const fn message(&self) -> &'static str {
        self.error.message
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FallbackCacheEntry {
    pub valid: bool,
    pub cache_key: u64,
    pub cache_hint: FallbackCacheHint,
    pub bounds: Rect,
    pub format: Format,
    pub stride: u32,
    pub byte_size: usize,
    pub last_used_frame: u32,
    pub pixel_offset: usize,
    pub dependent_resource_id: u64,
    pub cache_class: CacheClass,
    pub cache_priority: CachePriority,
}

#[derive(Clone, Debug)]
pub struct FallbackCache {
    entries: Vec<FallbackCacheEntry>,
    entry_capacity: usize,
    pixels: Vec<u8>,
    pixels_used: usize,
    frame_counter: u32,
    policy: Option<CachePolicy>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum CacheStoreResult {
    Stored,
    StoredWithEviction,
    Failed,
    PolicyBypass,
    PolicyReject,
    PolicyPinnedSkip,
    PolicyBudgetFailure,
}

impl FallbackCache {
    pub fn new(byte_capacity: usize, entry_capacity: usize) -> Self {
        Self {
            entries: Vec::with_capacity(entry_capacity),
            entry_capacity,
            pixels: vec![0; byte_capacity],
            pixels_used: 0,
            frame_counter: 0,
            policy: None,
        }
    }

    pub fn clear(&mut self) {
        self.entries.clear();
        self.pixels_used = 0;
        self.frame_counter = 0;
    }

    pub fn set_policy(&mut self, policy: CachePolicy) {
        self.policy = Some(policy);
    }

    pub fn clear_policy(&mut self) {
        self.policy = None;
    }

    pub fn bytes_used(&self) -> usize {
        self.pixels_used
    }

    pub fn invalidate_resource(&mut self, resource_id: u64) {
        if resource_id == 0 {
            return;
        }

        for entry in &mut self.entries {
            if entry.valid && entry.dependent_resource_id == resource_id {
                entry.valid = false;
            }
        }
    }

    pub(super) fn begin_frame(&mut self) {
        self.frame_counter = self.frame_counter.wrapping_add(1);
    }

    pub(super) fn cacheable_surface(surface: &FallbackSurface) -> bool {
        surface.cache_key_stable
            && surface.cache_key != 0
            && matches!(
                surface.cache_hint,
                FallbackCacheHint::StaticCommand | FallbackCacheHint::ExternalResourceDependent
            )
    }

    fn fallback_policy(&self) -> Option<CachePolicy> {
        self.policy
            .filter(|policy| policy.cache_class == CacheClass::FallbackSurface)
    }

    fn entry_budget(&self, policy: CachePolicy) -> usize {
        if policy.entry_budget == 0 {
            self.entry_capacity
        } else {
            policy.entry_budget.min(self.entry_capacity)
        }
    }

    fn byte_budget(&self, policy: CachePolicy) -> usize {
        if policy.byte_budget == 0 {
            self.pixels.len()
        } else {
            policy.byte_budget.min(self.pixels.len())
        }
    }

    fn class_usage(&self, cache_class: CacheClass) -> (usize, usize, usize) {
        self.entries
            .iter()
            .filter(|entry| entry.valid && entry.cache_class == cache_class)
            .fold((0usize, 0usize, 0usize), |(count, bytes, pinned), entry| {
                (
                    count + 1,
                    bytes + entry.byte_size,
                    pinned + usize::from(entry.cache_priority == CachePriority::Pinned),
                )
            })
    }

    pub(super) fn lookup(&mut self, surface: &FallbackSurface) -> Option<Surface> {
        if !Self::cacheable_surface(surface) {
            return None;
        }

        for entry in &mut self.entries {
            if !entry.valid
                || entry.cache_key != surface.cache_key
                || entry.cache_hint != surface.cache_hint
                || entry.dependent_resource_id != surface.dependent_resource_id
                || entry.bounds != surface.bounds
                || entry.format != surface.format
                || entry.stride != surface.stride
                || entry.byte_size != surface.estimated_bytes as usize
            {
                continue;
            }

            let start = entry.pixel_offset;
            let end = start + entry.byte_size;
            entry.last_used_frame = self.frame_counter;
            let bounds = surface.bounds.normalize();
            return Some(Surface {
                width: bounds.w as u32,
                height: bounds.h as u32,
                stride: surface.stride,
                format: surface.format,
                pixels: self.pixels[start..end].to_vec(),
                depth: None,
                stencil: None,
                state: SurfaceState::empty(),
                resource_id: 0,
                generation: 0,
                resource_slot: None,
            });
        }

        None
    }

    fn select_store_entry(&mut self, byte_size: usize) -> Option<(usize, bool)> {
        if self.entry_capacity == 0 || byte_size > self.pixels.len() {
            return None;
        }

        if let Some(index) = self
            .entries
            .iter()
            .position(|entry| !entry.valid && entry.byte_size >= byte_size)
        {
            return Some((index, false));
        }

        if self.entries.len() < self.entry_capacity
            && self.pixels_used + byte_size <= self.pixels.len()
        {
            let index = self.entries.len();
            let pixel_offset = self.pixels_used;
            self.pixels_used += byte_size;
            self.entries.push(FallbackCacheEntry {
                valid: false,
                cache_key: 0,
                cache_hint: FallbackCacheHint::None,
                bounds: Rect::default(),
                format: Format::Rgba8888,
                stride: 0,
                byte_size,
                last_used_frame: 0,
                pixel_offset,
                dependent_resource_id: 0,
                cache_class: CacheClass::FallbackSurface,
                cache_priority: CachePriority::Normal,
            });
            return Some((index, false));
        }

        self.entries
            .iter()
            .enumerate()
            .filter(|(_, entry)| entry.valid && entry.byte_size >= byte_size)
            .min_by_key(|(_, entry)| entry.last_used_frame)
            .map(|(index, _)| (index, true))
    }

    fn select_policy_store_entry(
        &mut self,
        byte_size: usize,
        policy: CachePolicy,
    ) -> Result<(usize, bool), CacheStoreResult> {
        if self.entry_capacity == 0 || byte_size > self.pixels.len() {
            return Err(CacheStoreResult::Failed);
        }

        if !policy.allow_store {
            return Err(CacheStoreResult::PolicyBypass);
        }

        let entry_budget = self.entry_budget(policy);
        let byte_budget = self.byte_budget(policy);
        if entry_budget == 0 || byte_size > byte_budget {
            return Err(CacheStoreResult::PolicyBudgetFailure);
        }

        let (class_count, class_bytes, pinned_count) =
            self.class_usage(CacheClass::FallbackSurface);
        if class_count < entry_budget && class_bytes + byte_size <= byte_budget {
            if let Some(index) = self
                .entries
                .iter()
                .position(|entry| !entry.valid && entry.byte_size >= byte_size)
            {
                return Ok((index, false));
            }

            if self.entries.len() < self.entry_capacity
                && self.pixels_used + byte_size <= self.pixels.len()
            {
                let index = self.entries.len();
                let pixel_offset = self.pixels_used;
                self.pixels_used += byte_size;
                self.entries.push(FallbackCacheEntry {
                    valid: false,
                    cache_key: 0,
                    cache_hint: FallbackCacheHint::None,
                    bounds: Rect::default(),
                    format: Format::Rgba8888,
                    stride: 0,
                    byte_size,
                    last_used_frame: 0,
                    pixel_offset,
                    dependent_resource_id: 0,
                    cache_class: CacheClass::FallbackSurface,
                    cache_priority: policy.default_priority,
                });
                return Ok((index, false));
            }
        }

        if !policy.allow_evict {
            return Err(CacheStoreResult::PolicyReject);
        }

        let victim = self
            .entries
            .iter()
            .enumerate()
            .filter(|(_, entry)| {
                if !entry.valid
                    || entry.cache_class != CacheClass::FallbackSurface
                    || entry.cache_priority == CachePriority::Pinned
                    || entry.byte_size < byte_size
                {
                    return false;
                }

                let next_bytes = class_bytes - entry.byte_size + byte_size;
                class_count <= entry_budget && next_bytes <= byte_budget
            })
            .min_by_key(|(_, entry)| entry.last_used_frame)
            .map(|(index, _)| index);

        if let Some(index) = victim {
            Ok((index, true))
        } else if pinned_count > 0 {
            Err(CacheStoreResult::PolicyPinnedSkip)
        } else {
            Err(CacheStoreResult::PolicyBudgetFailure)
        }
    }

    pub(super) fn store(&mut self, surface: &FallbackSurface, pixels: &[u8]) -> CacheStoreResult {
        if !Self::cacheable_surface(surface) || pixels.len() < surface.estimated_bytes as usize {
            return CacheStoreResult::Failed;
        }

        let byte_size = surface.estimated_bytes as usize;
        let priority = self
            .fallback_policy()
            .map(|policy| policy.default_priority)
            .unwrap_or(CachePriority::Normal);
        let (index, evicted) = if let Some(policy) = self.fallback_policy() {
            match self.select_policy_store_entry(byte_size, policy) {
                Ok(selected) => selected,
                Err(result) => return result,
            }
        } else {
            let Some(selected) = self.select_store_entry(byte_size) else {
                return CacheStoreResult::Failed;
            };
            selected
        };

        let entry = &mut self.entries[index];
        let start = entry.pixel_offset;
        let end = start + byte_size;
        self.pixels[start..end].copy_from_slice(&pixels[..byte_size]);
        entry.valid = true;
        entry.cache_key = surface.cache_key;
        entry.cache_hint = surface.cache_hint;
        entry.bounds = surface.bounds;
        entry.format = surface.format;
        entry.stride = surface.stride;
        entry.byte_size = byte_size;
        entry.last_used_frame = self.frame_counter;
        entry.dependent_resource_id = surface.dependent_resource_id;
        entry.cache_class = CacheClass::FallbackSurface;
        entry.cache_priority = priority;

        if evicted {
            CacheStoreResult::StoredWithEviction
        } else {
            CacheStoreResult::Stored
        }
    }
}
