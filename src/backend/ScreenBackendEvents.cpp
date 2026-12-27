// volcano/backend/ScreenBackendEvents.cpp — GLFW input event
// translation, polling, and window-management helpers for
// ScreenBackend. See ScreenBackend.cpp for the model.
#include "ScreenBackendInternal.hpp"
#include "volcano/backend/ScreenBackend.hpp"
#include "../render/VulkanGpuServices.hpp"

#include <volcano/core/CommandBuffer.hpp>

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <iostream>
#include <stdexcept>

namespace volcano::backend {

namespace {

/// GLFW button index → mpl convention (1=left, 2=middle, 3=right,
/// 8=back, 9=forward — matching mpl's MouseButton enum).
int toMplButton(int b) {
    switch (b) {
        case GLFW_MOUSE_BUTTON_LEFT: return 1;
        case GLFW_MOUSE_BUTTON_MIDDLE: return 2;
        case GLFW_MOUSE_BUTTON_RIGHT: return 3;
        case GLFW_MOUSE_BUTTON_4: return 8;  // mpl "back"
        case GLFW_MOUSE_BUTTON_5: return 9;  // mpl "forward"
        default: return b + 1;
    }
}

/// GLFW keycode → printable ASCII. GLFW keycodes for letters are the
/// uppercase ASCII codes; digits are the ASCII digits.
char toAscii(int kc, bool shift) {
    if (kc >= GLFW_KEY_A && kc <= GLFW_KEY_Z)
        return char('a' + (kc - GLFW_KEY_A));
    if (kc >= GLFW_KEY_0 && kc <= GLFW_KEY_9) {
        static constexpr char shifted[] = ")!@#$%^&*(";
        return shift ? shifted[kc - GLFW_KEY_0] : char(kc);
    }
    switch (kc) {
        case GLFW_KEY_SPACE: return ' ';
        case GLFW_KEY_MINUS: return shift ? '_' : '-';
        case GLFW_KEY_EQUAL: return shift ? '+' : '=';
        case GLFW_KEY_LEFT_BRACKET: return shift ? '{' : '[';
        case GLFW_KEY_RIGHT_BRACKET: return shift ? '}' : ']';
        case GLFW_KEY_SEMICOLON: return shift ? ':' : ';';
        case GLFW_KEY_APOSTROPHE: return shift ? '"' : '\'';
        case GLFW_KEY_COMMA: return shift ? '<' : ',';
        case GLFW_KEY_PERIOD: return shift ? '>' : '.';
        case GLFW_KEY_SLASH: return shift ? '?' : '/';
        case GLFW_KEY_BACKSLASH: return shift ? '|' : '\\';
        case GLFW_KEY_GRAVE_ACCENT: return shift ? '~' : '`';
        default: return 0;
    }
}

/// GLFW keycode → mpl key name for non-printable keys.
const char* keyName(int kc) {
    switch (kc) {
        case GLFW_KEY_ENTER: case GLFW_KEY_KP_ENTER: return "enter";
        case GLFW_KEY_ESCAPE: return "escape";
        case GLFW_KEY_BACKSPACE: return "backspace";
        case GLFW_KEY_TAB: return "tab";
        case GLFW_KEY_DELETE: return "delete";
        case GLFW_KEY_LEFT: return "left";
        case GLFW_KEY_RIGHT: return "right";
        case GLFW_KEY_UP: return "up";
        case GLFW_KEY_DOWN: return "down";
        case GLFW_KEY_HOME: return "home";
        case GLFW_KEY_END: return "end";
        case GLFW_KEY_PAGE_UP: return "pageup";
        case GLFW_KEY_PAGE_DOWN: return "pagedown";
        case GLFW_KEY_LEFT_SHIFT: case GLFW_KEY_RIGHT_SHIFT: return "shift";
        case GLFW_KEY_LEFT_CONTROL: case GLFW_KEY_RIGHT_CONTROL: return "control";
        case GLFW_KEY_LEFT_ALT: case GLFW_KEY_RIGHT_ALT: return "alt";
        default: return nullptr;
    }
}

/// Unicode codepoint → UTF-8 (GLFW char callback gives codepoints).
std::string utf8(unsigned int cp) {
    std::string s;
    if (cp < 0x80) {
        s += char(cp);
    } else if (cp < 0x800) {
        s += char(0xC0 | (cp >> 6));
        s += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        s += char(0xE0 | (cp >> 12));
        s += char(0x80 | ((cp >> 6) & 0x3F));
        s += char(0x80 | (cp & 0x3F));
    } else {
        s += char(0xF0 | (cp >> 18));
        s += char(0x80 | ((cp >> 12) & 0x3F));
        s += char(0x80 | ((cp >> 6) & 0x3F));
        s += char(0x80 | (cp & 0x3F));
    }
    return s;
}

} // namespace

int ScreenBackend::buttonMask() const {
    int out = 0;
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) out |= 1;
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS) out |= 2;
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) out |= 4;
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_4) == GLFW_PRESS) out |= 8;
    if (glfwGetMouseButton(window_, GLFW_MOUSE_BUTTON_5) == GLFW_PRESS) out |= 16;
    return out;
}

