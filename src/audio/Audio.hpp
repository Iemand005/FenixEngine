
#include <memory>
#include <string>

namespace fe {
	class Audio {
public:
		struct Impl;
		Audio();
		
		bool loadFile(std::string path);
		void play(ma_sound sound);
		
private:
		std::unique_ptr<Impl> impl;
	};
}