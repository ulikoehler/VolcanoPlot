//! Integration tests for the safe Rust API against the real native library.
//!
//! These tests require a Vulkan-capable headless device. On machines without
//! one they print a skip message and return successfully, matching the
//! hardware-dependent nature of the native integration. On the development
//! machine lavapipe is sufficient.

use std::sync::Mutex;

use volcanoplot::sys;
use volcanoplot::{
    api_version, ComputeBackend, Context, DeviceLmFitInput, Error, ImageFormat, LmFitInput,
    LmModel, RangeMode, ResizeFilter, SaveOptions, SaveVariant, SearchSide, VariantBackend,
};

static GPU_TEST_LOCK: Mutex<()> = Mutex::new(());

fn gpu_lock() -> std::sync::MutexGuard<'static, ()> {
    GPU_TEST_LOCK
        .lock()
        .unwrap_or_else(|poisoned| poisoned.into_inner())
}

fn test_context(width: u32, height: u32) -> Option<Context> {
    match Context::new(width, height) {
        Ok(ctx) => Some(ctx),
        Err(err) => {
            eprintln!("skipping Vulkan integration test: {err}");
            None
        }
    }
}

fn assert_close(actual: f64, expected: f64, tolerance: f64, what: &str) {
    assert!(
        (actual - expected).abs() <= tolerance,
        "{what}: expected {expected}, got {actual}"
    );
}

#[test]
fn abi_version_and_crc64() {
    let (major, minor) = api_version().expect("ABI version query");
    assert_eq!(
        (major, minor),
        (sys::VP_API_VERSION_MAJOR, sys::VP_API_VERSION_MINOR)
    );
    assert_eq!(Context::crc64(b"123456789"), 0x995d_c9bb_df19_39fa);
    assert_eq!(Context::crc64(b""), 0);
}

#[test]
fn plotting_api_renders_png_and_rgba() {
    let _guard = gpu_lock();
    let Some(ctx) = test_context(240, 160) else {
        return;
    };
    assert_eq!(ctx.width(), 240);
    assert_eq!(ctx.height(), 160);

    let fig = ctx.figure().expect("create figure");
    let xs: Vec<f32> = (0..64).map(|i| i as f32 / 63.0).collect();
    let ys: Vec<f32> = xs.iter().map(|x| x * x).collect();
    fig.plot_line(&xs, &ys, Some("#ff0000"))
        .expect("plot f32 line");
    fig.plot_scatter(&[0.25, 0.75], &[0.0625, 0.5625], Some("#0000ff"), 4.0)
        .expect("plot scatter");
    fig.set_title(Some("Rust API test")).expect("title");
    fig.set_xlabel(Some("x")).expect("xlabel");
    fig.set_ylabel(Some("x²")).expect("ylabel");
    fig.set_grid(true).expect("grid");
    fig.set_legend(true).expect("legend");
    fig.set_legend_loc(Some("upper left")).expect("legend loc");
    fig.set_xlim(0.0, 1.0).expect("xlim");
    fig.set_ylim(0.0, 1.0).expect("ylim");
    fig.autofmt_xdate(0.2, 30.0, Some("right"))
        .expect("autofmt xdate");
    fig.set_xticks(&[0.0, 0.25, 0.5, 0.75, 1.0])
        .expect("set x ticks");
    let xticks = fig.get_xticks().expect("get x ticks");
    assert_eq!(xticks.len(), 5);
    assert_close(xticks[0], 0.0, 1e-6, "first x tick");
    assert_close(xticks[4], 1.0, 1e-6, "last x tick");

    let image = fig.render_rgba().expect("render rgba");
    assert_eq!((image.width(), image.height()), (240, 160));
    assert_eq!(image.len(), 240 * 160 * 4);
    assert!(image.as_slice().chunks_exact(4).any(|px| px[3] != 0));

    let path = std::env::temp_dir().join(format!(
        "volcanoplot-rust-api-{}-plot.png",
        std::process::id()
    ));
    fig.savefig_png(&path).expect("save png");
    let bytes = std::fs::read(&path).expect("read png");
    assert!(bytes.starts_with(b"\x89PNG\r\n\x1a\n"));
    assert!(bytes.len() > 1000);
    let _ = std::fs::remove_file(path);

    let err = fig.plot_line(&[0.0], &[0.0, 1.0], None).unwrap_err();
    assert!(matches!(err, Error::InvalidInput(_)));
}

