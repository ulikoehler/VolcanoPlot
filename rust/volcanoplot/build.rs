//! Build script for linking the crate against VolcanoPlot's C ABI library.
//!
//! Resolution order for the directory containing `libvolcanocapi.so`:
//!
//! 1. `VOLCANO_CAPI_DIR` — exact library directory.
//! 2. `VOLCANO_BUILD_DIR` — either the exact `src/capi` directory or the
//!    top-level CMake build directory.
//! 3. `../../build/src/capi`, relative to this crate in a VolcanoPlot checkout.
//!
//! On Linux the build script also adds an rpath to that directory, mirroring
//! the existing Rust consumers in this repository. Set `VOLCANOPLOT_NO_RPATH=1`
//! to disable that when producing redistributable binaries.

use std::env;
use std::path::{Path, PathBuf};

fn candidate_dirs(manifest_dir: &Path) -> Vec<PathBuf> {
    let mut dirs = Vec::new();

    if let Some(dir) = env::var_os("VOLCANO_CAPI_DIR") {
        dirs.push(PathBuf::from(dir));
    }
    if let Some(dir) = env::var_os("VOLCANO_BUILD_DIR") {
        let dir = PathBuf::from(dir);
        dirs.push(dir.clone());
        dirs.push(dir.join("src").join("capi"));
    }

    dirs.push(manifest_dir.join("../../build/src/capi"));
    dirs
}

fn main() {
    println!("cargo:rerun-if-env-changed=VOLCANO_CAPI_DIR");
    println!("cargo:rerun-if-env-changed=VOLCANO_BUILD_DIR");
    println!("cargo:rerun-if-env-changed=VOLCANOPLOT_NO_RPATH");

    let manifest_dir = PathBuf::from(env::var_os("CARGO_MANIFEST_DIR").unwrap());
    let mut selected = None;
    for dir in candidate_dirs(&manifest_dir) {
        if dir.join("libvolcanocapi.so").is_file() {
            selected = Some(dir);
            break;
        }
    }

    let Some(dir) = selected else {
        panic!(
            "libvolcanocapi.so was not found. Build VolcanoPlot first with \
             `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j4`, \
             or set VOLCANO_CAPI_DIR/VOLCANO_BUILD_DIR to the directory or build tree \
             containing libvolcanocapi.so"
        );
    };

    let dir = dir.canonicalize().unwrap_or(dir);
    println!("cargo:rustc-link-search=native={}", dir.display());
    println!("cargo:rustc-link-lib=dylib=volcanocapi");

    if env::var_os("VOLCANOPLOT_NO_RPATH").is_none() && cfg!(target_os = "linux") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{}", dir.display());
    }
}
