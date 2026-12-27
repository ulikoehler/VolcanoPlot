// volcano/backend/ScreenBackendInternal.hpp — helpers shared by the
// ScreenBackend translation units (ScreenBackend*.cpp). Originally
// file-local in ScreenBackend.cpp; now inline so every TU sees
// identical copies.
#pragma once

#include "volcano/backend/ScreenBackend.hpp"

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace volcano::backend {

inline vk::SurfaceFormatKHR pickFormat(const std::vector<vk::SurfaceFormatKHR>& formats) {
    for (const auto& f : formats) {
        if (f.format == vk::Format::eB8G8R8A8Unorm &&
            f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) return f;
    }
    return formats.front();
}

inline vk::PresentModeKHR pickPresentMode(const std::vector<vk::PresentModeKHR>& modes) {
    for (auto m : modes) if (m == vk::PresentModeKHR::eMailbox) return m;
    return vk::PresentModeKHR::eFifo;
}

inline vk::Extent2D pickExtent(const vk::SurfaceCapabilitiesKHR& caps, GLFWwindow* win) {
    if (caps.currentExtent.width != UINT32_MAX) return caps.currentExtent;
    int w, h;
    glfwGetFramebufferSize(win, &w, &h);
    vk::Extent2D extent;
    extent.width = std::clamp<uint32_t>(w, caps.minImageExtent.width, caps.maxImageExtent.width);
    extent.height = std::clamp<uint32_t>(h, caps.minImageExtent.height, caps.maxImageExtent.height);
    return extent;
}

} // namespace volcano::backend
