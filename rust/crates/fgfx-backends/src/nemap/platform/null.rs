//! Host/test NEMAP platform that never touches hardware.
//! host/test NEMAP 平台，不访问真实硬件。

use super::NemapPlatform;
use fgfx_core::FgfxResult;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct NullPlatform;

impl NemapPlatform for NullPlatform {
    fn reg_read(&mut self, _offset: u32) -> FgfxResult<u32> {
        Ok(0)
    }

    fn reg_write(&mut self, _offset: u32, _value: u32) -> FgfxResult<()> {
        Ok(())
    }
}
