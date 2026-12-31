#pragma once
#include "Game.hpp"
#include "window/IWindow.hpp"

#include <memory>

#ifdef FE_INCLUDE_OPENVR
#include "xr/OpenVR.hpp"
#else
namespace fe { class OpenVR; }
#endif

#ifdef FE_INCLUDE_WEBXR
#include "xr/WebXR.hpp"
#endif

namespace fe {

#ifdef FE_INCLUDE_WEBXR
	using XRDevice = xr::WebXR;
#else
	namespace xr { class OpenXR; }
	using XRDevice = xr::OpenXR;
#endif

	struct XRGameOptions : RendererOptions {
		bool launchVR = false;
		bool drawWindow = true;

		XRGameOptions() { preferOpenXRDevice = true; }

		XRGameOptions(int width, int height) : fe::RendererOptions(width, height) { preferOpenXRDevice = true; }

		XRGameOptions(bool useVulkan, int width, int height) : fe::RendererOptions(width, height, useVulkan, false, false) { preferOpenXRDevice = true; }

		XRGameOptions(int width, int height, bool launchVR, bool drawWindow = true) : fe::RendererOptions(width, height), launchVR(launchVR), drawWindow(drawWindow) { preferOpenXRDevice = true; }
	};

	class XRGame : public fe::Game {
	private:
		struct Impl;
		std::unique_ptr<Impl> impl;

	public:

#ifdef FE_INCLUDE_OPENVR
		std::unique_ptr<fe::OpenVR> openVR;
#endif

		float playerHeight = 1.7f;

		bool drawWindow = true;

		// World-space offset added to the player position before applying the
		// reference-space tracking transform. Y is the eye height above the
		// player's feet; X/Z should normally stay zero (they previously were 1,
		// which shifted the head sideways/forward).
		glm::vec3 positionOffset = glm::vec3(0.0f, 1.0f, 0.0f);

		// Yaw "look" turn (radians) accumulated from the look input (e.g. left
		// thumbstick). Applied on top of the HMD orientation each VR frame.
		float playerYaw = 0.0f;

		// Set this to toggle the XR session on/off next frame (used by a
		// hotkey or a gamepad button).
		bool xrToggleRequested = false;

		bool running = true;

		uint32_t swapchainImageIndex = 0;

		XRGame(bool launchVR = true);
		XRGame(int width, int height, bool launchVR = true, bool drawWindow = true, bool showWindow = true);
		XRGame(GLADloadproc loadProc);
		XRGame(XRGameOptions optioins);
		~XRGame();

		// Debug UI visibility, toggled by F3. Shared between engine and game.
		bool showDebugUI = false;

		bool IsInstanceValid();
		XRDevice& GetOpenXR();
		const XRDevice& GetOpenXR() const;

		void initOpenXR();

		void EnableXR();
#ifdef FE_INCLUDE_OPENVR
		void StartOpenVR();
#endif
		void DisableVR();
		void LaunchVR();
		void ToggleXR();
		virtual void ToggleDebugUI() { showDebugUI = !showDebugUI; }
		virtual bool IsDebugUIVisible() const { return showDebugUI; }

		bool IsPassthroughSupported() const;
		bool IsPassthroughEnabled() const;
		void SetPassthroughEnabled(bool enabled);
		void TogglePassthrough();

		void Redraw(uint64_t fbo = 0) ;
		void RedrawVR();
		void RedrawWindow(uint64_t fbo = 0);

		void PollActionsAndUpdateMovement();

		// Runs once per XR frame while a WebXR session is active. The emscripten
		// main loop is paused during XR, so the game's per-frame Step() (which
		// processes desktop input, updates chunks/terrain, hand models, etc.) does
		// not run. XRGame::RedrawVR() already runs the engine-level Update()
		// (scene + physics + XR thumbstick movement) automatically for every game;
		// override this hook in a derived game to also run game-specific per-frame
		// logic such as chunk generation or XR hand/model updates.
		virtual void UpdateXR(float dt) {}

#ifdef FE_INCLUDE_WEBXR
		void HandleWebXRSupportResult(bool supported);
		void HandleWebXRSessionStarted(uint32_t width, uint32_t height);
		void HandleWebXRFrame(float* data, int count);
		void HandleWebXRSessionEnded();
#endif

		void drawUI() override;

		void DestroyXR();
#ifdef FE_INCLUDE_WEBXR
		// Hot-reload helper: detach this runtime from an active WebXR session
		// without ending the browser XRSession. The host keeps XR alive.
		void ShutdownRuntimeForReload();
#endif

		void Destroy() {
			DestroyXR();
			Game::destroy();
		}
	};
}