#[test]
fn axes_subplots_styles_and_formatters() {
    let _guard = gpu_lock();
    let Some(ctx) = test_context(240, 160) else {
        return;
    };
    let fig = ctx.figure().expect("create figure");
    let subplots = fig.subplots(2, 1).expect("create subplots");
    assert_eq!(subplots.len(), 2);
    let ax = subplots.get(0).expect("first axes");

    ax.plot_line(&[0.0, 1.0], &[0.0, 1.0], Some("#ff0000"))
        .expect("line on first axes");
    ax.plot_scatter(
        &[0.25, 0.75],
        &[0.25, 0.75],
        &volcanoplot::ScatterStyle {
            color: Some("#0000ff".to_string()),
            size: 4.0,
            marker: volcanoplot::MarkerStyle::Circle,
            ..Default::default()
        },
    )
    .expect("scatter style");
    ax.set_title(Some("Two subplots")).expect("axes title");
    ax.set_xlim(0.0, 1.0).expect("axes x limit");
    ax.set_ylim(0.0, 1.0).expect("axes y limit");
    ax.set_grid(true).expect("axes grid");
    ax.set_xticks(&[0.0, 0.5, 1.0]).expect("axes ticks");
    ax.set_date_axis(volcanoplot::Axis::X).expect("datetime axis");
    ax.set_date_formatter(volcanoplot::Axis::X, "%Y-%m-%d")
        .expect("date formatter");
    ax.set_eng_formatter(volcanoplot::Axis::Y, "V", 1)
        .expect("engineering formatter");
    ax.set_tick_label_rotation(volcanoplot::Axis::X, 30.0, Some("right"))
        .expect("tick rotation");
    ax.set_legend_options(&volcanoplot::LegendOptions {
        visible: true,
        location: Some("upper left".to_string()),
        ..Default::default()
    })
    .expect("legend options");

    ax.set_tick_formatter(
            volcanoplot::Axis::Y,
            volcanoplot::TickWhich::Major,
            volcanoplot::TickFormatterHandle::new(|value| format!("{value:.2}")),
        )
        .expect("callback tick formatter");

    let second = subplots.get(1).expect("second axes");
    second.set_title(Some("Second")).expect("second title");
    let image = fig.render_rgba().expect("render subplots");
    assert_eq!((image.width(), image.height()), (240, 160));
}

