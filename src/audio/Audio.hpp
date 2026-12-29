
#include <string>

namespace fe {
	class Audio {
		struct Impl;
public:
		Audio();
		
		bool loadFile(std::string path);
private:
		Impl impl;
	};
}