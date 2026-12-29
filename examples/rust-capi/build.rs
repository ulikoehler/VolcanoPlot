//! Downstream-binary runtime linker setup for libvolcanocapi.
//!
//! Cargo does not propagate dependency rpath flags into downstream binaries,
//! so downstream executables need these few lines (or LD_LIBRARY_PATH/system
//! installation) in addition to depending on the `volcanoplot` crate.

use std::path::PathBuf;

fn main() {
    println!("cargo:rerun-if-env-changed=VOLCANO_CAPI_DIR");
    println!("cargo:rerun-if-env-changed=VOLCANO_BUILD_DIR");

    let manifest = PathBuf::from(std::env::var_os("CARGO_MANIFEST_DIR").unwrap());
    let mut candidates = Vec::new();
    if let Some(dir) = std::env::var_os("VOLCANO_CAPI_DIR") {
        candidates.push(PathBuf::from(dir));
    }
    if let Some(dir) = std::env::var_os("VOLCANO_BUILD_DIR") {
        let dir = PathBuf::from(dir);
        candidates.push(dir.clone());
        candidates.push(dir.join("src").join("capi"));
    }
    candidates.push(manifest.join("../../build/src/capi"));

    for dir in candidates {
        if dir.join("libvolcanocapi.so").is_file() {
            let dir = dir.canonicalize().unwrap_or(dir);
            println!("cargo:rustc-link-arg=-Wl,-rpath,{}", dir.display());
            return;
        }
    }
}