void ScreenBackend::fillMods(InputEvent& ev, int mods) {
    ev.shift = (mods & GLFW_MOD_SHIFT) != 0;
    ev.ctrl = (mods & GLFW_MOD_CONTROL) != 0;
    ev.alt = (mods & GLFW_MOD_ALT) != 0;
}

void ScreenBackend::onFramebufferSize(int w, int h) {
    resized_ = true;
    InputEvent ev{};
    ev.type = InputEvent::Type::Resize;
    ev.width = uint32_t(w);
    ev.height = uint32_t(h);
    pendingEvents_.push_back(ev);
}

void ScreenBackend::onMouseButton(int button, int action, int mods) {
    double cx, cy;
    glfwGetCursorPos(window_, &cx, &cy);
    InputEvent ev{};
    ev.type = action == GLFW_PRESS ? InputEvent::Type::ButtonPress
                                   : InputEvent::Type::ButtonRelease;
    ev.x = float(cx);
    ev.y = float(cy);
    ev.button = toMplButton(button);
    ev.buttons = buttonMask();
    // GLFW reports no click counts — detect double clicks by timing.
    if (action == GLFW_PRESS) {
        double t = glfwGetTime();
        if (button == lastClickButton_ &&
            t - lastClickTime_ < 0.3 &&
            std::abs(float(cx) - lastClickX_) < 5.0f &&
            std::abs(float(cy) - lastClickY_) < 5.0f)
            ev.dblclick = true;
        lastClickTime_ = t;
        lastClickButton_ = button;
        lastClickX_ = float(cx);
        lastClickY_ = float(cy);
    }
    fillMods(ev, mods);
    pendingEvents_.push_back(ev);
}

