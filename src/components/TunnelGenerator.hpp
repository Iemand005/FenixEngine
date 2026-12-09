#pragma once

#include <memory>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace fe {

class Object;
class Scene;

// Procedurally generates a segmented, winding tunnel and keeps it wrapped
// around a moving center (typically the player or camera). The tunnel is built
// from cubic-bezier chunks that are re-cycled as the center moves, so it can
// run indefinitely without growing the scene.
//
// Usage:
//   tunnel.Spawn(*scene, playerPosition);
//   ...
//   tunnel.Update(playerPosition, dt);              // camera stays put
//   tunnel.Update(playerPosition, yawQuat, dt);     // optionally align to yaw
//
// The component only owns geometry. Games that use a custom tunnel shader can
// read GetSettings()/GetElapsedTime() and push the matching uniforms, exactly
// like the standalone Tunnel demo does.
class TunnelGenerator {
public:
	struct Settings {
		// Cross-section radius of the tube.
		float radius = 1.5f;

		// Tessellation of every chunk.
		int tunnelSegments = 64;
		int subdivisionsPerSegment = 48;

		// One chunk is a cubic-bezier segment. The generator bakes 3 new path
		// control points per segment, so shift should stay at 3.
		int pointsPerChunk = 4;
		int shift = 3;

		// Number of chunks that exist at once, and the hard upper bound used
		// by SetActiveSegments().
		int activeSegments = 4;
		int maxSegments = 32;

		// Rough world length of one bezier segment.
		float segmentLength = 12.0f;

		// Shape controls for the procedurally grown path.
		float turnStrength = 1.0f;
		float twistStrength = 1.0f;
		float swirlStrength = 1.0f;

		// World units per second the tunnel streams past the center even when
		// the center is standing still. 0 = only stream when the center moves.
		float flowSpeed = 0.0f;

		// How much movement of the center advances the tunnel. 0 = the tunnel
		// is pinned to the center, 1 = movement is fed 1:1 into the path.
		float followSpeed = 1.0f;

		// Render the inside of the tube (what you normally want).
		bool insideOut = true;

		glm::vec3 color{0.55f, 0.08f, 0.12f};
		bool visible = true;
	};

	TunnelGenerator();
	~TunnelGenerator();

	TunnelGenerator(const TunnelGenerator&) = delete;
	TunnelGenerator& operator=(const TunnelGenerator&) = delete;

	// Builds the initial path/chunks around `center`. Returns false if the
	// generator is already spawned or no scene was supplied.
	bool Spawn(Scene& scene, const glm::vec3& center = glm::vec3(0.0f));
	void Despawn();

	// Keeps the tunnel wrapped around `center`. The tunnel moves through the
	// world while the camera/player can stay exactly where it is.
	void Update(const glm::vec3& center, float dt);
	void Update(const glm::vec3& center, const glm::quat& orientation, float dt);

	bool IsSpawned() const { return !chunks_.empty(); }

	// Adds/removes chunks at the far end at runtime. The tunnel keeps its
	// shape and frame continuity when the count changes.
	void SetActiveSegments(int count);

	std::shared_ptr<Object> GetChunkObject(int index) const;
	int GetChunkCount() const { return static_cast<int>(chunks_.size()); }

	// Current anchor on the tunnel centerline, in the path's own space (before
	// the world transform is applied). Useful for placing props or lights.
	glm::vec3 GetCenterPosition() const;
	glm::vec3 GetCenterTangent() const;

	float GetPathProgress() const { return pathIndex_; }
	float GetElapsedTime() const { return elapsedTime_; }

	Settings& GetSettings() { return settings_; }
	const Settings& GetSettings() const { return settings_; }

private:
	struct FrameState {
		glm::vec3 up{0.0f, 1.0f, 0.0f};
		glm::vec3 right{1.0f, 0.0f, 0.0f};
		glm::vec3 previousEndForward{0.0f};
		bool hasPreviousEnd = false;
	};

	struct ChunkState {
		std::shared_ptr<Object> object;
		FrameState start;
		FrameState end;
	};

	FrameState BuildChunk(const std::shared_ptr<Object>& object, int pointIndex, const FrameState& start);
	std::shared_ptr<Object> MakeChunkObject(int index);
	void GrowPath(int count);
	void SlideChunks();
	void TrimPath();
	void ApplyTransform(const glm::vec3& center, const glm::quat& orientation);

	glm::vec3 SamplePosition(float index) const;
	glm::vec3 SampleTangent(float index) const;

	Scene* scene_ = nullptr;
	std::vector<glm::vec3> path_;
	std::vector<ChunkState> chunks_;

	int windowStart_ = 0;
	int pathOriginPoints_ = 0;
	float pathIndex_ = 0.5f;

	FrameState tailFrame_;

	glm::vec3 lastCenter_{0.0f};
	glm::quat lastOrientation_{1.0f, 0.0f, 0.0f, 0.0f};
	bool hasLastCenter_ = false;

	float elapsedTime_ = 0.0f;
	Settings settings_;
};

} // namespace fe
