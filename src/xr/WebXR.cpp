#include "WebXR.hpp"

#ifdef FE_INCLUDE_WEBXR
#include <algorithm>
#include <array>
#include <cmath>
#include "../Log.hpp"

extern "C" void FE_WebXR_Js_CheckSupport();
extern "C" void FE_WebXR_Js_RequestSession();
extern "C" void FE_WebXR_Js_ExitSession();
extern "C" void FE_WebXR_Js_SetHaptic(int hand, float amplitude, int durationMs);

namespace {

	int Bit(float mask, int index) {
		return (static_cast<int>(mask) >> index) & 1;
	}

	glm::vec3 ReadVec3(const float* data, int count, int base) {
		if (base + 2 >= count) return glm::vec3(0.0f);
		return glm::vec3(data[base], data[base + 1], data[base + 2]);
	}

	glm::quat ReadQuat(const float* data, int count, int base) {
		if (base + 3 >= count) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		return glm::quat(data[base + 3], data[base], data[base + 1], data[base + 2]);
	}

	glm::vec4 ReadFov(const float* data, int count, int base) {
		if (base + 3 >= count) return glm::vec4(0.0f);
		return glm::vec4(data[base], data[base + 1], data[base + 2], data[base + 3]);
	}

	glm::mat4 ReadMat4(const float* data, int count, int base) {
		if (base + 15 >= count) return glm::mat4(1.0f);
		glm::mat4 matrix(1.0f);
		for (int column = 0; column < 4; ++column)
			for (int row = 0; row < 4; ++row)
				matrix[column][row] = data[base + column * 4 + row];
		return matrix;
	}

	float ReadFloat(const float* data, int count, int index) {
		return index >= 0 && index < count ? data[index] : 0.0f;
	}

	bool IsValidFov(const glm::vec4& fov) {
		constexpr float maxHalfFov = 1.55f;
		return std::isfinite(fov.x) && std::isfinite(fov.y) &&
			std::isfinite(fov.z) && std::isfinite(fov.w) &&
			fov.x < fov.y && fov.z < fov.w &&
			std::abs(fov.x) < maxHalfFov && std::abs(fov.y) < maxHalfFov &&
			std::abs(fov.z) < maxHalfFov && std::abs(fov.w) < maxHalfFov;
	}

	glm::vec4 MakeSafeFov(glm::vec4 fov) {
		constexpr float maxHalfFov = 1.55f;
		constexpr float defaultHalfFov = 0.785398163f;
		if (!std::isfinite(fov.x) || !std::isfinite(fov.y) || fov.x >= fov.y ||
			std::abs(fov.x) >= maxHalfFov || std::abs(fov.y) >= maxHalfFov) {
			fov.x = -defaultHalfFov;
			fov.y = defaultHalfFov;
		}
		if (!std::isfinite(fov.z) || !std::isfinite(fov.w) || fov.z >= fov.w ||
			std::abs(fov.z) >= maxHalfFov || std::abs(fov.w) >= maxHalfFov) {
			fov.z = -defaultHalfFov;
			fov.w = defaultHalfFov;
		}
		return fov;
	}

	bool IsValidViewport(const glm::ivec4& viewport, uint32_t width, uint32_t height) {
		return viewport.x >= 0 && viewport.y >= 0 && viewport.z >= 0 && viewport.w >= 0 &&
			static_cast<uint64_t>(viewport.x) + static_cast<uint64_t>(viewport.z) <= width &&
			static_cast<uint64_t>(viewport.y) + static_cast<uint64_t>(viewport.w) <= height;
	}

}

namespace fe::xr {

	struct WebXR::Impl {
		bool supported = false;
		bool requested = false;
		bool sessionActive = false;
		bool passthroughEnabled = false;
		bool invalidFovWarningIssued = false;
		bool invalidViewportWarningIssued = false;
		uint32_t width = 0;
		uint32_t height = 0;
		std::vector<View> views;
		std::array<glm::ivec4, 2> viewports{};
		InputState input;
		float heldMask = 0.0f;
		std::array<bool, 6> buttonPressed{};
		std::array<bool, 2> gripHeld{};
		std::array<bool, 2> gripPressed{};
		HandState inactiveHand;
	};

	WebXR::WebXR() : impl(std::make_unique<Impl>()) {}
	WebXR::~WebXR() = default;

	bool WebXR::init(const GraphicsBinding&) {
		FE_WebXR_Js_CheckSupport();
		return true;
	}

