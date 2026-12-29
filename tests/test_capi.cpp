#include <volcano/capi.h>

#include <gtest/gtest.h>

#include <cstddef>

class CapiFoundation : public ::testing::Test {
protected:
    vp_context* ctx = nullptr;
    vp_figure* fig = nullptr;

    void SetUp() override {
        if (vp_context_create(&ctx, 320, 240) != VP_OK) {
            ctx = nullptr;
            GTEST_SKIP() << "headless Vulkan backend unavailable";
        }
        fig = vp_figure_create(ctx);
        ASSERT_NE(fig, nullptr);
    }

    void TearDown() override {
        if (fig) vp_figure_destroy(ctx, fig);
        if (ctx) vp_context_destroy(ctx);
    }
};

TEST(CapiFoundationApi, VersionAndInvalidContextArgs) {
    uint32_t major = 0, minor = 0;
    EXPECT_EQ(vp_api_version(&major, &minor), VP_OK);
    EXPECT_EQ(major, VP_API_VERSION_MAJOR);
    EXPECT_EQ(minor, VP_API_VERSION_MINOR);
    EXPECT_EQ(vp_api_version(nullptr, &minor), VP_ERR_INVALID_ARG);
    vp_context* ctx = reinterpret_cast<vp_context*>(0x1);
    EXPECT_EQ(vp_context_create(&ctx, 0, 0), VP_ERR_INVALID_ARG);
}

TEST_F(CapiFoundation, DefaultAxesAndPerAxesPlot) {
    vp_axes* ax = vp_figure_default_axes(fig);
    ASSERT_NE(ax, nullptr);
    float xs[] = {0.0f, 1.0f};
    float ys[] = {0.0f, 1.0f};
    EXPECT_EQ(vp_axes_plot_line(ax, xs, ys, 2, "#ff0000"), VP_OK);
    EXPECT_EQ(vp_axes_set_xlim_d(ax, -1.0, 2.0), VP_OK);
    EXPECT_EQ(vp_axes_set_ylim(ax, -1.0f, 2.0f), VP_OK);
    EXPECT_EQ(vp_axes_set_yscale(ax, "log"), VP_OK);
    EXPECT_EQ(vp_axes_set_yscale(ax, "not-a-scale"), VP_ERR_INVALID_ARG);
}

TEST_F(CapiFoundation, SubplotsSharesAndFraction) {
    vp_axes** axes = nullptr;
    size_t count = 0;
    ASSERT_EQ(vp_subplots_create(fig, 2, 1, 1, 0, &axes, &count), VP_OK);
    ASSERT_EQ(count, 2u);
    ASSERT_NE(axes, nullptr);
    float xs[] = {0.0f, 1.0f};
    float ys[] = {0.0f, 1.0f};
    EXPECT_EQ(vp_axes_plot_line(axes[0], xs, ys, 2, "C0"), VP_OK);
    EXPECT_EQ(vp_axes_plot_line(axes[1], xs, ys, 2, "C1"), VP_OK);
    vp_axes_array_destroy(axes);

    vp_axes* fraction = vp_axes_create_fraction(fig, 0.7f, 0.7f, 0.2f, 0.2f);
    EXPECT_NE(fraction, nullptr);
    vp_axes_destroy(fig, fraction);
}

TEST_F(CapiFoundation, TickAndDateOptions) {
    vp_axes* ax = vp_figure_default_axes(fig);
    ASSERT_NE(ax, nullptr);
    double ticks[] = {0.0, 0.5, 1.0};
    EXPECT_EQ(vp_axes_set_ticks(ax, 0, ticks, 3, nullptr, 0), VP_OK);
    double got[4] = {};
    size_t got_count = 0;
    EXPECT_EQ(vp_axes_get_ticks(ax, 0, got, 4, &got_count), VP_OK);
    EXPECT_EQ(got_count, 3u);
    EXPECT_EQ(vp_axes_date(ax, 0), VP_OK);
    EXPECT_EQ(vp_axes_set_date_formatter(ax, 0, "%d.%m.%Y"), VP_OK);
    EXPECT_EQ(vp_axes_set_tick_label_rotation(ax, 0, 30.0f, "right"), VP_OK);
    EXPECT_EQ(vp_axes_minorticks(ax, 1, 1), VP_OK);
}

