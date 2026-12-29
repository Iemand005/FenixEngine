
#include "Audio.hpp"
#include <memory>
#include <miniaudio.h>

using namespace fe;

struct fe::Audio::Impl {
	ma_engine engine;
};

Audio::Audio() {
	this->impl = std::make_unique<Impl>();
	ma_engine_init(NULL, &impl->engine);
}

ma_sound Audio::loadFile(std::string path) {
	ma_sound sound;
	ma_sound_init_from_file(&impl->engine, path.c_str(), MA_SOUND_FLAG_DECODE, NULL, NULL, &sound);
	return sound;
}

void Audio::play(ma_sound sound) {
	ma_sound_seek_to_pcm_frame(&sound, 0);
	ma_sound_start(&sound);
}