#[test]
fn host_compute_api_covers_all_span_operations() {
    let _guard = gpu_lock();
    let Some(ctx) = test_context(64, 64) else {
        return;
    };
    ctx.set_compute_backend(ComputeBackend::Cpu)
        .expect("force CPU compute");
    assert_eq!(ctx.compute_backend().expect("backend"), ComputeBackend::Cpu);

    let mut median = [0.0_f32; 5];
    ctx.median5(&[1.0, 1.0, 100.0, 1.0, 1.0], &mut median)
        .expect("median5");
    assert_eq!(median, [1.0; 5]);

    let mut ranged = [0.0_f32; 3];
    ctx.range_op(
        &[0.5, 2.0, f32::NAN],
        &mut ranged,
        0.0,
        1.0,
        RangeMode::Blank,
    )
    .expect("range blank");
    assert_eq!(ranged[0], 0.5);
    assert!(ranged[1].is_nan());
    assert!(ranged[2].is_nan());
    ctx.range_op(&[-1.0, 0.5, 2.0], &mut ranged, 0.0, 1.0, RangeMode::Clamp)
        .expect("range clamp");
    assert_eq!(ranged, [0.0, 0.5, 1.0]);

    let red32 = ctx.reduce_f32(&[1.0, f32::NAN, 3.0]).expect("reduce f32");
    assert_eq!(red32.count, 2.0);
    assert_eq!(red32.sum, 4.0);
    let red64 = ctx
        .reduce_f64(&[1.0, f64::NAN, 3.0, 5.0])
        .expect("reduce f64");
    assert_eq!(red64.count, 3.0);
    assert_eq!(red64.sum, 9.0);
    assert_eq!(red64.min, 1.0);
    assert_eq!(red64.max, 5.0);
    let empty = ctx.reduce_f64(&[]).expect("empty reduce");
    assert_eq!(empty.count, 0.0);
    assert_eq!(empty.min, f64::INFINITY);
    assert_eq!(empty.max, f64::NEG_INFINITY);

    let mut scan32 = [0_u32; 4];
    ctx.scan_u32(&[1, 2, 3, 4], &mut scan32).expect("scan u32");
    assert_eq!(scan32, [1, 3, 6, 10]);
    let mut scan64 = [0.0_f64; 4];
    ctx.scan_f64(&[1.0, 2.0, 3.0, 4.0], &mut scan64)
        .expect("scan f64");
    assert_eq!(scan64, [1.0, 3.0, 6.0, 10.0]);

    let mask = [1, 0, 1, 1];
    let input32 = [10.0_f32, 20.0, 30.0, 40.0];
    let mut compact32 = [0.0_f32; 4];
    let kept = ctx
        .compact_f32(&mask, &[&input32], &mut [&mut compact32])
        .expect("compact f32");
    assert_eq!(kept, 3);
    assert_eq!(&compact32[..3], &[10.0, 30.0, 40.0]);

    let input64 = [10.0_f64, 20.0, 30.0, 40.0];
    let mut compact64 = [0.0_f64; 4];
    let kept = ctx
        .compact_f64(&mask, &[&input64], &mut [&mut compact64])
        .expect("compact f64");
    assert_eq!(kept, 3);
    assert_eq!(&compact64[..3], &[10.0, 30.0, 40.0]);

    let xs = [0.0, 1.0, 2.0, 3.0];
    let queries = [-1.0, 0.5, 2.0, 4.0];
    assert_eq!(
        ctx.searchsorted_f64(&xs, &queries, SearchSide::Left)
            .expect("search left"),
        [0, 1, 2, 4]
    );
    assert_eq!(
        ctx.searchsorted_f64(&xs, &queries, SearchSide::Right)
            .expect("search right"),
        [0, 1, 3, 4]
    );
    assert_eq!(
        ctx.nearest_f64(&[0.0, 2.0, 4.0], &[-1.0, 1.0, 3.0, 10.0])
            .expect("nearest"),
        [0, 0, 2, 2]
    );

    let buckets = ctx
        .bucket_stats_f64(
            &[0.1, 0.2, 1.2, 1.8, f64::NAN, 99.0],
            &[10.0, 20.0, 30.0, 40.0, 50.0, 60.0],
            &[0.0, 1.0, 2.0],
        )
        .expect("bucket stats");
    assert_eq!(buckets.len(), 2);
    assert_eq!(buckets[0].count, 2.0);
    assert_eq!(buckets[0].sum, 30.0);
    assert_eq!(buckets[0].min, 10.0);
    assert_eq!(buckets[0].max, 20.0);
    assert_eq!(buckets[1].count, 2.0);
    assert_eq!(buckets[1].sum, 70.0);

    let fit = ctx
        .lm_fit(LmFitInput {
            xs: &[0.0, 1.0, 2.0, 3.0],
            ys: &[1.0, 3.0, 5.0, 7.0],
            weights: &[1.0, 1.0, 1.0, 1.0],
            point_offsets: &[0, 4],
            models: &[LmModel::Linear],
            initial_params: &[0.0, 0.0, 0.0, 0.0, 0.0],
            lower_bounds: &[-100.0, -100.0, -1.0, -1.0, -1.0],
            upper_bounds: &[100.0, 100.0, 1.0, 1.0, 1.0],
            max_iter: 100,
        })
        .expect("host LM fit");
    assert!(fit.costs[0] < 1e-12, "unexpected fit cost {:?}", fit.costs);
    assert_close(fit.params[0], 1.0, 1e-8, "linear offset");
    assert_close(fit.params[1], 2.0, 1e-8, "linear slope");
    assert_eq!(fit.params_for(0).expect("params").len(), 5);
}

