//! Device-resident compute buffers.

use std::fmt;
use std::mem::size_of;
use std::ptr;
use std::slice;

use crate::context::Context;
use crate::error::{Error, Result};
use crate::ffiutil::{check_rc, checked_byte_range};
use crate::sys;

/// A device-resident byte buffer owned by a [`Context`].
///
/// Device buffers are the input/output objects of the `vp_cop_*` compute
/// operations. They allow multi-kernel pipelines to keep data on the GPU
/// instead of copying every intermediate array back to host memory.
///
/// # Memory placement
///
/// - `device_local = true` requests VRAM-resident memory and is fastest for
///   repeated GPU kernels.
/// - `device_local = false` uses host-visible/staged memory and can reduce
///   VRAM pressure.
///
/// # Lifetime and context identity
///
/// A buffer borrows its context. In addition, every device operation checks
/// that the buffer was created from exactly the same [`Context`] object. Mixing
/// buffers between contexts is rejected before entering the native library.
///
/// # Data layout
///
/// The buffer itself is untyped. The typed convenience methods expose common
/// little-endian primitive layouts used by the compute API. They do not
/// transmute or reinterpret Rust references; bytes are copied through the C
/// API. Offsets are always **byte offsets**, not element indices.
pub struct DeviceBuffer<'ctx> {
    pub(crate) ctx: &'ctx Context,
    pub(crate) ptr: *mut sys::vp_cbuf,
    capacity: usize,
}

impl<'ctx> DeviceBuffer<'ctx> {
    pub(crate) unsafe fn from_raw_owned(
        ctx: &'ctx Context,
        ptr: *mut sys::vp_cbuf,
        capacity: usize,
    ) -> Self {
        debug_assert!(!ptr.is_null());
        Self { ctx, ptr, capacity }
    }

    /// Capacity in bytes requested at creation.
    pub fn capacity(&self) -> usize {
        self.capacity
    }

    /// Write raw bytes into the buffer at `offset`.
    ///
    /// The write is synchronous with respect to the C API call. `offset` is a
    /// byte offset and `offset + data.len()` must not exceed [`Self::capacity`].
    pub fn write_bytes(&self, offset: usize, data: &[u8]) -> Result<()> {
        checked_byte_range(offset, data.len(), self.capacity, "write")?;
        // SAFETY: source bytes are valid for the call; capacity was checked;
        // buffer/context lifetimes and identity are enforced by the type.
        let rc = unsafe {
            sys::vp_cbuf_write(
                self.ctx.ptr,
                self.ptr,
                offset,
                data.as_ptr().cast(),
                data.len(),
            )
        };
        check_rc(rc, self.ctx.ptr, "write device buffer")
    }

    /// Read raw bytes from the buffer at `offset` into a newly allocated `Vec`.
    ///
    /// `offset` is a byte offset and `offset + len` must not exceed
    /// [`Self::capacity`].
    pub fn read_bytes(&self, offset: usize, len: usize) -> Result<Vec<u8>> {
        checked_byte_range(offset, len, self.capacity, "read")?;
        let mut out = vec![0_u8; len];
        // SAFETY: destination is valid for len bytes; capacity was checked.
        let rc = unsafe {
            sys::vp_cbuf_read(self.ctx.ptr, self.ptr, offset, out.as_mut_ptr().cast(), len)
        };
        check_rc(rc, self.ctx.ptr, "read device buffer")?;
        Ok(out)
    }

    /// Write `f32` elements at a byte offset.
    pub fn write_f32s(&self, offset: usize, data: &[f32]) -> Result<()> {
        self.write_pod_slice(offset, data, "f32 write")
    }

    /// Read `len` `f32` elements from a byte offset.
    pub fn read_f32s(&self, offset: usize, len: usize) -> Result<Vec<f32>> {
        self.read_pod_slice(offset, len, "f32 read")
    }

    /// Write `f64` elements at a byte offset.
    pub fn write_f64s(&self, offset: usize, data: &[f64]) -> Result<()> {
        self.write_pod_slice(offset, data, "f64 write")
    }

    /// Read `len` `f64` elements from a byte offset.
    pub fn read_f64s(&self, offset: usize, len: usize) -> Result<Vec<f64>> {
        self.read_pod_slice(offset, len, "f64 read")
    }

    /// Write `u32` elements at a byte offset.
    pub fn write_u32s(&self, offset: usize, data: &[u32]) -> Result<()> {
        self.write_pod_slice(offset, data, "u32 write")
    }

