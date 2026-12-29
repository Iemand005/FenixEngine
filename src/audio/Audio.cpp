
#include "Audio.hpp"

using namespace fe;

struct Audio::Impl {
	engine
}

Audio::Audio() {
	ma_engine_init(NULL, &impl-.engine);
}