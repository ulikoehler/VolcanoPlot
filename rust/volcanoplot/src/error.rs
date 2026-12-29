//! Error types used by the safe API.

use std::error::Error as StdError;
use std::fmt;

use crate::sys;

/// Result type used throughout this crate.
pub type Result<T> = std::result::Result<T, Error>;

/// Errors returned by the safe VolcanoPlot API.
///
/// The variants mirror `vp_result` in the C ABI. [`Error::InvalidInput`] is
/// generated client-side before calling into C when a Rust argument cannot
/// possibly satisfy the C ABI contract (for example mismatched slice lengths,
/// interior NUL bytes in strings, or a device buffer belonging to another
/// context). This separation makes it possible to distinguish caller bugs
/// from runtime backend/rendering failures.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Error {
    /// A Rust-side argument violates the documented API contract before any
    /// native call was made.
    InvalidInput(String),
    /// The native library reported `VP_ERR_INVALID_ARG`.
    InvalidArgument(String),
    /// The native library reported `VP_ERR_BACKEND`.
    Backend(String),
    /// The native library reported `VP_ERR_RENDER`.
    Render(String),
    /// The native library reported `VP_ERR_ENCODE`.
    Encode(String),
    /// The native library reported `VP_ERR_NOMEM`.
    NoMemory(String),
    /// The native library returned a result code this crate does not know.
    Unknown {
        /// Raw native result code not known to this crate version.
        code: i32,
        /// Human-readable diagnostic message.
        message: String,
    },
}

impl Error {
    pub(crate) fn invalid_input(message: impl Into<String>) -> Self {
        Self::InvalidInput(message.into())
    }

    pub(crate) fn from_code(code: i32, message: String) -> Self {
        match code {
            sys::VP_ERR_INVALID_ARG => Self::InvalidArgument(message),
            sys::VP_ERR_BACKEND => Self::Backend(message),
            sys::VP_ERR_RENDER => Self::Render(message),
            sys::VP_ERR_ENCODE => Self::Encode(message),
            sys::VP_ERR_NOMEM => Self::NoMemory(message),
            _ => Self::Unknown { code, message },
        }
    }

    /// Machine-readable error category corresponding to the C ABI result.
    pub fn category(&self) -> &'static str {
        match self {
            Self::InvalidInput(_) => "invalid-input",
            Self::InvalidArgument(_) => "invalid-argument",
            Self::Backend(_) => "backend",
            Self::Render(_) => "render",
            Self::Encode(_) => "encode",
            Self::NoMemory(_) => "no-memory",
            Self::Unknown { .. } => "unknown",
        }
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::InvalidInput(message)
            | Self::InvalidArgument(message)
            | Self::Backend(message)
            | Self::Render(message)
            | Self::Encode(message)
            | Self::NoMemory(message) => f.write_str(message),
            Self::Unknown { code, message } => {
                write!(f, "unknown volcanocapi error {code}: {message}")
            }
        }
    }
}

impl StdError for Error {}
