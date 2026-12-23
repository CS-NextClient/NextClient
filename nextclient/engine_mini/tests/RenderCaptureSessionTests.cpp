#include <gtest/gtest.h>

#include "RendererOwnerTestSupport.h"

TEST(RenderCaptureSession, IndependentSessionsKeepSeparateComparisonFrames)
{
    renderer_test::CaptureBackend first_backend;
    renderer_test::CaptureBackend second_backend;
    render::RenderCaptureSession first(first_backend);
    render::RenderCaptureSession second(second_backend);
    goldsrc::cvar_t first_materials{};
    first_materials.string = const_cast<char*>("003");
    first.Begin("first", &first_materials);
    second.Begin("second", nullptr);
    ASSERT_EQ(first_backend.changes.size(), 1u);
    EXPECT_EQ(first_backend.changes[0].first, &first_materials);
    first.OnSceneEnd();
    EXPECT_EQ(first_backend.captures, (std::vector<std::string>{"first_off"}));
    EXPECT_FALSE(first.is_stock_frame());
    EXPECT_TRUE(second.is_stock_frame());
    first.OnSceneEnd();
    EXPECT_FALSE(first.is_pending());
    EXPECT_TRUE(second.is_pending());
    EXPECT_STREQ(first_materials.string, "003");
    EXPECT_EQ(first_backend.reports, 1u);
    second.Cancel();
    EXPECT_FALSE(second.is_stock_frame());
    EXPECT_TRUE(second_backend.changes.empty());
}

TEST(RenderCaptureSession, IdleAndRepeatedCancellationHaveNoExternalWork)
{
    renderer_test::CaptureBackend backend;
    render::RenderCaptureSession capture(backend);
    capture.OnSceneEnd();
    capture.Cancel();
    EXPECT_TRUE(backend.changes.empty());
    EXPECT_TRUE(backend.captures.empty());
    capture.Begin("failure", nullptr);
    backend.capture_result = false;
    capture.OnSceneEnd();
    capture.Cancel();
    EXPECT_FALSE(capture.is_pending());
    EXPECT_TRUE(backend.changes.empty());
    EXPECT_EQ(backend.reports, 0u);
}

TEST(RenderCaptureSession, NestedCancellationDuringSuppressionCannotReapplyOffAfterRestoration)
{
    renderer_test::CaptureBackend backend;
    render::RenderCaptureSession capture(backend);
    goldsrc::cvar_t materials{};
    materials.string = const_cast<char*>("5.00");
    bool nested = false;
    backend.on_set = [&] {
        if (!nested)
        {
            nested = true;
            capture.Cancel();
        }
    };
    capture.Begin("nested", &materials);
    EXPECT_FALSE(capture.is_pending());
    EXPECT_STREQ(materials.string, "5.00");
    EXPECT_EQ(backend.changes.size(), 2u);
}

TEST(RenderCaptureSession, CancellationDuringFramebufferCaptureStopsTheSecondFrame)
{
    renderer_test::CaptureBackend backend;
    render::RenderCaptureSession capture(backend);
    capture.Begin("nested", nullptr);
    backend.on_capture = [&] { capture.Cancel(); };
    capture.OnSceneEnd();
    capture.OnSceneEnd();
    EXPECT_FALSE(capture.is_pending());
    EXPECT_EQ(backend.captures.size(), 1u);
    EXPECT_EQ(backend.reports, 0u);
}
