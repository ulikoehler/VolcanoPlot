fn main() {
    let dir = std::env::var("VOLCANO_BUILD_DIR")
        .expect("set VOLCANO_BUILD_DIR to the dir containing libvolcanocapi.so");
    println!("cargo:rustc-link-search=native={dir}");
    println!("cargo:rustc-link-lib=dylib=volcanocapi");
    // The shared library carries its own component deps; system libs
    // (vulkan, shaderc, freetype, harfbuzz, png, webp) must be
    // resolvable at runtime — same requirements as the C++ build.
    println!("cargo:rerun-if-env-changed=VOLCANO_BUILD_DIR");
}