#[test]
fn image_export_api_writes_file_and_memory_variants() {
    let _guard = gpu_lock();
    let Some(ctx) = test_context(320, 200) else {
        return;
    };
    let fig = ctx.figure().expect("figure");
    let xs = [0.0_f32, 1.0, 2.0, 3.0];
    let ys = [0.0_f32, 1.0, 0.0, 1.0];
    fig.plot_line(&xs, &ys, Some("#2060c0")).expect("plot line");
    fig.set_title(Some("export test")).expect("title");

    let dir = std::env::temp_dir().join(format!("volcanoplot-export-{}", std::process::id()));
    std::fs::create_dir_all(&dir).expect("create export dir");
    let png_path = dir.join("main.png");
    let jpg_path = dir.join("preview.jpg");
    let webp_path = dir.join("plot.webp");
    let svg_path = dir.join("plot.svg");

    let file_results = fig
        .savefig_variants(
            &[
                SaveVariant::file(png_path.clone())
                    .with_scale(0.5)
                    .with_backend(VariantBackend::Cpu),
                SaveVariant::file(jpg_path.clone())
                    .with_size(Some(160), Some(100))
                    .with_filter(ResizeFilter::Bilinear)
                    .with_quality(80)
                    .with_backend(VariantBackend::Cpu),
            ],
            Some(&SaveOptions {
                dpi: Some(120.0),
                tight: true,
                pad_inches: Some(0.05),
                metadata: vec![("Author".to_string(), "volcanoplot".to_string())],
                ..SaveOptions::default()
            }),
        )
        .expect("file variants");
    assert_eq!(file_results.len(), 2);
    assert!(file_results.iter().all(|result| result.success));
    assert!(png_path.is_file() && std::fs::metadata(&png_path).unwrap().len() > 8);
    assert!(jpg_path.is_file() && std::fs::metadata(&jpg_path).unwrap().len() > 8);
    let png = std::fs::read(&png_path).unwrap();
    let jpg = std::fs::read(&jpg_path).unwrap();
    assert_eq!(&png[..8], b"\x89PNG\r\n\x1a\n");
    assert_eq!(&jpg[..3], b"\xff\xd8\xff");

    let memory_results = fig
        .savefig_variants_memory(
            &[
                SaveVariant::memory_labeled("memory.png")
                    .with_format(ImageFormat::Png)
                    .with_scale(0.25),
                SaveVariant::memory()
                    .with_format(ImageFormat::Jpeg)
                    .with_size(Some(80), Some(50))
                    .with_quality(75),
            ],
            None,
        )
        .expect("memory variants");
    assert_eq!(memory_results.len(), 2);
    assert!(memory_results.iter().all(|result| result.success));
    assert_eq!(memory_results[0].path, "memory.png");
    assert!(memory_results[0]
        .data
        .as_ref()
        .unwrap()
        .starts_with(b"\x89PNG\r\n\x1a\n"));
    assert!(memory_results[1]
        .data
        .as_ref()
        .unwrap()
        .starts_with(b"\xff\xd8\xff"));

    fig.savefig(
        &webp_path,
        Some(&SaveOptions {
            format: Some(ImageFormat::Webp),
            quality: Some(90),
            ..SaveOptions::default()
        }),
    )
    .expect("generic webp savefig");
    assert!(webp_path.is_file() && std::fs::metadata(&webp_path).unwrap().len() > 8);

    fig.savefig(&svg_path, None).expect("generic svg savefig");
    let svg = std::fs::read_to_string(&svg_path).expect("read svg");
    assert!(svg.contains("<svg"));

    let _ = std::fs::remove_dir_all(&dir);
}