    /// Read `len` `u32` elements from a byte offset.
    pub fn read_u32s(&self, offset: usize, len: usize) -> Result<Vec<u32>> {
        self.read_pod_slice(offset, len, "u32 read")
    }

    /// Write `i32` elements at a byte offset.
    pub fn write_i32s(&self, offset: usize, data: &[i32]) -> Result<()> {
        self.write_pod_slice(offset, data, "i32 write")
    }

    /// Read `len` `i32` elements from a byte offset.
    pub fn read_i32s(&self, offset: usize, len: usize) -> Result<Vec<i32>> {
        self.read_pod_slice(offset, len, "i32 read")
    }

    fn write_pod_slice<T>(&self, offset: usize, data: &[T], operation: &str) -> Result<()> {
        // This method is only used for primitive numeric types with no
        // padding or invalid bit patterns. The byte slice is copied by the C
        // API and does not create aliased typed references.
        let bytes = data.len().checked_mul(size_of::<T>()).ok_or_else(|| {
            Error::invalid_input(format!("{operation} byte length overflows usize"))
        })?;
        checked_byte_range(offset, bytes, self.capacity, operation)?;
        // SAFETY: `data` is valid for size_of_val(data) bytes. T is one of
        // f32/f64/u32/i32 through the public callers, all plain bit types.
        let raw = unsafe { slice::from_raw_parts(data.as_ptr().cast::<u8>(), bytes) };
        let rc = unsafe {
            sys::vp_cbuf_write(self.ctx.ptr, self.ptr, offset, raw.as_ptr().cast(), bytes)
        };
        check_rc(rc, self.ctx.ptr, operation)
    }

    fn read_pod_slice<T: Zero + Clone>(
        &self,
        offset: usize,
        len: usize,
        operation: &str,
    ) -> Result<Vec<T>> {
        let bytes = len.checked_mul(size_of::<T>()).ok_or_else(|| {
            Error::invalid_input(format!("{operation} byte length overflows usize"))
        })?;
        checked_byte_range(offset, bytes, self.capacity, operation)?;
        let mut out = vec![T::zero(); len];
        // SAFETY: `out` is a valid allocation of len primitive values. Writing
        // bytes initializes every byte of every element before the vector is
        // returned. T is constrained by private trait usage to plain numerics.
        let rc = unsafe {
            sys::vp_cbuf_read(
                self.ctx.ptr,
                self.ptr,
                offset,
                out.as_mut_ptr().cast(),
                bytes,
            )
        };
        check_rc(rc, self.ctx.ptr, operation)?;
        Ok(out)
    }
}

impl Drop for DeviceBuffer<'_> {
    fn drop(&mut self) {
        // SAFETY: the buffer was allocated by the C library and the lifetime
        // parameter guarantees that its context is still alive.
        unsafe { sys::vp_cbuf_destroy(self.ctx.ptr, self.ptr) }
    }
}

impl fmt::Debug for DeviceBuffer<'_> {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("DeviceBuffer")
            .field("capacity", &self.capacity)
            .finish_non_exhaustive()
    }
}

trait Zero {
    fn zero() -> Self;
}

impl Zero for f32 {
    fn zero() -> Self {
        0.0
    }
}
impl Zero for f64 {
    fn zero() -> Self {
        0.0
    }
}
impl Zero for u32 {
    fn zero() -> Self {
        0
    }
}
impl Zero for i32 {
    fn zero() -> Self {
        0
    }
}

impl Context {
    /// Allocate an untyped device buffer of `bytes` bytes.
    ///
    /// See [`DeviceBuffer`] for the meaning of `device_local`. A zero-sized
    /// allocation is rejected client-side because it cannot participate in any
    /// compute operation.
    pub fn device_buffer(&self, bytes: usize, device_local: bool) -> Result<DeviceBuffer<'_>> {
        if bytes == 0 {
            return Err(Error::invalid_input(
                "device buffer capacity must be nonzero",
            ));
        }
        let mut ptr = ptr::null_mut();
        // SAFETY: context and output pointer are valid for the call.
        let rc = unsafe { sys::vp_cbuf_create(self.ptr, bytes, i32::from(device_local), &mut ptr) };
        check_rc(rc, self.ptr, "create device buffer")?;
        if ptr.is_null() {
            return Err(Error::NoMemory(
                "create device buffer succeeded without returning a buffer".to_string(),
            ));
        }
        // SAFETY: pointer is owned and non-null as checked above.
        Ok(unsafe { DeviceBuffer::from_raw_owned(self, ptr, bytes) })
    }
}
