#pragma once

#include <memory>
#include <string>
#include <vector>
#include <glm/glm.hpp>

#include "Object.hpp"
#include "Vertex.hpp"
#include "Mesh.hpp"

namespace fe {

	struct SkinData {
		// Cloned bones; boneNodes are non-owning references into the returned model.
		std::vector<std::shared_ptr<Object>> bones;
		// Non-owning references into the returned model hierarchy.
		std::vector<Object*> boneNodes;
		// Bone names (for debugging / lookup).
		std::vector<std::string> boneNames;
		std::string armatureName;
		std::string animationName;
		// Inverse-bind matrices: worldAtRest * inverseBind = rootInverse * boneWorld * inverseBind
		std::vector<glm::mat4> inverseBindMatrices;
		struct SkinnedMesh {
			// Non-owning; valid while the returned model is alive.
			Mesh<Vertex>* mesh = nullptr;
			std::vector<glm::vec3> restPositions;
			std::vector<glm::vec3> restNormals;
			std::vector<glm::uvec4> jointIndices;
			std::vector<glm::vec4> weights;
		};
		std::vector<SkinnedMesh> skinnedMeshes;
		// Animation channels for the "Grip" clip (translation/rotation sampled per grip value).
		// Each channel has: times[frames], translations/rotations/scales[frames], target Object*.
		struct AnimationChannel {
			// Non-owning; valid while the returned model is alive.
			Object* target = nullptr;
			int path = 0; // 0=translation, 1=rotation, 2=scale
			std::vector<float> times;
			std::vector<glm::vec3> translations;
			std::vector<glm::quat> rotations;
			std::vector<glm::vec3> scales;
			float duration = 0.0f;
		};
		std::vector<AnimationChannel> channels;
	};

	class ModelLoader {
	public:
		// Loads a glTF/GLB file. If outSkin is provided and the file has a skin,
		// the skeleton/joints/weights and animation channels will be populated.
		static std::shared_ptr<Object> LoadModel(const std::string& fileName, SkinData* outSkin = nullptr);
	};
}
