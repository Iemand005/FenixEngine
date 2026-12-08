#include "XRGame.hpp"
#include "xr/OpenXR.hpp"

#ifdef FE_HAS_VULKAN
#include "Graphics/VulkanDevice.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <SDL3/SDL.h>

#ifdef FE_INCLUDE_WEBXR
#include <emscripten/emscripten.h>
#endif

#ifndef FE_EXCLUDE_OPENXR
#if defined(__linux__) || defined(__unix__)
    #include <X11/Xlib.h>
    #include <GL/glx.h>
#endif
#endif

#ifndef FE_EXCLUDE_IMGUI
#include <imgui.h>
#endif

using namespace fe;

#ifdef FE_INCLUDE_WEBXR
namespace {
	XRGame* g_webXRRGame = nullptr;

// WebXR (and the engine's quaternion camera path) use -Z as forward, but some
// setups/scenes are authored around +X as the resting forward direction. Apply
// the -90 deg correction around world Y so the XR view matches the engine's
// world convention.
//
// IMPORTANT: this must be PRE-multiplied (world-space), not post-multiplied.
// A local post-multiply (xr * Ry(-90)) only works while the head is level; as
// soon as the head pitches, it leaves the forward vector horizontal while the
// up vector rolls sideways, so the user perceives the whole world tilted/rolled
// (e.g. Meta's WebXR simulator, which starts with a pitched view). Pre-
// multiplying rotates the XR pose in world space, so yaw, pitch and roll are
// all preserved correctly and the horizon stays level.
// Flip the sign here if your WebXR runtime reports a different forward axis.
glm::quat WebXrOrientationToEngine(const glm::quat& xrOrientation) {
	return glm::angleAxis(glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f)) * xrOrientation;
}
}

extern "C" {
	void FE_WebXR_Js_CheckSupport();
	void FE_WebXR_Js_RequestSession();
	void FE_WebXR_Js_ExitSession();
	void FE_WebXR_Js_SetHaptic(int hand, float amplitude, int durationMs);

	EMSCRIPTEN_KEEPALIVE void FE_WebXR_OnSupportResult(int supported) {
		if (g_webXRRGame) g_webXRRGame->HandleWebXRSupportResult(supported != 0);
	}

	EMSCRIPTEN_KEEPALIVE void FE_WebXR_OnSessionStart(int width, int height) {
		if (g_webXRRGame) g_webXRRGame->HandleWebXRSessionStarted(
			static_cast<uint32_t>(width), static_cast<uint32_t>(height));
	}

	EMSCRIPTEN_KEEPALIVE void FE_WebXR_OnFrame(float* data, int count) {
		if (g_webXRRGame) g_webXRRGame->HandleWebXRFrame(data, count);
	}

	EMSCRIPTEN_KEEPALIVE void FE_WebXR_OnSessionEnd() {
		if (g_webXRRGame) g_webXRRGame->HandleWebXRSessionEnded();
	}

	EMSCRIPTEN_KEEPALIVE void FE_WebXR_RequestSession() {
		if (g_webXRRGame) {
			g_webXRRGame->GetOpenXR().RequestSession();
		} else {
			// Fallback: trigger the browser XR prompt directly if the engine
			// instance is not registered yet. Session callbacks still require the
			// XRGame instance, but this avoids a silent no-op on button press.
			FE_WebXR_Js_RequestSession();
		}
	}

	EMSCRIPTEN_KEEPALIVE void FE_ToggleImGui() {
		if (g_webXRRGame) g_webXRRGame->ToggleDebugUI();
	}

	EMSCRIPTEN_KEEPALIVE int FE_IsImGuiVisible() {
		return g_webXRRGame && g_webXRRGame->IsDebugUIVisible() ? 1 : 0;
	}

	EMSCRIPTEN_KEEPALIVE int FE_WebXR_IsSupported() {
		return g_webXRRGame && g_webXRRGame->GetOpenXR().IsSupported() ? 1 : 0;
	}

	EMSCRIPTEN_KEEPALIVE void FE_WebXR_PauseLoop() {
		emscripten_pause_main_loop();
	}

	EMSCRIPTEN_KEEPALIVE void FE_WebXR_ResumeLoop() {
		emscripten_resume_main_loop();
	}
}
#endif

