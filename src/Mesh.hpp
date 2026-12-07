#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "IMesh.hpp"
#include "Vertex.hpp"
#include "physics/PhysicsObject.hpp"

#include "Graphics/IGPUBuffers.hpp"
#include "Graphics/IGPUTexture.hpp"
#include "Graphics/IRenderDevice.hpp"
#include "Graphics/OpenGLGPUBuffers.hpp"

namespace fe {

	template <typename VertexType = Vertex>
	class Mesh : public IMesh {
		unsigned int indexCount;

	public:
		std::vector<VertexType> vertices;
		std::vector<unsigned int> indices;
		glm::mat4 modelMatrix;

		std::unique_ptr<PhysicsObject> physicsObject = nullptr;

		TextureScaling scaling = TextureScaling::Linear;

		std::unique_ptr<IGPUBuffers> gpuBuffers = nullptr;
		std::unique_ptr<IGPUTexture> gpuTexture = nullptr;

		std::unordered_map<IRenderDevice*, std::unique_ptr<IGPUBuffers>> extraBuffers_;
		std::unordered_map<IRenderDevice*, std::unique_ptr<IGPUTexture>> extraTextures_;

		bool hasTransparency = false;

		IRenderDevice* device_ = nullptr;

		glm::vec4 color{1.0f};

		std::string pendingTexturePath;
		TextureScaling pendingTextureScaling = TextureScaling::Linear;
		bool hasPendingTexture = false;

		ImageData pendingImageData;
		TextureScaling pendingImageScaling = TextureScaling::Linear;
		bool hasPendingImageData = false;

		std::vector<std::string> pendingTextureArrayPaths;
		std::vector<ImageData> pendingTextureArrayImages;
		TextureScaling pendingTextureArrayScaling = TextureScaling::Linear;
		bool hasPendingTextureArray = false;

		Mesh() {}

		Mesh(std::vector<VertexType> vertices, std::vector<unsigned int> indices) {
			this->vertices = std::move(vertices);
			this->indices = std::move(indices);
			this->indexCount = static_cast<unsigned int>(this->indices.size());
			modelMatrix = glm::mat4(1.0f);
		}

		Mesh(std::string objFilePath, std::string textureFilePath) {
			modelMatrix = glm::mat4(1.0f);

			if (!loadObj(objFilePath) || !loadTexture(textureFilePath)) {
				std::cerr << "Failed to load model or texture" << std::endl;
				return;
			}
		}

		Mesh& operator=(const Mesh& other) {
					if (this != &other) {
							indexCount = other.indexCount;
							vertices = other.vertices;
							indices = other.indices;
							modelMatrix = other.modelMatrix;
							physicsObject = other.physicsObject ? other.physicsObject->Clone() : nullptr;
							gpuBuffers = nullptr;
							gpuTexture = nullptr;
							device_ = other.device_;
							hasTransparency = other.hasTransparency;
							color = other.color;

							hasPendingTexture = other.hasPendingTexture;
							pendingTexturePath = other.pendingTexturePath;
							pendingTextureScaling = other.pendingTextureScaling;

							hasPendingImageData = other.hasPendingImageData;
							pendingImageData = other.pendingImageData;
							pendingImageScaling = other.pendingImageScaling;

							hasPendingTextureArray = other.hasPendingTextureArray;
							pendingTextureArrayPaths = other.pendingTextureArrayPaths;
							pendingTextureArrayImages = other.pendingTextureArrayImages;
							pendingTextureArrayScaling = other.pendingTextureArrayScaling;

							if (device_ && !vertices.empty() && !indices.empty()) init();
							if (device_ && hasPendingTexture) {
								gpuTexture = device_->CreateGPUTexture();
								if (gpuTexture) device_->UploadTexture(gpuTexture.get(), pendingTexturePath, pendingTextureScaling);
								hasPendingTexture = false;
							}
							if (device_ && hasPendingImageData) {
								gpuTexture = device_->CreateGPUTexture();
								if (gpuTexture) device_->UploadTexture(gpuTexture.get(), pendingImageData, pendingImageScaling);
								hasPendingImageData = false;
							}
							if (device_ && hasPendingTextureArray) {
								gpuTexture = device_->CreateGPUTexture();
								if (gpuTexture) UploadPendingTextureArray(device_, gpuTexture.get());
								hasPendingTextureArray = false;
								pendingTextureArrayImages.clear();
								pendingTextureArrayPaths.clear();
							}
					}
					return *this;
			}

