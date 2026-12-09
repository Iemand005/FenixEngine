#pragma once

#ifdef __EMSCRIPTEN__
#define FE_EXCLUDE_GLFW
#endif

#ifndef FE_EXCLUDE_GLFW

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_EXPOSE_NATIVE_WGL
#endif

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <memory>
#include <functional>
#include "IWindow.hpp"

namespace fe {

class GLFW3Window : public IWindow {
public:
	GLFW3Window(std::string title, int width, int height, bool hidden = false, bool fullscreen = false, WindowOptions options = {}, bool useVulkan = false);
	~GLFW3Window();

	bool initGlfw(std::string title, bool fullscreen = true, bool tenBit = true);

	void StartMouseCapture() override;
	void StopMouseCapture() override;

	void PollGLFWEvents() { glfwPollEvents(); }

	void SetSwapInterval(int interval) override { glfwSwapInterval(interval); }

	void SwapBuffers() const override;

	void Destroy() override;

	void* GetWindow();

	void GetMousePosition(double *x, double *y) override;

	bool shouldClose() override;
	void PrepareClose() override;

	double GetTime() override;

	void GetFramebufferSize(int *width, int *height);
	WindowSize GetFramebufferSize() const override;

	bool HideMouse();

	void SetFullscreen(bool enabled = false) override;
	void goBorderlessFullscreen() override;

	void SetTitle(const char *newTitle) override;

	void Hide();
  	void Show();

	void AttachToNativeParent(void* parent);

	void MakeCurrentGLContext() const override;
	void UnbindGLContext() const override;

	VulkanExtensions GetVulkanExtensions() override;
	void *CreateVulkanSurface(void *instance) override;
	  
#ifdef _WIN32
	HWND GetNativeWindow();
	HDC GetDrawingContext();
	HGLRC GetOpenGLRenderingContext();
#endif

	void SetAnyKeyCallback(std::function<void()> cb) { onAnyKey = std::move(cb); }
	void SetFramebufferResizeCallback(std::function<void(int width, int height)> cb) { onFramebufferResize = std::move(cb); }

	// Windows-only: renders frames while the window is being dragged/resized
	// (the Win32 modal move/resize loop otherwise freezes the renderer).
	void EnableLiveResizePump();
	bool LiveResizePump();

	std::function<void()> onLiveMoveResize;

private:
	struct Impl;
	std::unique_ptr<Impl> impl;
	std::string title;

	std::function<void()> onAnyKey = NULL;
	std::function<void(int width, int height)> onFramebufferResize = NULL;
};

} // namespace fe
#endif // FE_EXCLUDE_GLFW
