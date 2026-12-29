
#include "Audio.hpp"

using namespace fe;

Audio::Audio() {
	ma_engine_init(NULL, &engine);
}