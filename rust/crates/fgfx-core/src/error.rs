//! FGFX source note / FGFX 源码说明:
//! Core Rust planning/resource mirror for the C FGFX contracts.
//! Rust 侧核心计划/资源实现，与 C FGFX 契约保持镜像。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use std::fmt;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FgfxStatus {
    Invalid,
    NoMem,
    Unsupported,
    Overflow,
}

impl FgfxStatus {
    pub const fn c_code(self) -> i32 {
        match self {
            Self::Invalid => -1,
            Self::NoMem => -2,
            Self::Unsupported => -3,
            Self::Overflow => -4,
        }
    }

    pub const fn from_c_code(code: i32) -> Option<Self> {
        match code {
            -1 => Some(Self::Invalid),
            -2 => Some(Self::NoMem),
            -3 => Some(Self::Unsupported),
            -4 => Some(Self::Overflow),
            _ => None,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct FgfxError {
    pub status: FgfxStatus,
    pub message: &'static str,
}

impl FgfxError {
    pub const fn new(status: FgfxStatus, message: &'static str) -> Self {
        Self { status, message }
    }

    pub const fn invalid(message: &'static str) -> Self {
        Self::new(FgfxStatus::Invalid, message)
    }

    pub const fn no_mem(message: &'static str) -> Self {
        Self::new(FgfxStatus::NoMem, message)
    }

    pub const fn unsupported(message: &'static str) -> Self {
        Self::new(FgfxStatus::Unsupported, message)
    }

    pub const fn overflow(message: &'static str) -> Self {
        Self::new(FgfxStatus::Overflow, message)
    }

    pub fn from_static(message: &'static str) -> Self {
        let lower = message.as_bytes();

        if (contains(lower, b"workspace")
            && (contains(lower, b"required")
                || contains(lower, b"overflow")
                || contains(lower, b"too small")))
            || contains(lower, b"capacity")
            || contains(lower, b"too small")
            || contains(lower, b"full")
            || contains(lower, b"memory")
            || contains(lower, b"scratch")
        {
            return Self::no_mem(message);
        }

        if contains(lower, b"overflow") {
            return Self::overflow(message);
        }

        if contains(lower, b"unsupported")
            || contains(lower, b"hazard")
            || contains(lower, b"feedback")
            || contains(lower, b"aborted")
        {
            return Self::unsupported(message);
        }

        Self::invalid(message)
    }
}

impl From<&'static str> for FgfxError {
    fn from(message: &'static str) -> Self {
        Self::from_static(message)
    }
}

impl fmt::Display for FgfxError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{:?}: {}", self.status, self.message)
    }
}

impl std::error::Error for FgfxError {}

pub type FgfxResult<T> = Result<T, FgfxError>;

const fn contains(haystack: &[u8], needle: &[u8]) -> bool {
    if needle.is_empty() {
        return true;
    }

    if haystack.len() < needle.len() {
        return false;
    }

    let mut i = 0;
    while i + needle.len() <= haystack.len() {
        let mut j = 0;
        let mut matched = true;
        while j < needle.len() {
            if haystack[i + j] != needle[j] {
                matched = false;
                break;
            }
            j += 1;
        }
        if matched {
            return true;
        }
        i += 1;
    }
    false
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn status_codes_match_c_contract() {
        assert_eq!(FgfxStatus::Invalid.c_code(), -1);
        assert_eq!(FgfxStatus::NoMem.c_code(), -2);
        assert_eq!(FgfxStatus::Unsupported.c_code(), -3);
        assert_eq!(FgfxStatus::Overflow.c_code(), -4);
        assert_eq!(FgfxStatus::from_c_code(-3), Some(FgfxStatus::Unsupported));
        assert_eq!(FgfxStatus::from_c_code(0), None);
    }

    #[test]
    fn legacy_messages_classify_to_statuses() {
        assert_eq!(
            FgfxError::from_static("state stack overflow").status,
            FgfxStatus::Overflow
        );
        assert_eq!(
            FgfxError::from_static("glyph atlas capacity exceeded").status,
            FgfxStatus::NoMem
        );
        assert_eq!(
            FgfxError::from_static("planned pass unsupported").status,
            FgfxStatus::Unsupported
        );
        assert_eq!(
            FgfxError::from_static("invalid target surface").status,
            FgfxStatus::Invalid
        );
    }
}
