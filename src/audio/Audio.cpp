
#include "Audio.hpp"
#include <memory>

#include 

using namespace fe;

struct fe::Audio::Impl {
	engine
}

Audio::Audio() {
	this->impl = std::make_unique<Impl>();
	ma_engine_init(NULL, &impl->engine);
}