TEST(CapiAbiValidation, StyleStructSizes) {
    EXPECT_EQ(vp_struct_validate(sizeof(vp_line_style), 10), VP_OK);
    EXPECT_EQ(vp_struct_validate(sizeof(vp_scatter_style), 11), VP_OK);
    EXPECT_EQ(vp_struct_validate(sizeof(vp_legend_options), 12), VP_OK);
    EXPECT_EQ(vp_struct_validate(sizeof(vp_text_style), 13), VP_OK);
    EXPECT_EQ(vp_struct_validate(1, 10), VP_ERR_INVALID_ARG);
    EXPECT_EQ(vp_struct_validate(0, 999), VP_ERR_INVALID_ARG);
}

TEST_F(CapiFoundation, StyledPlotAndReferenceArtists) {
    vp_axes* ax = vp_figure_default_axes(fig);
    ASSERT_NE(ax, nullptr);
    float xs[] = {0.0f, 1.0f, 2.0f};
    float ys[] = {0.0f, 1.0f, 0.5f};
    vp_line_style line = {};
    line.struct_size = sizeof(line);
    line.color = "#336699";
    line.label = "styled";
    line.linewidth = 1.5f;
    line.alpha = 1.0f;
    line.linestyle = "--";
    EXPECT_EQ(vp_axes_plot_line_styled(ax, xs, ys, 3, &line), VP_OK);

    vp_scatter_style scatter = {};
    scatter.struct_size = sizeof(scatter);
    scatter.color = "red";
    scatter.label = "points";
    scatter.size = 8.0f;
    EXPECT_EQ(vp_axes_plot_scatter_styled(ax, xs, ys, 3, &scatter), VP_OK);
    EXPECT_EQ(vp_axes_fill_between(ax, xs, ys, nullptr, 3, "C0", "band"), VP_OK);
    EXPECT_EQ(vp_axes_step(ax, xs, ys, 3, "mid", "green", 1.5f, "step"), VP_OK);
    EXPECT_EQ(vp_axes_axhline(ax, 0.5f, "k", 1.0f, "h"), VP_OK);
    EXPECT_EQ(vp_axes_axvspan(ax, 0.2f, 1.2f, "#cccccc", "span"), VP_OK);
    EXPECT_EQ(vp_axes_text(ax, 0.5f, 0.5f, "label", "axes", nullptr), VP_OK);
    const char* cats[] = {"A", "B", "C"};
    EXPECT_EQ(vp_axes_set_categories(ax, 0, cats, 3), VP_OK);
}

TEST_F(CapiFoundation, ThreeDRemainders) {
    vp_axes* ax = vp_figure_default_axes(fig);
    ASSERT_NE(ax, nullptr);
    vp_axes* twin = vp_axes_create_fraction(fig, 0.0f, 0.0f, 1.0f, 1.0f);
    ASSERT_NE(twin, nullptr);
    EXPECT_EQ(vp_axes_share_z(ax, twin), VP_OK);
    EXPECT_EQ(vp_axes_set_zscale(ax, "log"), VP_OK);
    EXPECT_EQ(vp_axes_set_zlim(ax, 1.0, 100.0), VP_OK);
    EXPECT_EQ(vp_axes_set_zmargin(ax, 0.05f), VP_OK);
    EXPECT_EQ(vp_axes_set_pane_color(ax, 0, "#d0d0d0"), VP_OK);
    EXPECT_EQ(vp_axes_mouse_init(ax, 1), VP_OK);
}
