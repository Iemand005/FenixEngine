
#include "Audio.hpp"
#include <memory>

using namespace fe;

struct Audio::Impl {
	engine
}

Audio::Audio() {
	this->impl = std::make_unique<Impl>();
	ma_engine_init(NULL, &impl->engine);
}