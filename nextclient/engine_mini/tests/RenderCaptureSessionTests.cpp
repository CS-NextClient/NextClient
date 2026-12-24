#include <gtest/gtest.h>

#include "RendererOwnerTestSupport.h"

TEST(RenderCaptureSession, IndependentSessionsKeepSeparateComparisonFrames)
{
    renderer_test::CaptureBackend first_backend;
    renderer_test::CaptureBackend second_backend;
    render::RenderCaptureSession first(first_backend);
    render::RenderCaptureSession second(second_backend);
    first.Begin("first");
    second.Begin("second");
    first.OnSceneEnd();
    EXPECT_EQ(first_backend.captures, (std::vector<std::string>{"first_off"}));
    EXPECT_FALSE(first.is_stock_frame());
    EXPECT_TRUE(second.is_stock_frame());
    first.OnSceneEnd();
    EXPECT_FALSE(first.is_pending());
    EXPECT_TRUE(second.is_pending());
    EXPECT_EQ(first_backend.reports, 1u);
    second.Cancel();
    EXPECT_FALSE(second.is_stock_frame());
    EXPECT_TRUE(second_backend.captures.empty());
}

TEST(RenderCaptureSession, IdleAndRepeatedCancellationHaveNoExternalWork)
{
    renderer_test::CaptureBackend backend;
    render::RenderCaptureSession capture(backend);
    capture.OnSceneEnd();
    capture.Cancel();
    EXPECT_TRUE(backend.captures.empty());
    capture.Begin("failure");
    backend.capture_result = false;
    capture.OnSceneEnd();
    capture.Cancel();
    EXPECT_FALSE(capture.is_pending());
    EXPECT_EQ(backend.reports, 0u);
}

TEST(RenderCaptureSession, CancellationDuringFramebufferCaptureStopsTheSecondFrame)
{
    renderer_test::CaptureBackend backend;
    render::RenderCaptureSession capture(backend);
    capture.Begin("nested");
    backend.on_capture = [&] { capture.Cancel(); };
    capture.OnSceneEnd();
    capture.OnSceneEnd();
    EXPECT_FALSE(capture.is_pending());
    EXPECT_EQ(backend.captures.size(), 1u);
    EXPECT_EQ(backend.reports, 0u);
}
