
#include <string>

namespace fe {
	class Audio {
public:
		Audio();
		
		bool loadFile(std::string path);
	};
}