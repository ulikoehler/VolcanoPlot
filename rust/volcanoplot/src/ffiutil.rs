//! Internal helpers shared by the safe wrappers.

use std::ffi::{CStr, CString};
use std::os::raw::c_char;
use std::path::Path;

use crate::error::{Error, Result};
use crate::sys;

/// Maximum element count accepted by the C compute ABI (`< 2^32` in the C++
/// implementation because `UINT32_MAX` itself is rejected there).
pub(crate) const MAX_COMPUTE_ELEMENTS: usize = u32::MAX as usize;

pub(crate) fn raw_last_error(ctx: *const sys::vp_context) -> String {
    if ctx.is_null() {
        return String::new();
    }
    // SAFETY: `ctx` is a valid context for the duration of its owning Rust
    // object. The returned pointer is context-owned and copied immediately.
    unsafe {
        let ptr: *const c_char = sys::vp_last_error(ctx);
        if ptr.is_null() {
            String::new()
        } else {
            CStr::from_ptr(ptr).to_string_lossy().into_owned()
        }
    }
}

pub(crate) fn check_rc(rc: i32, ctx: *const sys::vp_context, operation: &str) -> Result<()> {
    if rc == sys::VP_OK {
        return Ok(());
    }
    let detail = raw_last_error(ctx);
    let message = if detail.is_empty() {
        format!("{operation} failed with volcanocapi error {rc}")
    } else {
        format!("{operation} failed: {detail}")
    };
    Err(Error::from_code(rc, message))
}

pub(crate) fn optional_cstring(value: Option<&str>, argument: &str) -> Result<Option<CString>> {
    value
        .map(|text| {
            CString::new(text).map_err(|_| {
                Error::invalid_input(format!("{argument} contains an interior NUL byte"))
            })
        })
        .transpose()
}

pub(crate) fn cstring(value: &str, argument: &str) -> Result<CString> {
    CString::new(value).map_err(|_| {
        Error::invalid_input(format!("{argument} contains an interior NUL byte"))
    })
}

pub(crate) fn validate_len_u32(len: usize, argument: &str) -> Result<()> {
    if len > MAX_COMPUTE_ELEMENTS {
        return Err(Error::invalid_input(format!(
            "{argument} has {len} elements; the VolcanoPlot compute ABI supports at most {MAX_COMPUTE_ELEMENTS}"
        )));
    }
    Ok(())
}

pub(crate) fn validate_nonempty_len_u32(len: usize, argument: &str) -> Result<()> {
    if len == 0 {
        return Err(Error::invalid_input(format!(
            "{argument} must not be empty"
        )));
    }
    validate_len_u32(len, argument)
}

pub(crate) fn validate_same_len(a: usize, b: usize, a_name: &str, b_name: &str) -> Result<()> {
    if a != b {
        return Err(Error::invalid_input(format!(
            "{a_name} has {a} elements but {b_name} has {b} elements"
        )));
    }
    Ok(())
}

pub(crate) fn checked_byte_range(
    offset: usize,
    bytes: usize,
    capacity: usize,
    argument: &str,
) -> Result<()> {
    let Some(end) = offset.checked_add(bytes) else {
        return Err(Error::invalid_input(format!(
            "{argument} byte range overflows usize (offset={offset}, bytes={bytes})"
        )));
    };
    if end > capacity {
        return Err(Error::invalid_input(format!(
            "{argument} byte range [{offset}, {end}) exceeds buffer capacity {capacity} bytes"
        )));
    }
    Ok(())
}

pub(crate) fn path_to_cstring(path: &Path) -> Result<CString> {
    #[cfg(unix)]
    {
        use std::os::unix::ffi::OsStrExt;
        CString::new(path.as_os_str().as_bytes())
            .map_err(|_| Error::invalid_input("path contains an interior NUL byte"))
    }
    #[cfg(not(unix))]
    {
        CString::new(path.to_string_lossy().as_bytes())
            .map_err(|_| Error::invalid_input("path contains an interior NUL byte"))
    }
}