	bool WebXR::GetVulkanRequirements(VulkanRequirements&) { return false; }
	bool WebXR::GetVulkanGraphicsDevice(void*, void*&) { return false; }

	bool WebXR::IsInstanceValid() const {
		return impl->supported || impl->requested || impl->sessionActive;
	}

	bool WebXR::IsSessionRunning() const { return impl->sessionActive; }
	bool WebXR::IsPassthroughSupported() const { return false; }
	bool WebXR::IsPassthroughEnabled() const { return impl->passthroughEnabled; }

	void WebXR::SetPassthroughEnabled(bool enabled) {
		impl->passthroughEnabled = enabled;
	}

	bool WebXR::IsHandTrackingSupported() const { return false; }
	void WebXR::PollEvents() {}
	void WebXR::DestroySwapchain() {}
	void WebXR::UpdateInput(int64_t) {}

	bool WebXR::CreateSwapchain(int64_t, SwapchainInfo& info) {
		info.width = impl->width ? impl->width : 1024;
		info.height = impl->height ? impl->height : 1024;
		info.viewCount = impl->views.empty() ? 2 : static_cast<uint32_t>(impl->views.size());
		info.images.assign(1, 0);
		return true;
	}

	bool WebXR::BeginFrame(uint32_t& imageIndex, std::vector<View>& views) {
		imageIndex = 0;
		views = impl->views;
		return impl->sessionActive && !views.empty();
	}

	void WebXR::EndFrame() {}

	void WebXR::RequestExitSession() {
		if (!impl->sessionActive) return;
		FE_WebXR_Js_ExitSession();
	}

	void WebXR::Shutdown() {
		if (impl->sessionActive) FE_WebXR_Js_ExitSession();
		impl->sessionActive = false;
		impl->requested = false;
		impl->views.clear();
	}

	const WebXR::InputState& WebXR::GetInputState() const {
		return impl->input;
	}

	WebXR::InputState WebXR::GetWorldInputState(const glm::vec3& worldOrigin, const glm::quat& worldRotation) const {
		InputState result = impl->input;
		const auto position = [&](const glm::vec3& p) { return worldOrigin + worldRotation * p; };
		const auto orientation = [&](const glm::quat& q) { return worldRotation * q; };

		result.headPosition = position(result.headPosition);
		result.headOrientation = orientation(result.headOrientation);
		result.leftGripPosition = position(result.leftGripPosition);
		result.leftAimPosition = position(result.leftAimPosition);
		result.rightGripPosition = position(result.rightGripPosition);
		result.rightAimPosition = position(result.rightAimPosition);
		result.leftGripOrientation = orientation(result.leftGripOrientation);
		result.leftAimOrientation = orientation(result.leftAimOrientation);
		result.rightGripOrientation = orientation(result.rightGripOrientation);
		result.rightAimOrientation = orientation(result.rightAimOrientation);
		return result;
	}

	glm::vec3 WebXR::GetControllerPosition(Hand hand, ControllerPose pose) const {
		const bool left = hand == Hand::Left;
		if (pose == ControllerPose::Grip)
			return left ? impl->input.leftGripPosition : impl->input.rightGripPosition;
		return left ? impl->input.leftAimPosition : impl->input.rightAimPosition;
	}

	bool WebXR::IsControllerPoseActive(Hand hand, ControllerPose pose) const {
		const bool left = hand == Hand::Left;
		if (pose == ControllerPose::Grip)
			return left ? impl->input.leftGripPoseActive : impl->input.rightGripPoseActive;
		return left ? impl->input.leftAimPoseActive : impl->input.rightAimPoseActive;
	}

	bool WebXR::IsHandTrackingActive(Hand) const { return false; }
	const WebXR::HandState& WebXR::GetHandState(Hand) const { return impl->inactiveHand; }
	const WebXR::HandJointPose& WebXR::GetHandJointPose(Hand, HandJoint) const {
		static const HandJointPose inactive;
		return inactive;
	}

	bool WebXR::WasButtonPressed(Button button) const {
		return impl->buttonPressed[static_cast<size_t>(button)];
	}

	bool WebXR::ConsumeButtonPress(Button button) {
		auto& pressed = impl->buttonPressed[static_cast<size_t>(button)];
		const bool result = pressed;
		pressed = false;
		return result;
	}

	bool WebXR::IsButtonHeld(Button button) const {
		const int index = static_cast<int>(button);
		return Bit(impl->heldMask, index) != 0;
	}

	bool WebXR::IsGripPressed(Hand hand) const {
		return impl->gripHeld[hand == Hand::Left ? 0 : 1];
	}

