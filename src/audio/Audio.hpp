
#include <memory>
#include <string>

namespace fe {
	class Audio {
		struct Impl;
public:
		Audio();
		
		bool loadFile(std::string path);
private:
		std::unique_ptr<Impl> impl;
	};
}