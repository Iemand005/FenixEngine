#include "ImageLoader.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <iostream>

#include "WawaDir.hpp"

namespace fe {

    ImageData ImageLoader::Load(const std::string& filePath, int desiredChannels) {
		stbi_set_flip_vertically_on_load(true);
        ImageData data;
        
        unsigned char* rawPixels = stbi_load(filePath.c_str(), &data.width, &data.height, &data.channels, desiredChannels);
        
        if (!rawPixels) {
            std::cerr << "[Fenix Error] Failed to load image: " << filePath << " -> " << stbi_failure_reason() << "\n";

// #include "WawaDir.hpp"
			std::string exeDir = GetExecutableDirectory();
			std::string path2 = exeDir + "/" + filePath; // TODO WINDOWS BLEH BACKLSAHS DOES IT ACCPET FWND SLSH I THINK TI DOES
			rawPixels = stbi_load(path2.c_str(), &data.width, &data.height, &data.channels, desiredChannels);
			if (!rawPixels)
				return data;
			
			std::cout << "Loaded from exe dir: " << path2 << std::endl;
        }

        if (desiredChannels != 0)
            data.channels = desiredChannels;

        size_t totalSize = data.width * data.height * data.channels;
        data.pixels.assign(rawPixels, rawPixels + totalSize);

        stbi_image_free(rawPixels);

        return data;
    }
    
    ImageData ImageLoader::LoadFromMemory(const unsigned char* bytes, size_t size) {
        stbi_set_flip_vertically_on_load(false); // glTF UVs expect no flip
        ImageData data;
        int w, h, n;
        unsigned char* pixels = stbi_load_from_memory(bytes, static_cast<int>(size), &w, &h, &n, 4);
        if (!pixels) return data;

        data.width = w;
        data.height = h;
        data.channels = 4;
        data.pixels.assign(pixels, pixels + w * h * 4);
        stbi_image_free(pixels);
        return data;
    }

}