	bool WebXR::ConsumeGripPress(Hand hand) {
		auto& pressed = impl->gripPressed[hand == Hand::Left ? 0 : 1];
		const bool result = pressed;
		pressed = false;
		return result;
	}

	void WebXR::TriggerHaptic(Hand hand, float amplitude, float durationSeconds) {
		const int handIndex = hand == Hand::Left ? 0 : 1;
		const float clampedAmplitude = std::clamp(amplitude, 0.0f, 1.0f);
		const int durationMs = static_cast<int>(std::clamp(durationSeconds, 0.0f, 1.0f) * 1000.0f);
		fe::Log("[WebXR] Haptic bridge call hand=%s amplitude=%.3f durationMs=%d sessionActive=%d",
			handIndex == 0 ? "left" : "right", clampedAmplitude, durationMs, impl->sessionActive ? 1 : 0);
		FE_WebXR_Js_SetHaptic(handIndex, clampedAmplitude, durationMs);
	}

	bool WebXR::IsSupported() const { return impl->supported; }
	bool WebXR::IsRequested() const { return impl->requested; }
	uint32_t WebXR::GetFramebufferWidth() const { return impl->width; }
	uint32_t WebXR::GetFramebufferHeight() const { return impl->height; }
	const glm::ivec4& WebXR::GetViewport(size_t eye) const {
		return impl->viewports[eye < 2 ? eye : 0];
	}

	void WebXR::SetSupported(bool supported) {
		impl->supported = supported;
	}

	void WebXR::RequestSession() {
		if (impl->requested) return;
		impl->requested = true;
		FE_WebXR_Js_RequestSession();
	}

	void WebXR::SetSessionActive(bool active, uint32_t width, uint32_t height) {
		impl->sessionActive = active;
		if (width && height) {
			impl->width = width;
			impl->height = height;
		}
		if (!active) {
			impl->requested = false;
			impl->views.clear();
		}
	}

