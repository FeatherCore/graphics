//! STM32 NEMAP/GPU2D platform facade.
//! STM32 NEMAP/GPU2D 平台门面。

use super::{NemapCommandMemory, NemapPlatform};
use crate::nemap::{regs, NemapFeatureFlags, NemapIpProfile};
use fgfx_core::{FgfxError, FgfxResult};

pub fn h7rs_profile() -> NemapIpProfile {
    NemapIpProfile::stm32h7rs()
}

pub fn u5_profile() -> NemapIpProfile {
    NemapIpProfile::stm32u5()
}

pub fn n6_profile() -> NemapIpProfile {
    NemapIpProfile::stm32n6()
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Stm32MemoryRange {
    pub cpu_base: usize,
    pub bus_base: usize,
    pub bytes: usize,
}

impl Stm32MemoryRange {
    pub const fn new(cpu_base: usize, bus_base: usize, bytes: usize) -> Self {
        Self {
            cpu_base,
            bus_base,
            bytes,
        }
    }

    fn translate(self, ptr: usize) -> Option<usize> {
        let delta = ptr.checked_sub(self.cpu_base)?;
        if delta < self.bytes {
            self.bus_base.checked_add(delta)
        } else {
            None
        }
    }
}

pub trait Stm32Gpu2dIo {
    fn reg_read(&mut self, offset: u32) -> FgfxResult<u32>;
    fn reg_write(&mut self, offset: u32, value: u32) -> FgfxResult<()>;

    fn clock_enable(&mut self) -> FgfxResult<()> {
        Ok(())
    }

    fn reset(&mut self) -> FgfxResult<()> {
        Ok(())
    }

    fn cache_clean(&mut self, _ptr: *const u8, _len: usize) -> FgfxResult<()> {
        Ok(())
    }

    fn cache_invalidate(&mut self, _ptr: *mut u8, _len: usize) -> FgfxResult<()> {
        Ok(())
    }

    fn wait(&mut self, _timeout_ms: u32) -> FgfxResult<()> {
        Err(FgfxError::unsupported(
            "stm32 gpu2d wait requires target IRQ/poll glue",
        ))
    }
}

#[derive(Clone, Debug)]
pub struct Stm32Platform<I> {
    pub io: I,
    pub memory_ranges: Vec<Stm32MemoryRange>,
    pub command_memory: Vec<u8>,
    pub command_bus: usize,
    pub ring_memory: Vec<u8>,
    pub ring_bus: usize,
    pub command_alignment: usize,
    command_in_use: bool,
    command_alloc_bytes: usize,
    command_uploaded_bytes: usize,
    ring_ready: bool,
    ring_offset_words: usize,
    ring_limit_words: usize,
    last_submission_id: u32,
}

impl<I> Stm32Platform<I> {
    pub fn new(io: I) -> Self {
        Self {
            io,
            memory_ranges: Vec::new(),
            command_memory: Vec::new(),
            command_bus: 0,
            ring_memory: Vec::new(),
            ring_bus: 0,
            command_alignment: 16,
            command_in_use: false,
            command_alloc_bytes: 0,
            command_uploaded_bytes: 0,
            ring_ready: false,
            ring_offset_words: 0,
            ring_limit_words: 0,
            last_submission_id: 0,
        }
    }

    pub fn with_memory_ranges(mut self, ranges: Vec<Stm32MemoryRange>) -> Self {
        self.memory_ranges = ranges;
        self
    }

    pub fn with_command_memory(mut self, bytes: usize, bus_addr: usize) -> Self {
        self.command_memory = vec![0; bytes];
        self.command_bus = bus_addr;
        self
    }

    pub fn with_ring_memory(mut self, bytes: usize, bus_addr: usize) -> Self {
        self.ring_memory = vec![0; bytes];
        self.ring_bus = bus_addr;
        self.ring_ready = false;
        self.ring_offset_words = 0;
        self.ring_limit_words = 0;
        self.last_submission_id = 0;
        self
    }

    pub fn command_bytes(&self) -> &[u8] {
        &self.command_memory[..self.command_uploaded_bytes]
    }

    pub fn ring_words(&self) -> Vec<u32> {
        self.ring_memory
            .chunks_exact(4)
            .map(|chunk| u32::from_le_bytes(chunk.try_into().unwrap()))
            .collect()
    }

    pub fn probe_profile(&mut self, base_profile: NemapIpProfile) -> FgfxResult<NemapIpProfile>
    where
        I: Stm32Gpu2dIo,
    {
        let mut profile = base_profile;
        profile.observed_idreg = self.io.reg_read(regs::REG_IDREG)?;
        profile.config = self.io.reg_read(regs::REG_CONFIG)?;
        profile.configh = self.io.reg_read(regs::REG_CONFIGH)?;
        profile.feature_flags = profile.feature_flags.without(NemapFeatureFlags::GP_FLAGS);
        if profile.configh & regs::CONFIGH_GP_FLAGS != 0 {
            profile.feature_flags = profile.feature_flags.union(NemapFeatureFlags::GP_FLAGS);
        }
        Ok(profile)
    }

    fn translate_command_ptr(&self, ptr: usize) -> Option<usize> {
        if self.command_memory.is_empty() {
            return None;
        }

        Stm32MemoryRange::new(
            self.command_memory.as_ptr() as usize,
            self.command_bus,
            self.command_memory.len(),
        )
        .translate(ptr)
    }

    fn ring_layout(&self) -> FgfxResult<(usize, usize)> {
        if self.ring_memory.is_empty() || self.ring_memory.len() % 4 != 0 {
            return Err(FgfxError::invalid(
                "stm32 gpu2d ring memory must be non-empty and word-aligned",
            ));
        }

        let word_count = self.ring_memory.len() / 4;
        let tail_words = if self.ring_bus >> 32 == 0 { 4 } else { 6 };
        if word_count <= tail_words {
            return Err(FgfxError::overflow("stm32 gpu2d ring memory is too small"));
        }
        Ok((word_count, tail_words))
    }

    fn ring_write_word(&mut self, index: usize, value: u32) {
        let base = index * 4;
        self.ring_memory[base..base + 4].copy_from_slice(&value.to_le_bytes());
    }

    fn ring_single_write(&mut self, value: u32) -> FgfxResult<()> {
        if !self.ring_ready || self.ring_limit_words == 0 {
            return Err(FgfxError::invalid("stm32 gpu2d ring is not ready"));
        }

        self.ring_write_word(self.ring_offset_words, value);
        self.ring_offset_words += 1;
        if self.ring_offset_words >= self.ring_limit_words {
            self.ring_offset_words = 0;
        }
        Ok(())
    }

    fn ring_pad_to_start(&mut self) -> FgfxResult<()> {
        while self.ring_offset_words != 0 {
            self.ring_single_write(regs::CL_NOP)?;
        }
        Ok(())
    }

    fn ring_pad_to_submit_alignment(&mut self) -> FgfxResult<()> {
        while self.ring_offset_words % 4 != 0 {
            self.ring_single_write(regs::CL_NOP)?;
        }
        Ok(())
    }

    pub fn init_ring(&mut self) -> FgfxResult<()>
    where
        I: Stm32Gpu2dIo,
    {
        let (word_count, tail_words) = self.ring_layout()?;
        for byte in &mut self.ring_memory {
            *byte = 0;
        }

        self.ring_limit_words = word_count - tail_words;
        self.ring_offset_words = 0;
        self.last_submission_id = 0;
        let mut tail_index = self.ring_limit_words;
        let high = (self.ring_bus >> 32) as u32;
        if high != 0 {
            self.ring_write_word(tail_index, regs::HOLDCMD | regs::REG_CMDADDR_H);
            tail_index += 1;
            self.ring_write_word(tail_index, high);
            tail_index += 1;
        }

        self.ring_write_word(tail_index, regs::HOLDCMD | regs::REG_CMDADDR);
        tail_index += 1;
        self.ring_write_word(tail_index, self.ring_bus as u32);
        tail_index += 1;
        self.ring_write_word(tail_index, regs::HOLDCMD | regs::REG_CMDSIZE);
        tail_index += 1;
        self.ring_write_word(tail_index, self.ring_memory.len() as u32);
        self.ring_ready = true;

        self.io
            .cache_clean(self.ring_memory.as_ptr(), self.ring_memory.len())?;
        self.io.reg_write(regs::REG_CLID, 0)?;
        if high != 0 {
            self.io.reg_write(regs::REG_CMDRINGSTOP_H, high)?;
            self.io.reg_write(regs::REG_CMDADDR_H, high)?;
        }
        self.io.reg_write(
            regs::REG_CMDRINGSTOP,
            self.ring_bus as u32 | regs::RINGSTOP_NOTRIGGER | regs::RINGSTOP_ENABLE,
        )?;
        self.io.reg_write(regs::REG_CMDADDR, self.ring_bus as u32)?;
        self.io
            .reg_write(regs::REG_CMDSIZE, self.ring_memory.len() as u32)
    }

    fn submit_via_ring(&mut self, cmd_bus: usize, cmd_bytes: usize) -> FgfxResult<()>
    where
        I: Stm32Gpu2dIo,
    {
        if !self.ring_ready {
            self.init_ring()?;
        }

        let high = (cmd_bus >> 32) as u32;
        let needed_words = if high == 0 { 4 } else { 6 };
        if needed_words >= self.ring_limit_words {
            return Err(FgfxError::overflow("stm32 gpu2d ring memory is too small"));
        }

        if self.ring_offset_words + needed_words >= self.ring_limit_words {
            self.ring_pad_to_start()?;
        }
        self.ring_pad_to_submit_alignment()?;

        if high != 0 {
            self.ring_single_write(regs::REG_CMDADDR_H)?;
            self.ring_single_write(high)?;
        }
        self.ring_single_write(regs::REG_CMDADDR)?;
        self.ring_single_write(cmd_bus as u32)?;
        self.ring_single_write(regs::REG_CMDSIZE | regs::CL_PUSH)?;
        self.ring_single_write(cmd_bytes as u32)?;

        self.io
            .cache_clean(self.ring_memory.as_ptr(), self.ring_memory.len())?;
        let stop_bus = self.ring_bus + self.ring_offset_words * core::mem::size_of::<u32>();
        let stop_high = (stop_bus >> 32) as u32;
        if stop_high != 0 {
            self.io.reg_write(regs::REG_CMDRINGSTOP_H, stop_high)?;
        }
        self.io.reg_write(
            regs::REG_CMDRINGSTOP,
            stop_bus as u32 | regs::RINGSTOP_ENABLE,
        )?;

        self.last_submission_id = self.last_submission_id.wrapping_add(1);
        if self.last_submission_id > regs::SUBMISSION_ID_MASK {
            self.last_submission_id = 0;
        }
        Ok(())
    }
}

impl<I: Stm32Gpu2dIo> NemapPlatform for Stm32Platform<I> {
    fn reg_read(&mut self, offset: u32) -> FgfxResult<u32> {
        self.io.reg_read(offset)
    }

    fn reg_write(&mut self, offset: u32, value: u32) -> FgfxResult<()> {
        self.io.reg_write(offset, value)
    }

    fn clock_enable(&mut self) -> FgfxResult<()> {
        self.io.clock_enable()
    }

    fn reset(&mut self) -> FgfxResult<()> {
        self.io.reset()
    }

    fn cache_clean(&mut self, _ptr: *const u8, _len: usize) -> FgfxResult<()> {
        if self.command_uploaded_bytes > 0 {
            self.io
                .cache_clean(self.command_memory.as_ptr(), self.command_uploaded_bytes)
        } else {
            Ok(())
        }
    }

    fn cache_invalidate(&mut self, ptr: *mut u8, len: usize) -> FgfxResult<()> {
        self.io.cache_invalidate(ptr, len)
    }

    fn addr_to_bus(&mut self, ptr: *const u8) -> FgfxResult<usize> {
        if ptr.is_null() {
            return Err(FgfxError::invalid("null stm32 gpu2d pointer"));
        }

        let addr = ptr as usize;
        if let Some(bus) = self.translate_command_ptr(addr) {
            return Ok(bus);
        }

        for range in &self.memory_ranges {
            if let Some(bus) = range.translate(addr) {
                return Ok(bus);
            }
        }

        Err(FgfxError::unsupported(
            "stm32 gpu2d pointer is outside configured bus ranges",
        ))
    }

    fn cmd_alloc(&mut self, bytes: usize) -> FgfxResult<NemapCommandMemory> {
        if bytes == 0 {
            return Err(FgfxError::invalid("zero-sized stm32 gpu2d command list"));
        }

        if self.command_memory.is_empty() {
            return Err(FgfxError::unsupported(
                "stm32 gpu2d command memory is not configured",
            ));
        }

        if self.command_in_use {
            return Err(FgfxError::overflow(
                "stm32 gpu2d command memory is already in use",
            ));
        }

        let alignment = self.command_alignment.max(1);
        let aligned = bytes
            .checked_add(alignment - 1)
            .map(|value| value / alignment * alignment)
            .ok_or_else(|| FgfxError::overflow("stm32 gpu2d command size overflow"))?;
        if aligned > self.command_memory.len() {
            return Err(FgfxError::overflow(
                "stm32 gpu2d command memory is too small",
            ));
        }

        self.command_in_use = true;
        self.command_alloc_bytes = aligned;
        self.command_uploaded_bytes = 0;
        Ok(NemapCommandMemory {
            bytes: vec![0; aligned],
            bus_addr: self.command_bus,
        })
    }

    fn cmd_upload(&mut self, memory: &NemapCommandMemory, used_bytes: usize) -> FgfxResult<()> {
        if !self.command_in_use || used_bytes > self.command_alloc_bytes {
            return Err(FgfxError::invalid(
                "stm32 gpu2d command upload without matching allocation",
            ));
        }

        if used_bytes > memory.bytes.len() || used_bytes > self.command_memory.len() {
            return Err(FgfxError::overflow("stm32 gpu2d command upload overflow"));
        }

        self.command_memory[..used_bytes].copy_from_slice(&memory.bytes[..used_bytes]);
        self.command_uploaded_bytes = used_bytes;
        Ok(())
    }

    fn submit(&mut self, cmd_bus: usize, cmd_bytes: usize) -> FgfxResult<()> {
        if cmd_bytes == 0 || cmd_bytes % core::mem::size_of::<u32>() != 0 {
            return Err(FgfxError::invalid("invalid stm32 gpu2d command size"));
        }

        let high = (cmd_bus >> 32) as u32;
        if !self.ring_memory.is_empty() {
            self.submit_via_ring(cmd_bus, cmd_bytes)?;
            self.command_in_use = false;
            return Ok(());
        }

        if high != 0 {
            self.io.reg_write(regs::REG_CMDADDR_H, high)?;
        }

        self.io.reg_write(regs::REG_CMDADDR, cmd_bus as u32)?;
        self.io.reg_write(
            regs::REG_CMDSIZE,
            (cmd_bytes / core::mem::size_of::<u32>()) as u32,
        )?;
        self.command_in_use = false;
        Ok(())
    }

    fn wait(&mut self, timeout_ms: u32) -> FgfxResult<()> {
        self.io.wait(timeout_ms)
    }
}