		Mesh(Mesh&& other) noexcept
			: indexCount(other.indexCount),
			  vertices(std::move(other.vertices)),
			  indices(std::move(other.indices)),
			  modelMatrix(other.modelMatrix),
			  physicsObject(std::move(other.physicsObject)),
			  scaling(other.scaling),
			  gpuBuffers(std::move(other.gpuBuffers)),
			  gpuTexture(std::move(other.gpuTexture)),
			  hasTransparency(other.hasTransparency),
			  color(other.color),
			  device_(other.device_),
			  pendingTexturePath(std::move(other.pendingTexturePath)),
			  pendingTextureScaling(other.pendingTextureScaling),
			  hasPendingTexture(other.hasPendingTexture),
			  pendingImageData(std::move(other.pendingImageData)),
			  pendingImageScaling(other.pendingImageScaling),
			  hasPendingImageData(other.hasPendingImageData),
			  pendingTextureArrayPaths(std::move(other.pendingTextureArrayPaths)),
			  pendingTextureArrayImages(std::move(other.pendingTextureArrayImages)),
			  pendingTextureArrayScaling(other.pendingTextureArrayScaling),
			  hasPendingTextureArray(other.hasPendingTextureArray) {}

		Mesh& operator=(Mesh&& other) noexcept {
			if (this != &other) {
				indexCount = other.indexCount;
				vertices = std::move(other.vertices);
				indices = std::move(other.indices);
				modelMatrix = other.modelMatrix;
				physicsObject = std::move(other.physicsObject);
				scaling = other.scaling;
				gpuBuffers = std::move(other.gpuBuffers);
				gpuTexture = std::move(other.gpuTexture);
				hasTransparency = other.hasTransparency;
				color = other.color;
				device_ = other.device_;
				pendingTexturePath = std::move(other.pendingTexturePath);
				pendingTextureScaling = other.pendingTextureScaling;
				hasPendingTexture = other.hasPendingTexture;
				pendingImageData = std::move(other.pendingImageData);
				pendingImageScaling = other.pendingImageScaling;
				hasPendingImageData = other.hasPendingImageData;
				pendingTextureArrayPaths = std::move(other.pendingTextureArrayPaths);
				pendingTextureArrayImages = std::move(other.pendingTextureArrayImages);
				pendingTextureArrayScaling = other.pendingTextureArrayScaling;
				hasPendingTextureArray = other.hasPendingTextureArray;
			}
			return *this;
		}