#ifndef FE_EXCLUDE_OPENXR
namespace {
// Builds an off-axis projection matrix already expressed in Vulkan clip space
// (y down, z in [0, 1]). OpenXR's fov angles use the OpenGL convention
// (angleLeft/angleDown negative), so start from a GL frustum and then apply the
// exact GL -> Vulkan clip conversion once, here, instead of patching matrices
// with global flags in the device.
glm::mat4 MakeVulkanProjectionFromFov(const glm::vec4& fov, float nearZ, float farZ) {
	const float tanLeft = std::tan(fov.x);
	const float tanRight = std::tan(fov.y);
	const float tanDown = std::tan(fov.z);
	const float tanUp = std::tan(fov.w);

	glm::mat4 gl = glm::frustum(tanLeft * nearZ, tanRight * nearZ,
		tanDown * nearZ, tanUp * nearZ, nearZ, farZ);

	glm::mat4 vk = gl;
	// Mirror Y (including the off-axis skew term).
	for (int c = 0; c < 4; ++c)
		vk[c][1] = -vk[c][1];
	// Remap depth z from [-1, 1] to [0, 1]: row2' = 0.5 * (row2 + row3).
	for (int c = 0; c < 4; ++c)
		vk[c][2] = 0.5f * (vk[c][2] + vk[c][3]);
	return vk;
}
}
#endif

struct fe::XRGame::Impl {
	bool useVulkan = false;
	bool drawVR = false;
	bool drawOpenVR = false;
	bool redrawVRRunning = false;
	XRDevice input;
	OpenXR::SwapchainInfo swapchainInfo;
#ifdef FE_INCLUDE_WEBXR
	bool restoreDrawWindow = true;
#endif
	std::vector<std::vector<uint64_t>> framebuffers;
	std::vector<GLuint> depthTextures;

