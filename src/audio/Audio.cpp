
#include "Audio.hpp"
#include <memory>
#include <miniaudio.h>

using namespace fe;

struct fe::Audio::Impl {
	ma_engine engine;
}

Audio::Audio() {
	this->impl = std::make_unique<Impl>();
	ma_engine_init(NULL, &impl->engine);
}

bool Audio::loadFile(std::string path) {
	
}