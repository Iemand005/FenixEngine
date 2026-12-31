#pragma once

#include <memory>
#include <string>

namespace fe {
	class Audio {
	public:
		Audio();
		~Audio();

		Audio(const Audio&) = delete;
		Audio& operator=(const Audio&) = delete;

		// Load a named clip for play(), stop(), and setLooping().
		bool loadFile(const std::string& name, const std::string& path);
		bool play(const std::string& name, float pitch = 1.0f, float speed = 1.0f);
		bool stop(const std::string& name);
		bool setLooping(const std::string& name, bool looping);

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;
	};
}