void ScreenBackend::onCursorPos(double x, double y) {
    InputEvent ev{};
    ev.type = InputEvent::Type::Motion;
    ev.x = float(x);
    ev.y = float(y);
    ev.buttons = buttonMask();
    int mods = 0;
    if (glfwGetKey(window_, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
        glfwGetKey(window_, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS)
        mods |= GLFW_MOD_SHIFT;
    if (glfwGetKey(window_, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
        glfwGetKey(window_, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS)
        mods |= GLFW_MOD_CONTROL;
    if (glfwGetKey(window_, GLFW_KEY_LEFT_ALT) == GLFW_PRESS ||
        glfwGetKey(window_, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS)
        mods |= GLFW_MOD_ALT;
    fillMods(ev, mods);
    pendingEvents_.push_back(ev);
}

void ScreenBackend::onScroll(double /*xoff*/, double yoff) {
    double cx, cy;
    glfwGetCursorPos(window_, &cx, &cy);
    InputEvent ev{};
    ev.type = InputEvent::Type::Scroll;
    ev.step = float(yoff);
    ev.x = float(cx);
    ev.y = float(cy);
    ev.buttons = buttonMask();
    int mods = 0;
    if (glfwGetKey(window_, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
        glfwGetKey(window_, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS)
        mods |= GLFW_MOD_SHIFT;
    if (glfwGetKey(window_, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
        glfwGetKey(window_, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS)
        mods |= GLFW_MOD_CONTROL;
    if (glfwGetKey(window_, GLFW_KEY_LEFT_ALT) == GLFW_PRESS ||
        glfwGetKey(window_, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS)
        mods |= GLFW_MOD_ALT;
    fillMods(ev, mods);
    pendingEvents_.push_back(ev);
}

void ScreenBackend::onKey(int key, int /*scancode*/, int action,
                          int mods) {
    InputEvent ev{};
    ev.type = action == GLFW_RELEASE ? InputEvent::Type::KeyRelease
                                     : InputEvent::Type::KeyPress;
    fillMods(ev, mods);
    ev.keycode = uint32_t(key);
    ev.key = toAscii(key, ev.shift);
    if (ev.key == 0)
        if (const char* n = keyName(key)) ev.text = n;
    double cx, cy;
    glfwGetCursorPos(window_, &cx, &cy);
    ev.x = float(cx);
    ev.y = float(cy);
    ev.buttons = buttonMask();
    pendingEvents_.push_back(ev);
}

void ScreenBackend::onChar(unsigned int codepoint) {
    InputEvent ev{};
    ev.type = InputEvent::Type::TextInput;
    ev.text = utf8(codepoint);
    pendingEvents_.push_back(ev);
}

void ScreenBackend::cbFramebufferSize(GLFWwindow* w, int width,
                                      int height) {
    static_cast<ScreenBackend*>(glfwGetWindowUserPointer(w))
        ->onFramebufferSize(width, height);
}
void ScreenBackend::cbMouseButton(GLFWwindow* w, int button, int action,
                                  int mods) {
    static_cast<ScreenBackend*>(glfwGetWindowUserPointer(w))
        ->onMouseButton(button, action, mods);
}
void ScreenBackend::cbCursorPos(GLFWwindow* w, double x, double y) {
    static_cast<ScreenBackend*>(glfwGetWindowUserPointer(w))
        ->onCursorPos(x, y);
}
void ScreenBackend::cbScroll(GLFWwindow* w, double xoff, double yoff) {
    static_cast<ScreenBackend*>(glfwGetWindowUserPointer(w))
        ->onScroll(xoff, yoff);
}
void ScreenBackend::cbKey(GLFWwindow* w, int key, int scancode,
                          int action, int mods) {
    static_cast<ScreenBackend*>(glfwGetWindowUserPointer(w))
        ->onKey(key, scancode, action, mods);
}
void ScreenBackend::cbChar(GLFWwindow* w, unsigned int cp) {
    static_cast<ScreenBackend*>(glfwGetWindowUserPointer(w))
        ->onChar(cp);
}
void ScreenBackend::cbClose(GLFWwindow* w) {
    static_cast<ScreenBackend*>(glfwGetWindowUserPointer(w))
        ->closeRequested_ = true;
}

bool ScreenBackend::pollEvents() {
    glfwPollEvents();
    return !closeRequested_ && !glfwWindowShouldClose(window_);
}

std::vector<InputEvent> ScreenBackend::takeEvents() {
    auto out = std::move(pendingEvents_);
    pendingEvents_.clear();
    return out;
}

void ScreenBackend::setWindowTitle(std::string_view title) {
    glfwSetWindowTitle(window_, std::string(title).c_str());
}

void ScreenBackend::toggleFullscreen() {
    if (!fullscreen_) {
        glfwGetWindowPos(window_, &savedX_, &savedY_);
        glfwGetWindowSize(window_, &savedW_, &savedH_);
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = glfwGetVideoMode(mon);
        glfwSetWindowMonitor(window_, mon, 0, 0, mode->width,
                             mode->height, mode->refreshRate);
        fullscreen_ = true;
    } else {
        glfwSetWindowMonitor(window_, nullptr, savedX_, savedY_,
                             savedW_, savedH_, GLFW_DONT_CARE);
        fullscreen_ = false;
    }
}
} // namespace volcano::backend