		Mesh(const Mesh& other)
				: indexCount(other.indexCount),
					vertices(other.vertices),
					indices(other.indices),
					modelMatrix(other.modelMatrix),
					physicsObject(other.physicsObject ? other.physicsObject->Clone() : nullptr),
					device_(other.device_),
					hasTransparency(other.hasTransparency),
					color(other.color),
					hasPendingTexture(other.hasPendingTexture),
					pendingTexturePath(other.pendingTexturePath),
					pendingTextureScaling(other.pendingTextureScaling),
					hasPendingImageData(other.hasPendingImageData),
					pendingImageData(other.pendingImageData),
					pendingImageScaling(other.pendingImageScaling),
					hasPendingTextureArray(other.hasPendingTextureArray),
					pendingTextureArrayPaths(other.pendingTextureArrayPaths),
					pendingTextureArrayImages(other.pendingTextureArrayImages),
					pendingTextureArrayScaling(other.pendingTextureArrayScaling) {
			if (device_ && !vertices.empty() && !indices.empty()) init();
			if (device_ && hasPendingTexture) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) device_->UploadTexture(gpuTexture.get(), pendingTexturePath, pendingTextureScaling);
				hasPendingTexture = false;
			}
			if (device_ && hasPendingImageData) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) device_->UploadTexture(gpuTexture.get(), pendingImageData, pendingImageScaling);
				hasPendingImageData = false;
			}
			if (device_ && hasPendingTextureArray) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) UploadPendingTextureArray(device_, gpuTexture.get());
				hasPendingTextureArray = false;
				pendingTextureArrayImages.clear();
				pendingTextureArrayPaths.clear();
			}
		}

		void SetDevice(IRenderDevice* d) override {
			device_ = d;
			if (!device_) return;

			if (!gpuBuffers && !vertices.empty() && !indices.empty()) {
				init();
			}

			if (hasPendingTextureArray) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) {
					UploadPendingTextureArray(device_, gpuTexture.get());
				}
				hasPendingTextureArray = false;
				pendingTextureArrayImages.clear();
				pendingTextureArrayPaths.clear();
			}

			if (hasPendingImageData) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) {
					device_->UploadTexture(gpuTexture.get(), pendingImageData, pendingImageScaling);
				}
				hasPendingImageData = false;
			}

			if (hasPendingTexture) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) {
					device_->UploadTexture(gpuTexture.get(), pendingTexturePath, pendingTextureScaling);
				}
				hasPendingTexture = false;
			}
		}

		IRenderDevice* GetDevice() const { return device_; }

	void init() {
		if (device_) {
			gpuBuffers = device_->CreateGPUBuffers();
			if (gpuBuffers) {
				if constexpr (std::is_same_v<VertexType, VertexArray>)
					gpuBuffers->vertexFormat = VertexFormat::Array;
				else
					gpuBuffers->vertexFormat = VertexFormat::Standard;

				device_->UploadBuffers(gpuBuffers.get(),
					vertices.data(), sizeof(VertexType), vertices.size(),
					indices.data(), static_cast<uint32_t>(indices.size()),
					VertexType::getLayout());
			}
		} else {
			auto glBuffers = std::make_unique<OpenGLGPUBuffers>();
			glBuffers->upload(vertices, indices);
			if constexpr (std::is_same_v<VertexType, VertexArray>)
				glBuffers->vertexFormat = VertexFormat::Array;
			else
				glBuffers->vertexFormat = VertexFormat::Standard;
			gpuBuffers = std::move(glBuffers);
		}
	}

		bool loadObj(std::string objFilePath);

		bool loadTexture(const std::string& textureFilePath, TextureScaling newScaling = TextureScaling::Linear) override {
			if (device_) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) {
					device_->UploadTexture(gpuTexture.get(), textureFilePath, newScaling);
					return true;
				}
				return false;
			}
			pendingTexturePath = textureFilePath;
			pendingTextureScaling = newScaling;
			hasPendingTexture = true;
			return true;
		}

		bool loadTexture(const ImageData& image, TextureScaling newScaling = TextureScaling::Linear) override {
			if (device_) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) {
					device_->UploadTexture(gpuTexture.get(), image, newScaling);
					return true;
				}
				return false;
			}
			pendingImageData = image;
			pendingImageScaling = newScaling;
			hasPendingImageData = true;
			return true;
		}

		glm::vec4 GetColor() const override { return color; }
		void SetColor(const glm::vec4& c) override { color = c; }

		bool loadTextureArray(const std::vector<std::string>& textureFilePaths, TextureScaling newScaling = TextureScaling::Linear) override {
			if (textureFilePaths.empty()) return false;

			if (device_) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) {
					device_->UploadTextureArray(gpuTexture.get(), textureFilePaths, newScaling);
					return true;
				}
				return false;
			}

			pendingTextureArrayPaths = textureFilePaths;
			pendingTextureArrayImages.clear();
			pendingTextureArrayScaling = newScaling;
			hasPendingTextureArray = true;
			return true;
		}

		bool loadTextureArray(const std::vector<ImageData>& images, TextureScaling newScaling = TextureScaling::Linear) override {
			if (images.empty()) return false;

			if (device_) {
				gpuTexture = device_->CreateGPUTexture();
				if (gpuTexture) {
					device_->UploadTextureArray(gpuTexture.get(), images, newScaling);
					return true;
				}
				return false;
			}

			pendingTextureArrayImages = images;
			pendingTextureArrayPaths.clear();
			pendingTextureArrayScaling = newScaling;
			hasPendingTextureArray = true;
			return true;
		}

		void UploadPendingTextureArray(IRenderDevice* dev, IGPUTexture* tex) const {
			if (!dev || !tex) return;
			if (!pendingTextureArrayImages.empty())
				dev->UploadTextureArray(tex, pendingTextureArrayImages, pendingTextureArrayScaling);
			else
				dev->UploadTextureArray(tex, pendingTextureArrayPaths, pendingTextureArrayScaling);
		}

		void CopyToGPU() override {
			init();
		}

		void RemoveFromGPU() override {
			gpuBuffers.reset();
			gpuTexture.reset();
		}

		void FreeCpuData() override {
			vertices.clear();
			vertices.shrink_to_fit();
			indices.clear();
			indices.shrink_to_fit();
		}

		std::unique_ptr<IMesh> Clone() const override {
			auto copy = std::make_unique<Mesh<VertexType>>();
			copy->vertices = vertices;
			copy->indices = indices;
			copy->indexCount = indexCount;
			copy->modelMatrix = modelMatrix;
			copy->hasTransparency = hasTransparency;
			copy->color = color;
			copy->scaling = scaling;
			copy->device_ = device_;

			if (device_ && !vertices.empty() && !indices.empty()) {
				copy->init();
			}

			if (hasPendingTextureArray) {
				copy->pendingTextureArrayPaths = pendingTextureArrayPaths;
				copy->pendingTextureArrayImages = pendingTextureArrayImages;
				copy->pendingTextureArrayScaling = pendingTextureArrayScaling;
				copy->hasPendingTextureArray = true;
				if (device_) {
					copy->gpuTexture = device_->CreateGPUTexture();
					if (copy->gpuTexture) {
						UploadPendingTextureArray(device_, copy->gpuTexture.get());
						copy->hasPendingTextureArray = false;
					}
				}
			} else if (hasPendingImageData) {
				copy->pendingImageData = pendingImageData;
				copy->pendingImageScaling = pendingImageScaling;
				copy->hasPendingImageData = true;
				if (device_) {
					copy->gpuTexture = device_->CreateGPUTexture();
					if (copy->gpuTexture) {
						device_->UploadTexture(copy->gpuTexture.get(), pendingImageData, pendingImageScaling);
						copy->hasPendingImageData = false;
					}
				}
			} else if (hasPendingTexture) {
				copy->pendingTexturePath = pendingTexturePath;
				copy->pendingTextureScaling = pendingTextureScaling;
				copy->hasPendingTexture = true;
				if (device_) {
					copy->gpuTexture = device_->CreateGPUTexture();
					if (copy->gpuTexture) {
						device_->UploadTexture(copy->gpuTexture.get(), pendingTexturePath, pendingTextureScaling);
						copy->hasPendingTexture = false;
					}
				}
			}

			return copy;
		}

		// --- IMesh accessors ---

		IGPUBuffers* GetGPUBuffers() const override { return gpuBuffers.get(); }
		IGPUTexture* GetGPUTexture() const override { return gpuTexture.get(); }

		IGPUBuffers* GetGPUBuffersFor(IRenderDevice* dev) {
			if (dev == device_ || !dev) return gpuBuffers.get();
			auto& buf = extraBuffers_[dev];
			if (!buf && !vertices.empty() && !indices.empty()) {
				buf = dev->CreateGPUBuffers();
				if (buf) {
					if constexpr (std::is_same_v<VertexType, VertexArray>)
						buf->vertexFormat = VertexFormat::Array;
					else
						buf->vertexFormat = VertexFormat::Standard;
					dev->UploadBuffers(buf.get(),
						vertices.data(), sizeof(VertexType), vertices.size(),
						indices.data(), static_cast<uint32_t>(indices.size()),
						VertexType::getLayout());
				}
			}
			return buf ? buf.get() : gpuBuffers.get();
		}

		IGPUTexture* GetGPUTextureFor(IRenderDevice* dev) {
			if (dev == device_ || !dev) return gpuTexture.get();
			auto& tex = extraTextures_[dev];
			if (!tex) {
				tex = dev->CreateGPUTexture();
				if (tex) {
					if (hasPendingTextureArray) {
						UploadPendingTextureArray(dev, tex.get());
					} else if (hasPendingImageData) {
						dev->UploadTexture(tex.get(), pendingImageData, pendingImageScaling);
					} else if (hasPendingTexture) {
						dev->UploadTexture(tex.get(), pendingTexturePath, pendingTextureScaling);
					}
				}
			}
			return tex ? tex.get() : gpuTexture.get();
		}

		size_t GetVertexCount() const override { return vertices.size(); }
		size_t GetIndexCount() const override { return indices.size(); }
		const std::vector<unsigned int>& GetIndices() const override { return indices; }

		bool GetHasTransparency() const override { return hasTransparency; }
		void SetHasTransparency(bool v) override { hasTransparency = v; }

		void SetPhysicsObject(std::unique_ptr<PhysicsObject> obj) override {
			physicsObject = std::move(obj);
		}

		void GetPositions(std::vector<glm::vec3>& out) const override {
			out.resize(vertices.size());
			for (size_t i = 0; i < vertices.size(); ++i) {
				out[i] = VertexTraits<VertexType>::getPosition(vertices[i]);
			}
		}

		glm::mat4 getModelMatrix() { return modelMatrix; }

		const std::vector<VertexType>& GetVertices() const { return vertices; }

	};

}
