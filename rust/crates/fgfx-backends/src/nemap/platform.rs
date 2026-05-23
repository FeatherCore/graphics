//! NEMAP platform boundary.
//! NEMAP 平台边界。

use crate::nemap::{regs, NemapFeatureFlags, NemapIpProfile};
use fgfx_core::{FgfxError, FgfxResult};

pub mod null;
pub mod stm32;

pub use null::NullPlatform;
pub use stm32::{Stm32Gpu2dIo, Stm32MemoryRange, Stm32Platform};

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NemapCommandMemory {
    pub bytes: Vec<u8>,
    pub bus_addr: usize,
}

pub trait NemapPlatform {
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

    fn addr_to_bus(&mut self, ptr: *const u8) -> FgfxResult<usize> {
        if ptr.is_null() {
            Err(FgfxError::invalid("null nemap platform pointer"))
        } else {
            Ok(ptr as usize)
        }
    }

    fn cmd_alloc(&mut self, _bytes: usize) -> FgfxResult<NemapCommandMemory> {
        Err(FgfxError::unsupported(
            "nemap platform does not allocate command memory",
        ))
    }

    fn cmd_upload(&mut self, _memory: &NemapCommandMemory, _used_bytes: usize) -> FgfxResult<()> {
        Ok(())
    }

    fn submit(&mut self, _cmd_bus: usize, _cmd_bytes: usize) -> FgfxResult<()> {
        Err(FgfxError::unsupported(
            "nemap platform does not submit hardware",
        ))
    }

    fn wait(&mut self, _timeout_ms: u32) -> FgfxResult<()> {
        Ok(())
    }
}

pub fn clear_status<P: NemapPlatform>(platform: &mut P) -> FgfxResult<()> {
    platform.reg_write(regs::REG_CMDSTATUS, 0)?;
    platform.reg_write(regs::REG_STATUS, 0)
}

pub fn disable_interrupts<P: NemapPlatform>(platform: &mut P) -> FgfxResult<()> {
    platform.reg_write(regs::REG_INTERRUPT, 0)
}

pub fn configure_bus_error_mask<P: NemapPlatform>(platform: &mut P, mask: u32) -> FgfxResult<()> {
    if mask & !regs::BUSERROR_MASK_ALL != 0 {
        return Err(FgfxError::invalid(
            "nemap bus-error mask contains unsupported bits",
        ));
    }

    platform.reg_write(regs::REG_BUSERROR_MASK, mask)
}

pub fn read_system_interrupt<P: NemapPlatform>(platform: &mut P) -> FgfxResult<u32> {
    platform.reg_read(regs::REG_SYS_INTERRUPT)
}

pub fn ack_system_interrupt<P: NemapPlatform>(platform: &mut P) -> FgfxResult<u32> {
    let status = read_system_interrupt(platform)?;
    platform.reg_write(regs::REG_SYS_INTERRUPT, status)?;
    Ok(status)
}

pub fn prepare<P: NemapPlatform>(platform: &mut P) -> FgfxResult<()> {
    platform.clock_enable()?;
    platform.reset()?;
    clear_status(platform)?;
    disable_interrupts(platform)
}

pub fn submit_preflight<P: NemapPlatform>(
    platform: &mut P,
    profile: Option<NemapIpProfile>,
) -> FgfxResult<()> {
    clear_status(platform)?;
    disable_interrupts(platform)?;
    if profile
        .map(|profile| {
            profile
                .feature_flags
                .contains(NemapFeatureFlags::BUS_ERROR_MASK)
        })
        .unwrap_or(false)
    {
        configure_bus_error_mask(platform, regs::BUSERROR_MASK_ALL)?;
    }
    Ok(())
}