	void initSwapchain(IRenderDevice* renderDevice) {
#ifdef FE_INCLUDE_WEBXR
		if (renderDevice)
			input.CreateSwapchain(renderDevice->GetSwapchainFormat(), swapchainInfo);
#elif !defined(FE_EXCLUDE_OPENXR)
		if (!input.CreateSwapchain(renderDevice->GetSwapchainFormat(), swapchainInfo)) {
			fe::LogWarning("Failed to create OpenXR swapchain");
			return;
		}

		framebuffers.resize(swapchainInfo.viewCount);
		for (uint32_t eye = 0; eye < swapchainInfo.viewCount; ++eye) {
			framebuffers[eye].resize(swapchainInfo.images.size());
			for (size_t imageIndex = 0; imageIndex < swapchainInfo.images.size(); ++imageIndex) {
				framebuffers[eye][imageIndex] = renderDevice->CreateFramebuffer(
					swapchainInfo.images[imageIndex], swapchainInfo.width,
					swapchainInfo.height, eye, 0, swapchainInfo.format);
			}
		}

		if (!useVulkan) {
			depthTextures.resize(swapchainInfo.images.size());
			glGenTextures(static_cast<GLsizei>(depthTextures.size()), depthTextures.data());
			for (GLuint texture : depthTextures) {
				glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
				glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F,
					swapchainInfo.width, swapchainInfo.height,
					swapchainInfo.viewCount, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
				glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
		}
#else
		(void)renderDevice;
#endif
	}
}; // Impl

XRGame::XRGame(bool launchVR) : XRGame(0, 0, launchVR, true) {}

XRGame::XRGame(int width, int height, bool launchVR, bool drawWindow, bool showWindow) : Game(width, height, false, showWindow), impl(std::make_unique<Impl>()) {
#ifdef FE_INCLUDE_WEBXR
	g_webXRRGame = this;
#endif
	this->drawWindow = drawWindow;
	if (launchVR) LaunchVR();
}

XRGame::XRGame(GLADloadproc loadProc) : Game(loadProc), impl(std::make_unique<Impl>()) {
#ifdef FE_INCLUDE_WEBXR
	g_webXRRGame = this;
#endif
}

XRGame::XRGame(XRGameOptions options) : Game((RendererOptions)options), impl(std::make_unique<Impl>()) {
#ifdef FE_INCLUDE_WEBXR
	g_webXRRGame = this;
#endif
	this->drawWindow = options.drawWindow;
	if (options.launchVR) LaunchVR();
}

XRGame::~XRGame() {
#ifdef FE_INCLUDE_WEBXR
	if (g_webXRRGame == this) g_webXRRGame = nullptr;
#endif
	Destroy();
};

#ifdef FE_INCLUDE_WEBXR
void XRGame::HandleWebXRSupportResult(bool supported) {
	impl->input.SetSupported(supported);
}

void XRGame::HandleWebXRSessionStarted(uint32_t width, uint32_t height) {
	impl->input.SetSessionActive(true, width, height);
	impl->restoreDrawWindow = drawWindow;
	drawWindow = false;
	impl->initSwapchain(renderDevice.get());
	impl->drawVR = true;
	if (!windows.empty()) windows.front()->StopMouseCapture();
}

void XRGame::HandleWebXRFrame(float* data, int count) {
	impl->input.SetFrameData(data, count);
	impl->input.PollEvents();
	static bool firstFrameLogged = false;
	if (!firstFrameLogged) {
		firstFrameLogged = true;
		fe::Log("[FenixWebXR] engine received frame: data=%p count=%d sessionRunning=%d",
			static_cast<void*>(data), count, impl->input.IsSessionRunning() ? 1 : 0);
		if (data && count >= 80) {
			if (count >= 104) {
				fe::Log("[FenixWebXR] frame packet: views=%.0f projectionScales=(%.3f,%.3f)/(%.3f,%.3f) viewports=(%.0f,%.0f,%.0f,%.0f)/(%.0f,%.0f,%.0f,%.0f)",
					data[0], data[17], data[22], data[40], data[45],
					data[96], data[97], data[98], data[99],
					data[100], data[101], data[102], data[103]);
			} else {
				const int tail = count >= 83 ? 3 : 0;
				const int viewport = 72 + tail;
				fe::Log("[FenixWebXR] legacy frame packet: views=%.0f fov=(%.3f,%.3f,%.3f,%.3f) viewports=(%.0f,%.0f,%.0f,%.0f)/(%.0f,%.0f,%.0f,%.0f)",
					data[0], data[17], data[18], data[19], data[20],
					data[viewport], data[viewport + 1], data[viewport + 2], data[viewport + 3],
					data[viewport + 4], data[viewport + 5], data[viewport + 6], data[viewport + 7]);
			}
		}
	}
	if (impl->input.IsSessionRunning()) RedrawVR();
}

void XRGame::HandleWebXRSessionEnded() {
	impl->input.SetSessionActive(false);
	impl->drawVR = false;
	drawWindow = impl->restoreDrawWindow;
	impl->swapchainInfo = OpenXR::SwapchainInfo{};
}
#endif

XRDevice& XRGame::GetOpenXR() {
	return impl->input;
}

const XRDevice& XRGame::GetOpenXR() const {
	return impl->input;
}

void XRGame::initOpenXR() {
#ifdef FE_INCLUDE_WEBXR
	impl->input.Initialize({});
	return;
#endif
#ifndef FE_EXCLUDE_OPENXR
	OpenXR::GraphicsBinding binding;
	impl->useVulkan = false;

#ifdef XR_USE_GRAPHICS_API_VULKAN
	if (useVulkan && renderDevice && renderDevice->IsVulkan()) {
		auto* vk = static_cast<VulkanDevice*>(renderDevice.get());
		binding.useVulkan = true;
		binding.instance = vk->GetInstance();
		binding.physicalDevice = vk->GetPhysicalDevice();
		binding.device = vk->GetDevice();
		binding.queueFamilyIndex = vk->GetGraphicsQueueFamily();
		impl->useVulkan = true;
	}
#endif

	if (!binding.useVulkan) {
		auto window = getWindow<fe::SDLWindow>();
#ifdef _WIN32
		binding.display = window->GetDrawingContext();
		binding.context = window->GetOpenGLRenderingContext();
#elif defined(__ANDROID__)
		EGLDisplay display = static_cast<EGLDisplay>(window->GetEGLDisplay());
		if (!display)
			display = eglGetCurrentDisplay();
		EGLContext context = static_cast<EGLContext>(window->GetEGLContext());
		if (!context)
			context = eglGetCurrentContext();
		EGLConfig config = static_cast<EGLConfig>(window->GetEGLConfig());
		if (!config && display && context) {
			EGLint configId = 0;
			if (eglQueryContext(display, context, EGL_CONFIG_ID, &configId)) {
				EGLint attributes[] = {EGL_CONFIG_ID, configId, EGL_NONE};
				int configCount = 0;
				eglChooseConfig(display, attributes, &config, 1, &configCount);
			}
		}
		binding.display = display;
		binding.config = config;
		binding.context = context;
#else
		const char* videoDriver = SDL_GetCurrentVideoDriver();
		if (videoDriver && SDL_strcmp(videoDriver, "wayland") == 0) {
			binding.windowSystem = OpenXR::GraphicsBinding::WindowSystem::Wayland;
			binding.display = window->GetWaylandDisplay();
		} else if (videoDriver && SDL_strcmp(videoDriver, "x11") == 0) {
			binding.windowSystem = OpenXR::GraphicsBinding::WindowSystem::X11;
			Display* display = glXGetCurrentDisplay();
			if (!display)
				display = static_cast<Display*>(window->GetX11Display());
			GLXContext context = glXGetCurrentContext();
			GLXDrawable drawable = glXGetCurrentDrawable();
			if (display && context && drawable) {
				binding.windowSystem = OpenXR::GraphicsBinding::WindowSystem::X11;
				binding.display = display;
				binding.context = context;
				binding.drawable = static_cast<uintptr_t>(drawable);
				fe::LogWarning("SDL reported unsupported video driver '%s'; using X11 GLX fallback", videoDriver ? videoDriver : "(null)");
			} else {
				fe::LogWarning("Unsupported SDL video driver for OpenXR: %s", videoDriver ? videoDriver : "(null)");
				return;
			}
		} else {
			fe::LogWarning("Unsupported SDL video driver for OpenXR");
			return;
		}
#endif
	}

	fe::Log("OpenXR graphics binding: Vulkan=%d, windowSystem=%d, display=%p, context=%p, drawable=%llu",
		binding.useVulkan ? 1 : 0, static_cast<int>(binding.windowSystem), binding.display,
		binding.context, static_cast<unsigned long long>(binding.drawable));

	if (!impl->input.Initialize(binding))
		fe::LogWarning("OpenXR initialization failed");
#endif
}

void XRGame::PollActionsAndUpdateMovement() {
	#if !defined(FE_EXCLUDE_OPENXR) || defined(FE_INCLUDE_WEBXR)

	const XRDevice::InputState& rawInput = impl->input.GetInputState();

	const float lookDeadzone = 0.1f;
	const float turnSpeed = 1.2f;
	if (fabsf(rawInput.lookInput.x) > lookDeadzone) {
		double dt = std::max(fpsCounter.deltaTime, 0.0001);
		playerYaw -= rawInput.lookInput.x * turnSpeed * static_cast<float>(dt);
	}

	glm::vec3 playerPosition = player ? player->state.position : glm::vec3(0.0f);
	glm::quat yawQ = glm::angleAxis(playerYaw, glm::vec3(0.0f, 1.0f, 0.0f));
	const XRDevice::InputState input = impl->input.GetWorldInputState(playerPosition + positionOffset, yawQ);

#ifdef FE_INCLUDE_WEBXR
		glm::quat viewOrientation = WebXrOrientationToEngine(input.headOrientation);
#else
		glm::quat viewOrientation = input.headOrientation;
#endif

	const float moveDeadzone = 0.1f;
	if (fabsf(input.moveInput.x) > moveDeadzone || fabsf(input.moveInput.y) > moveDeadzone) {
		// Camera front is -Z in the engine quaternion convention, so movement must
		// use -Z too, otherwise forward/backward is flipped relative to the view.
		glm::vec3 forward = viewOrientation * glm::vec3(0.0f, 0.0f, -1.0f);
		glm::vec3 right = viewOrientation * glm::vec3(1.0f, 0.0f, 0.0f);
		
		forward.y = 0.0f;
		right.y = 0.0f;
		forward = glm::normalize(forward);
		right = glm::normalize(right);

		if (player) {
			player->pendingMovement += forward * -input.moveInput.y;
			player->pendingMovement += right * input.moveInput.x;
		}
	}
	#endif
}

bool XRGame::IsInstanceValid() {
	return impl->input.IsInstanceValid();
}

#ifdef FE_INCLUDE_OPENVR
void XRGame::StartOpenVR() {
	openVR = std::make_unique<fe::OpenVR>();
	openVR->InitHMD(renderDevice.get());
	if (openVR->mode == OpenVR::Mode::Scene) {
		impl->drawOpenVR = true;
		impl->drawVR = false;
		window->StopMouseCapture();
	}
}
#endif

void XRGame::DisableVR() {
	impl->input.RequestExitSession();
}

void XRGame::ToggleXR() {
#ifdef FE_INCLUDE_WEBXR
	if (impl->input.IsSessionRunning()) DestroyXR();
	else EnableXR();
	return;
#endif
	if (IsInstanceValid()) {
		DestroyXR();
	} else {
		EnableXR();
	}
}

bool XRGame::IsPassthroughSupported() const {
	return impl->input.IsPassthroughSupported();
}

bool XRGame::IsPassthroughEnabled() const {
	return impl->input.IsPassthroughEnabled();
}

void XRGame::SetPassthroughEnabled(bool enabled) {
	if (enabled == impl->input.IsPassthroughEnabled()) return;

	impl->input.SetPassthroughEnabled(enabled);
	SetClearColor(clearColorR_, clearColorG_, clearColorB_,
		impl->input.IsPassthroughEnabled() ? 0.0f : 1.0f);
}

void XRGame::TogglePassthrough() {
	SetPassthroughEnabled(!IsPassthroughEnabled());
}

void XRGame::drawUI() {
#ifndef FE_EXCLUDE_IMGUI
	#ifdef FE_INCLUDE_OPENVR
	if (openVR && openVR->mode == OpenVR::Mode::Scene) {
		ImGui::Begin("XR");
		ImGui::Text("OpenVR HMD active");
		ImGui::End();
		return;
	}

	#if !defined(FE_EXCLUDE_OPENXR) || defined(FE_INCLUDE_WEBXR)
	if (impl->drawVR) return;
	#endif

	ImGui::Begin("XR");
	if (ImGui::Button("Start OpenVR HMD")) {
		StartOpenVR();
	}
	ImGui::End();
	#endif
#endif
}

void XRGame::DestroyXR() {
	impl->drawVR = false;

	for (auto& eyeFBs : impl->framebuffers) {
		for (auto fb : eyeFBs) {
			if (renderDevice)
				renderDevice->DestroyFramebuffer(fb);
		}
	}
	impl->framebuffers.clear();

	if (!impl->useVulkan && !impl->depthTextures.empty()) {
		glDeleteTextures(static_cast<GLsizei>(impl->depthTextures.size()), impl->depthTextures.data());
		impl->depthTextures.clear();
	}

	impl->input.Shutdown();
	impl->swapchainInfo = OpenXR::SwapchainInfo{};

	#ifdef FE_INCLUDE_OPENVR
	if (openVR && openVR->mode == OpenVR::Mode::Scene) {
		openVR->ShutdownHMD();
	}
	openVR.reset();
	impl->drawOpenVR = false;
	#endif
}

void XRGame::LaunchVR() {
	#ifdef FE_INCLUDE_WEBXR
	impl->input.RequestSession();
	return;
	#endif
	#ifndef FE_EXCLUDE_OPENXR
	initOpenXR();
	if (!IsInstanceValid()) {
		fe::LogWarning("OpenXR instance invalid or no runtime found - staying in standard mode");
		return;
	}
	impl->initSwapchain(renderDevice.get());
	if (impl->swapchainInfo.images.empty()) {
		DestroyXR();
		return;
	}
	impl->drawVR = true;
	getWindow()->StopMouseCapture();
	#endif
}

void XRGame::RedrawWindow(uint64_t fbo) {
	bindFrameBuffer((int)fbo);
	CheckErrors();
	Renderer::redraw();
}

void XRGame::EnableXR() {
	#ifdef FE_INCLUDE_WEBXR
	impl->input.RequestSession();
	impl->drawVR = true;
	return;
	#endif
	#ifndef FE_EXCLUDE_OPENXR
	if (!IsInstanceValid()) LaunchVR();
	if (IsInstanceValid()) impl->drawVR = true;
	#endif
}

void XRGame::Redraw(uint64_t fbo) {
	if (xrToggleRequested) {
		xrToggleRequested = false;
		ToggleXR();
	}
	{
		impl->input.PollEvents();

		#ifdef FE_INCLUDE_OPENVR
		if (impl->drawOpenVR && openVR && openVR->mode == OpenVR::Mode::Scene) {
			openVR->RenderHMDFrame([this]() {
				for (auto& object : scene->GetObjects()) {
					RenderObject(*object);
				}
			});
		}
		#endif

		#if !defined(FE_EXCLUDE_OPENXR) || defined(FE_INCLUDE_WEBXR)
		if (impl->drawVR && !impl->redrawVRRunning)
			RedrawVR();
		#endif
		if (drawWindow) RedrawWindow(fbo);
		CheckErrors();
	}
}

void XRGame::RedrawVR() {
#if !defined(FE_EXCLUDE_OPENXR) || defined(FE_INCLUDE_WEBXR)
	if (!impl->input.IsSessionRunning())
		return;
	if (impl->redrawVRRunning)
		return; // re-entrancy guard: Step() below calls Redraw()
	impl->redrawVRRunning = true;

	std::vector<XRDevice::View> views;
	if (!impl->input.BeginFrame(swapchainImageIndex, views)) {
		impl->redrawVRRunning = false;
		return;
	}
	PollActionsAndUpdateMovement();

	// The emscripten main loop is paused while a WebXR session is active, so the
	// normal per-frame game step does not run. Run the engine-level update here
	// each XR frame so XR thumbstick movement is applied to the player position
	// and scene objects are refreshed automatically for every game, then render
	// the XR eyes below.
	this->fpsCounter.update();
	this->Update();

	const glm::quat yaw = glm::angleAxis(playerYaw, glm::vec3(0.0f, 1.0f, 0.0f));
	const glm::vec3 playerPosition = player ? player->state.position : glm::vec3(0.0f);
	const glm::vec3 worldOrigin = playerPosition + positionOffset;

	// Keep the camera's public state in sync with the XR head pose.
	// updateView() sets the view matrix but does not touch the front/up/position
	// members, which game code (e.g. movement) reads directly.
	// Use the head (left eye) pose as the camera basis; both eyes share the same
	// orientation, so views[0] is sufficient.
	if (!views.empty()) {
		const glm::vec3 headPos = worldOrigin + yaw * views[0].position;
		// The WebXR head pose is already an absolute world orientation. Do NOT
		// premultiply playerYaw (body yaw from thumbstick look) into it -- that
		// would lock the camera at a constant body-yaw offset instead of following
		// the HMD. playerYaw still drives movement direction via GetWorldInputState.
#ifdef FE_INCLUDE_WEBXR
		const glm::quat headRot = WebXrOrientationToEngine(views[0].orientation);
#else
		const glm::quat headRot = views[0].orientation;
#endif
		camera->setPosition(headPos);
		camera->front = headRot * glm::vec3(0.0f, 0.0f, -1.0f);
		camera->up = headRot * glm::vec3(0.0f, 1.0f, 0.0f);
	}

	this->UpdateXR(scene->GetDeltaTime());

	if (shader) {
		shader->Use();
		UploadLights(shader.get(), scene.get());
	}

	for (uint32_t eye = 0; eye < views.size(); ++eye) {
		const auto& view = views[eye];
#ifdef FE_INCLUDE_WEBXR
		const glm::ivec4 viewport = impl->input.GetViewport(eye);
		if (viewport.z <= 0 || viewport.w <= 0)
			continue;
#endif
		const glm::vec3 worldEyePosition = worldOrigin + yaw * view.position;
#ifdef FE_INCLUDE_WEBXR
		const glm::quat worldEyeOrientation = WebXrOrientationToEngine(view.orientation);
#else
		const glm::quat worldEyeOrientation = view.orientation;
#endif
		camera->updateView(worldEyePosition, worldEyeOrientation);
		if (view.hasProjectionMatrix)
			camera->setProjectionMatrix(view.projectionMatrix);
		else
			camera->updateProjection(view.fov);

		renderDevice->BeginVRFrame();
#ifdef FE_HAS_VULKAN
		if (impl->useVulkan) {
			const glm::mat4 vkProjection = MakeVulkanProjectionFromFov(
				view.fov, camera->nearDist, camera->farDist);
			renderDevice->SetVRViewProjection(camera->GetViewMatrix(),
				camera->GetProjectionMatrix(), vkProjection);
		} else
#endif
		{
			renderDevice->SetMat4("view", camera->GetViewMatrix());
			renderDevice->SetMat4("projection", camera->GetProjectionMatrix());
		}

#ifdef FE_INCLUDE_WEBXR
		renderDevice->BeginWebXRFrame(static_cast<uint32_t>(viewport.x),
			static_cast<uint32_t>(viewport.y), static_cast<uint32_t>(viewport.z),
			static_cast<uint32_t>(viewport.w));
#else
		if (!impl->useVulkan) {
			const GLuint framebuffer = static_cast<GLuint>(impl->framebuffers[eye][swapchainImageIndex]);
			glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
			glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
				impl->depthTextures[swapchainImageIndex], 0, static_cast<GLint>(eye));
		}
		renderDevice->BeginEyeFrame(impl->framebuffers[eye][swapchainImageIndex],
			impl->swapchainInfo.width, impl->swapchainInfo.height);
#endif

		for (auto& object : scene->GetObjects())
			RenderObject(*object);
		OnDraw();

#ifdef FE_INCLUDE_WEBXR
		renderDevice->EndWebXRFrame();
#else
		renderDevice->EndEyeFrame();
#endif
		renderDevice->EndVRFrame();
	}

#ifndef FE_INCLUDE_WEBXR
	if (impl->useVulkan)
		renderDevice->WaitForVRFrame();
#endif
	impl->input.EndFrame();
	impl->redrawVRRunning = false;
#endif
}
