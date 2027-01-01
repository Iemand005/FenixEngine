#include "Audio.hpp"

#include "../Log.hpp"
#include <Android.hpp>
#include <miniaudio.h>

#include <filesystem>
#include <memory>
#include <system_error>
#include <unordered_map>

namespace fe {
namespace {
	std::string ResolveAudioPath(const std::string& path)
	{
		std::error_code error;
		if (std::filesystem::exists(path, error))
			return path;

		// Launchers do not always use the executable directory as their cwd.
		const std::string base = EngineResourceBaseDir();
		if (!base.empty())
		{
			const std::filesystem::path candidate =
				std::filesystem::path(base) / std::filesystem::path(path);
			error.clear();
			if (std::filesystem::exists(candidate, error))
				return candidate.string();
		}
		return path;
	}
}

struct Audio::Impl {
	ma_engine engine{};
	bool engineInitialized = false;
	// Keep each ma_sound at a stable address while it is attached to the
	// miniaudio node graph. Moving the map entries would only move the pointers.
	std::unordered_map<std::string, std::unique_ptr<ma_sound>> sounds;

	~Impl()
	{
		for (auto& entry : sounds)
			ma_sound_uninit(entry.second.get());
		sounds.clear();
		if (engineInitialized)
			ma_engine_uninit(&engine);
	}
};

Audio::Audio() : impl(std::make_unique<Impl>())
{
	impl->engineInitialized = ma_engine_init(nullptr, &impl->engine) == MA_SUCCESS;
}

Audio::~Audio() = default;

bool Audio::loadFile(const std::string& name, const std::string& path)
{
	if (!impl || !impl->engineInitialized || name.empty() || path.empty()
		|| impl->sounds.find(name) != impl->sounds.end())
		return false;

	auto sound = std::make_unique<ma_sound>();
	const std::string resolvedPath = ResolveAudioPath(path);
	const ma_result result = ma_sound_init_from_file(
		&impl->engine, resolvedPath.c_str(),
		MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION,
		nullptr, nullptr, sound.get());
	if (result != MA_SUCCESS)
	{
		fe::LogWarning("Failed to load audio file: %s", path.c_str());
		return false;
	}

	impl->sounds.emplace(name, std::move(sound));
	return true;
}

bool Audio::play(const std::string& name, float pitch, float speed)
{
	if (!impl)
		return false;
	auto it = impl->sounds.find(name);
	if (it == impl->sounds.end())
		return false;

	ma_sound* sound = it->second.get();
	// Restart one-shot clips if another hit occurs before they finish.
	ma_sound_stop(sound);
	if (ma_sound_seek_to_pcm_frame(sound, 0) != MA_SUCCESS)
		return false;
	// miniaudio couples pitch and playback speed through ma_sound_set_pitch().
	ma_sound_set_pitch(sound, pitch * speed);
	return ma_sound_start(sound) == MA_SUCCESS;
}

bool Audio::stop(const std::string& name)
{
	if (!impl)
		return false;
	auto it = impl->sounds.find(name);
	if (it == impl->sounds.end())
		return false;
	return ma_sound_stop(it->second.get()) == MA_SUCCESS;
}

bool Audio::setLooping(const std::string& name, bool looping)
{
	if (!impl)
		return false;
	auto it = impl->sounds.find(name);
	if (it == impl->sounds.end())
		return false;

	ma_sound_set_looping(it->second.get(), looping ? MA_TRUE : MA_FALSE);
	return true;
}

} // namespace fe
