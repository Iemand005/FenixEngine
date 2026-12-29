
#include <memory>
#include <string>

namespace fe {
	class Audio {
public:
		struct Impl;
		Audio();
		
		bool loadFile(std::string path);
		
		
private:
		std::unique_ptr<Impl> impl;
	};
}