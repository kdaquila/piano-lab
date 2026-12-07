#pragma once

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/render_config.hpp>

#include <cstddef>
#include <span>
#include <vector>

/// Test helpers for engine-core.
namespace pianolab::engine_core::testing {

/// A validated render configuration with the given `maxBlock` and the default sample rate.
inline Valid<RenderConfig> testRender(std::size_t maxBlock) {
    return validate(RenderConfig{.maxBlock = maxBlock}).config;
}

/// `left` as the left channel, beside a right channel of its own (as long), for tests that
/// listen to the left: what the keys push on their body is heard in both.
inline Stereo withRight(std::span<float> left) {
    thread_local std::vector<float> right;
    right.assign(left.size(), 0.0F);
    return {.left = left, .right = std::span(right)};
}

/// A trivial key model for testing the keyboard on its own: outputs a constant `value` while
/// held, and nothing otherwise.
struct ConstantKey {
    bool held = false;
    float value = 1.0F;
};

/// Marks the key as held; the velocity is ignored.
[[nodiscard]] inline ConstantKey strike(ConstantKey key, float /*velocity*/) noexcept {
    key.held = true;
    return key;
}

/// Marks the key as not held.
[[nodiscard]] inline ConstantKey release(ConstantKey key) noexcept {
    key.held = false;
    return key;
}

/// Changes nothing: a key that isn't held stays silent.
[[nodiscard]] inline ConstantKey lift(ConstantKey key) noexcept {
    return key;
}

/// Pushes the key's constant value on its body at every sample.
[[nodiscard]] inline ConstantKey renderAdd(ConstantKey key, KeySound out) noexcept {
    for (float& sample : out.body) {
        sample += key.value;
    }
    return key;
}

/// True when the key isn't held.
[[nodiscard]] inline bool isSilent(const ConstantKey& key) noexcept {
    return !key.held;
}

} // namespace pianolab::engine_core::testing