	void WebXR::SetFrameData(const float* data, int count) {
		if (!data || count < 80) return;

		const int viewCount = static_cast<int>(data[0]) == 1 ? 1 : 2;
		const bool hasProjectionMatrices = count >= 104;
		const int trailingDataOffset = hasProjectionMatrices ? 24 : count >= 83 ? 3 : 0;
		impl->width = static_cast<uint32_t>(data[1]);
		impl->height = static_cast<uint32_t>(data[2]);
		impl->views.clear();
		impl->views.reserve(viewCount);

		View head;
		head.position = ReadVec3(data, count, 3);
		head.orientation = ReadQuat(data, count, 6);
		(void)head;

		View leftView;
		leftView.position = ReadVec3(data, count, 10);
		leftView.orientation = ReadQuat(data, count, 13);
		if (hasProjectionMatrices) {
			leftView.projectionMatrix = ReadMat4(data, count, 17);
			leftView.hasProjectionMatrix = true;
		} else {
			const glm::vec4 rawLeftFov = ReadFov(data, count, 17);
			leftView.fov = MakeSafeFov(rawLeftFov);
			if (!IsValidFov(rawLeftFov) && !impl->invalidFovWarningIssued) {
				impl->invalidFovWarningIssued = true;
				fe::LogWarning("WebXR returned a non-finite, inverted, or near-180-degree eye FOV; using a safe fallback angle");
			}
		}
		impl->views.push_back(leftView);
		if (viewCount > 1) {
			View rightView;
			if (hasProjectionMatrices) {
				rightView.position = ReadVec3(data, count, 33);
				rightView.orientation = ReadQuat(data, count, 36);
				rightView.projectionMatrix = ReadMat4(data, count, 40);
				rightView.hasProjectionMatrix = true;
			} else {
				rightView.position = ReadVec3(data, count, 24);
				rightView.orientation = ReadQuat(data, count, 27);
				const glm::vec4 rawRightFov = trailingDataOffset ? ReadFov(data, count, 31) : leftView.fov;
				if (!IsValidFov(rawRightFov) && !impl->invalidFovWarningIssued) {
					impl->invalidFovWarningIssued = true;
					fe::LogWarning("WebXR returned a non-finite, inverted, or near-180-degree right-eye FOV; using a safe fallback angle");
				}
				rightView.fov = trailingDataOffset ? MakeSafeFov(rawRightFov) : leftView.fov;
			}
			impl->views.push_back(rightView);
		}

		InputState& input = impl->input;
		input.headPosition = head.position;
		input.headOrientation = head.orientation;
		input.leftGripPosition = ReadVec3(data, count, 32 + trailingDataOffset);
		input.leftGripOrientation = ReadQuat(data, count, 35 + trailingDataOffset);
		input.leftGripPoseActive = ReadFloat(data, count, 39 + trailingDataOffset) > 0.5f;
		input.leftAimPosition = ReadVec3(data, count, 40 + trailingDataOffset);
		input.leftAimOrientation = ReadQuat(data, count, 43 + trailingDataOffset);
		input.leftAimPoseActive = ReadFloat(data, count, 47 + trailingDataOffset) > 0.5f;
		input.rightGripPosition = ReadVec3(data, count, 48 + trailingDataOffset);
		input.rightGripOrientation = ReadQuat(data, count, 51 + trailingDataOffset);
		input.rightGripPoseActive = ReadFloat(data, count, 55 + trailingDataOffset) > 0.5f;
		input.rightAimPosition = ReadVec3(data, count, 56 + trailingDataOffset);
		input.rightAimOrientation = ReadQuat(data, count, 59 + trailingDataOffset);
		input.rightAimPoseActive = ReadFloat(data, count, 63 + trailingDataOffset) > 0.5f;
		input.moveInput = glm::vec2(ReadFloat(data, count, 64 + trailingDataOffset),
			ReadFloat(data, count, 65 + trailingDataOffset));
		input.lookInput = glm::vec2(ReadFloat(data, count, 66 + trailingDataOffset),
			ReadFloat(data, count, 67 + trailingDataOffset));

		impl->heldMask = ReadFloat(data, count, 68 + trailingDataOffset);
		const int pressedMask = static_cast<int>(ReadFloat(data, count, 69 + trailingDataOffset));
		for (size_t i = 0; i < impl->buttonPressed.size(); ++i)
			impl->buttonPressed[i] = ((pressedMask >> i) & 1) != 0;

		impl->gripHeld[0] = Bit(ReadFloat(data, count, 70 + trailingDataOffset), 0) != 0;
		impl->gripHeld[1] = Bit(ReadFloat(data, count, 70 + trailingDataOffset), 1) != 0;
		const int gripPressedMask = static_cast<int>(ReadFloat(data, count, 71 + trailingDataOffset));
		impl->gripPressed[0] = Bit(gripPressedMask, 0) != 0;
		impl->gripPressed[1] = Bit(gripPressedMask, 1) != 0;
		// Optional analog grip values (0..1). Older JS payloads omit these.
		if (count > 81 + trailingDataOffset) {
			input.leftGripValue = std::clamp(ReadFloat(data, count, 80 + trailingDataOffset), 0.0f, 1.0f);
			input.rightGripValue = std::clamp(ReadFloat(data, count, 81 + trailingDataOffset), 0.0f, 1.0f);
		} else {
			input.leftGripValue = impl->gripHeld[0] ? 1.0f : 0.0f;
			input.rightGripValue = impl->gripHeld[1] ? 1.0f : 0.0f;
		}

		impl->viewports[0] = glm::ivec4(
			static_cast<int>(ReadFloat(data, count, 72 + trailingDataOffset)),
			static_cast<int>(ReadFloat(data, count, 73 + trailingDataOffset)),
			static_cast<int>(ReadFloat(data, count, 74 + trailingDataOffset)),
			static_cast<int>(ReadFloat(data, count, 75 + trailingDataOffset)));
		impl->viewports[1] = glm::ivec4(
			static_cast<int>(ReadFloat(data, count, 76 + trailingDataOffset)),
			static_cast<int>(ReadFloat(data, count, 77 + trailingDataOffset)),
			static_cast<int>(ReadFloat(data, count, 78 + trailingDataOffset)),
			static_cast<int>(ReadFloat(data, count, 79 + trailingDataOffset)));

		const bool validLeftViewport = IsValidViewport(impl->viewports[0], impl->width, impl->height);
		const bool validRightViewport = viewCount == 1 ||
			IsValidViewport(impl->viewports[1], impl->width, impl->height);
		if (!validLeftViewport || !validRightViewport) {
			if (!impl->invalidViewportWarningIssued) {
				impl->invalidViewportWarningIssued = true;
				fe::LogWarning("WebXR returned an out-of-range eye viewport; skipping that eye");
			}
			if (!validLeftViewport) impl->viewports[0] = glm::ivec4(0);
			if (viewCount > 1 && !validRightViewport) impl->viewports[1] = glm::ivec4(0);
		}
	}

}
#endif

