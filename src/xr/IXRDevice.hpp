#pragma once

#include <cstdint>

namespace fe::xr {

	struct GraphicsBinding {
		enum class WindowSystem {
			Default,
			Wayland,
			X11
		};

		bool useVulkan = false;
		WindowSystem windowSystem = WindowSystem::Default;
		void* instance = nullptr;
		void* physicalDevice = nullptr;
		void* device = nullptr;
		uint32_t queueFamilyIndex = 0;
		void* display = nullptr;
		void* config = nullptr;
		void* context = nullptr;
		uintptr_t drawable = 0;
		uintptr_t framebufferConfig = 0;
		uintptr_t visualId = 0;
	};

	class IXRDevice {
public:
		virtual bool init(const GraphicsBinding& binding) = 0;
		virtual ~IXRDevice() = default;
	};
}