#[test]
fn device_compute_api_covers_device_operations() {
    let _guard = gpu_lock();
    let Some(ctx) = test_context(64, 64) else {
        return;
    };
    if !ctx.compute_available().expect("compute availability") {
        eprintln!("skipping device-compute integration test: GPU compute unavailable");
        return;
    }

    // f32 median/range device operations.
    let n = 5;
    let src32 = ctx.device_buffer(n * 4, true).expect("src f32");
    let dst32 = ctx.device_buffer(n * 4, true).expect("dst f32");
    src32
        .write_f32s(0, &[1.0, 1.0, 100.0, 1.0, 1.0])
        .expect("write f32");
    ctx.cop_median5(&src32, &dst32, n).expect("device median5");
    assert_eq!(dst32.read_f32s(0, n).expect("read median"), vec![1.0; n]);
    ctx.cop_range(&src32, &dst32, n, 0.0, 2.0, RangeMode::Clamp)
        .expect("device range");
    assert_eq!(
        dst32.read_f32s(0, n).expect("read range"),
        vec![1.0, 1.0, 2.0, 1.0, 1.0]
    );
    let red32 = ctx.cop_reduce_f32(&src32, n).expect("device reduce f32");
    assert_eq!(red32.count, 5.0);
    assert_eq!(red32.max, 100.0);

    // f64 scan/reduction, including the explicitly supported in-place scan.
    let src64 = ctx.device_buffer(n * 8, true).expect("src f64");
    let dst64 = ctx.device_buffer(n * 8, true).expect("dst f64");
    src64
        .write_f64s(0, &[1.0, 2.0, 3.0, 4.0, 5.0])
        .expect("write f64");
    ctx.cop_scan_f64(&src64, &dst64, n)
        .expect("device scan f64");
    assert_eq!(
        dst64.read_f64s(0, n).expect("read scan"),
        vec![1.0, 3.0, 6.0, 10.0, 15.0]
    );
    ctx.cop_scan_f64(&src64, &src64, n)
        .expect("in-place device scan f64");
    assert_eq!(
        src64.read_f64s(0, n).expect("read in-place scan"),
        vec![1.0, 3.0, 6.0, 10.0, 15.0]
    );
    let red64 = ctx.cop_reduce_f64(&src64, n).expect("device reduce f64");
    assert_eq!(red64.sum, 35.0);

    let scan_input_u32 = ctx.device_buffer(4 * 4, true).expect("scan input u32");
    let scan_output_u32 = ctx.device_buffer(4 * 4, true).expect("scan output u32");
    scan_input_u32
        .write_u32s(0, &[1, 2, 3, 4])
        .expect("write u32");
    ctx.cop_scan_u32(&scan_input_u32, &scan_output_u32, 4)
        .expect("device scan u32");
    assert_eq!(
        scan_output_u32.read_u32s(0, 4).expect("read scan u32"),
        vec![1, 3, 6, 10]
    );

    // Two-phase device compaction for both f32 and f64 columns.
    let mask_values = [1_u32, 0, 1, 1];
    let cn = mask_values.len();
    let mask = ctx.device_buffer(cn * 4, true).expect("mask");
    mask.write_u32s(0, &mask_values).expect("write mask");
    let offsets = ctx.cop_compact_offsets(&mask, cn).expect("compact offsets");
    assert_eq!(offsets.capacity(), (cn + 1) * 4);
    assert_eq!(
        offsets.read_u32s(0, cn + 1).expect("read offsets"),
        vec![0, 1, 1, 2, 3]
    );

    let compact_src64 = ctx.device_buffer(cn * 8, true).expect("compact src f64");
    let compact_dst64 = ctx.device_buffer(cn * 8, true).expect("compact dst f64");
    compact_src64
        .write_f64s(0, &[10.0, 20.0, 30.0, 40.0])
        .expect("write compact f64");
    ctx.cop_compact_apply_f64(&compact_src64, &compact_dst64, &mask, &offsets, cn)
        .expect("compact apply f64");
    assert_eq!(
        compact_dst64.read_f64s(0, 3).expect("read compact f64"),
        vec![10.0, 30.0, 40.0]
    );

    let compact_src32 = ctx.device_buffer(cn * 4, true).expect("compact src f32");
    let compact_dst32 = ctx.device_buffer(cn * 4, true).expect("compact dst f32");
    compact_src32
        .write_f32s(0, &[10.0, 20.0, 30.0, 40.0])
        .expect("write compact f32");
    ctx.cop_compact_apply_f32(&compact_src32, &compact_dst32, &mask, &offsets, cn)
        .expect("compact apply f32");
    assert_eq!(
        compact_dst32.read_f32s(0, 3).expect("read compact f32"),
        vec![10.0, 30.0, 40.0]
    );

    // Device searchsorted/nearest.
    let keys_small = ctx.device_buffer(4 * 8, true).expect("search keys");
    let queries = ctx.device_buffer(3 * 8, true).expect("search queries");
    let out_idx = ctx.device_buffer(3 * 4, true).expect("search output");
    keys_small
        .write_f64s(0, &[0.0, 1.0, 2.0, 3.0])
        .expect("write keys");
    queries
        .write_f64s(0, &[0.5, 1.0, 4.0])
        .expect("write queries");
    ctx.cop_searchsorted_f64(&keys_small, 4, &queries, 3, SearchSide::Left, &out_idx)
        .expect("device searchsorted");
    assert_eq!(
        out_idx.read_i32s(0, 3).expect("read searchsorted"),
        vec![1, 1, 4]
    );
    ctx.cop_nearest_f64(&keys_small, 4, &queries, 3, &out_idx)
        .expect("device nearest");
    assert_eq!(
        out_idx.read_i32s(0, 3).expect("read nearest"),
        vec![0, 1, 3]
    );

    // Stable radix sort + keep-last dedup.
    let rn = 4;
    let keys = ctx.device_buffer(rn * 8, true).expect("radix keys");
    let payloads = ctx.device_buffer(rn * 4, true).expect("radix payloads");
    let keep_mask = ctx.device_buffer(rn * 4, true).expect("keep mask");
    keys.write_f64s(0, &[2.0, 1.0, 2.0, 1.0])
        .expect("write radix keys");
    payloads
        .write_u32s(0, &[0, 1, 2, 3])
        .expect("write payloads");
    ctx.cop_radix_sort_f64(&keys, &payloads, rn)
        .expect("radix sort");
    assert_eq!(
        keys.read_f64s(0, rn).expect("read sorted keys"),
        vec![1.0, 1.0, 2.0, 2.0]
    );
    assert_eq!(
        payloads.read_u32s(0, rn).expect("read sorted payloads"),
        vec![1, 3, 0, 2]
    );
    ctx.cop_dedup_keep_last(&keys, &payloads, rn, &keep_mask)
        .expect("dedup");
    assert_eq!(
        keep_mask.read_u32s(0, rn).expect("read keep mask"),
        vec![0, 1, 0, 1]
    );

    // Device-resident batched LM fit: one exact linear curve.
    let npts = 4;
    let nc = 1;
    let xs_buf = ctx.device_buffer(npts * 8, true).expect("lm xs");
    let ys_buf = ctx.device_buffer(npts * 8, true).expect("lm ys");
    let ws_buf = ctx.device_buffer(npts * 8, true).expect("lm ws");
    let off_buf = ctx.device_buffer((nc + 1) * 4, true).expect("lm offsets");
    let model_buf = ctx.device_buffer(nc * 4, true).expect("lm models");
    let p0_buf = ctx.device_buffer(nc * 5 * 8, true).expect("lm p0");
    let lo_buf = ctx.device_buffer(nc * 5 * 8, true).expect("lm lo");
    let hi_buf = ctx.device_buffer(nc * 5 * 8, true).expect("lm hi");
    let params_buf = ctx.device_buffer(nc * 5 * 8, true).expect("lm params");
    let cost_buf = ctx.device_buffer(nc * 8, true).expect("lm cost");
    xs_buf
        .write_f64s(0, &[0.0, 1.0, 2.0, 3.0])
        .expect("write lm xs");
    ys_buf
        .write_f64s(0, &[1.0, 3.0, 5.0, 7.0])
        .expect("write lm ys");
    ws_buf
        .write_f64s(0, &[1.0, 1.0, 1.0, 1.0])
        .expect("write lm weights");
    off_buf.write_u32s(0, &[0, 4]).expect("write lm offsets");
    model_buf
        .write_u32s(0, &[LmModel::Linear as u32])
        .expect("write lm model");
    p0_buf
        .write_f64s(0, &[0.0, 0.0, 0.0, 0.0, 0.0])
        .expect("write lm p0");
    lo_buf
        .write_f64s(0, &[-100.0, -100.0, -1.0, -1.0, -1.0])
        .expect("write lm lo");
    hi_buf
        .write_f64s(0, &[100.0, 100.0, 1.0, 1.0, 1.0])
        .expect("write lm hi");
    ctx.cop_lm_fit(DeviceLmFitInput {
        xs: &xs_buf,
        npts,
        ys: &ys_buf,
        weights: &ws_buf,
        point_offsets: &off_buf,
        model: &model_buf,
        initial_params: &p0_buf,
        lower_bounds: &lo_buf,
        upper_bounds: &hi_buf,
        nc,
        max_iter: 100,
        params_out: &params_buf,
        cost_out: &cost_buf,
    })
    .expect("device LM fit");
    let params = params_buf.read_f64s(0, 5).expect("read lm params");
    let cost = cost_buf.read_f64s(0, 1).expect("read lm cost")[0];
    assert!(cost < 1e-12, "unexpected device fit cost {cost}");
    assert_close(params[0], 1.0, 1e-8, "device linear offset");
    assert_close(params[1], 2.0, 1e-8, "device linear slope");

    // Device-resident bucket stats.
    let bn = 4;
    let buckets = 2;
    let bx = ctx.device_buffer(bn * 8, true).expect("bucket xs");
    let bv = ctx.device_buffer(bn * 8, true).expect("bucket values");
    let be = ctx
        .device_buffer((buckets + 1) * 8, true)
        .expect("bucket edges");
    let bs = ctx
        .device_buffer(buckets * 4 * 8, true)
        .expect("bucket stats");
    bx.write_f64s(0, &[0.1, 0.2, 1.2, 1.8])
        .expect("write bucket xs");
    bv.write_f64s(0, &[10.0, 20.0, 30.0, 40.0])
        .expect("write bucket values");
    be.write_f64s(0, &[0.0, 1.0, 2.0])
        .expect("write bucket edges");
    match ctx.cop_bucket_stats_f64(&bx, bn, &bv, &be, buckets, &bs) {
        Ok(()) => {
            let raw = bs.read_f64s(0, buckets * 4).expect("read bucket stats");
            assert_eq!(raw[0], 2.0);
            assert_eq!(raw[1], 30.0);
            assert_eq!(raw[4], 2.0);
            assert_eq!(raw[5], 70.0);
        }
        Err(err @ Error::Backend(_)) if err.to_string().contains("fp64") => {
            eprintln!("skipping device bucket-stats assertions: {err}");
        }
        Err(err) => panic!("device bucket stats failed unexpectedly: {err}"),
    }

    // Cross-context misuse and undersized buffers must be rejected client-side.
    let other = Context::new(64, 64).expect("second context");
    let err = other.cop_reduce_f64(&src64, n).unwrap_err();
    assert!(matches!(err, Error::InvalidInput(_)));
    let tiny = ctx.device_buffer(4, true).expect("tiny buffer");
    let err = ctx.cop_reduce_f64(&tiny, n).unwrap_err();
    assert!(matches!(err, Error::InvalidInput(_)));
}
