#include "TunnelGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "../Object.hpp"
#include "../Primitives.hpp"
#include "../Scene.hpp"

namespace fe {

namespace {
constexpr float kEpsilon = 1e-6f;

glm::vec3 SafeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
	const float length = glm::length(v);
	return length > kEpsilon ? v / length : fallback;
}
} // namespace

TunnelGenerator::TunnelGenerator() = default;

TunnelGenerator::~TunnelGenerator() {
	Despawn();
}

bool TunnelGenerator::Spawn(Scene& scene, const glm::vec3& center) {
	if (!chunks_.empty())
		return false;

	scene_ = &scene;
	settings_.activeSegments = std::clamp(settings_.activeSegments, 2, settings_.maxSegments);
	settings_.pointsPerChunk = 4;
	settings_.shift = std::max(settings_.shift, 1);

	path_ = {
		{0.0f, 0.0f, 0.0f},
		{3.0f, 1.0f, 5.0f},
		{8.0f, 3.0f, 12.0f},
		{10.0f, 5.0f, 22.0f}
	};
	windowStart_ = 0;
	pathOriginPoints_ = 0;
	pathIndex_ = 0.5f;
	elapsedTime_ = 0.0f;

	GrowPath(settings_.activeSegments * settings_.shift + settings_.pointsPerChunk);

	FrameState frame;
	for (int i = 0; i < settings_.activeSegments; ++i) {
		const int pointIndex = windowStart_ + i * settings_.shift;
		if (pointIndex + 3 >= static_cast<int>(path_.size()))
			GrowPath(settings_.shift);

		ChunkState chunk;
		chunk.object = MakeChunkObject(i);
		chunk.start = frame;
		chunk.end = BuildChunk(chunk.object, pointIndex, frame);
		frame = chunk.end;

		scene_->AddObject(chunk.object);
		chunks_.push_back(std::move(chunk));
	}
	tailFrame_ = frame;

	lastCenter_ = center;
	lastOrientation_ = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	hasLastCenter_ = true;

	ApplyTransform(center, lastOrientation_);
	return true;
}

void TunnelGenerator::Despawn() {
	if (scene_) {
		for (auto& chunk : chunks_) {
			if (chunk.object)
				scene_->RemoveObject(chunk.object);
		}
	}

	chunks_.clear();
	path_.clear();
	scene_ = nullptr;
	windowStart_ = 0;
	pathOriginPoints_ = 0;
	pathIndex_ = 0.5f;
	elapsedTime_ = 0.0f;
	hasLastCenter_ = false;
	lastCenter_ = glm::vec3(0.0f);
	lastOrientation_ = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	tailFrame_ = FrameState{};
}

void TunnelGenerator::Update(const glm::vec3& center, float dt) {
	Update(center, lastOrientation_, dt);
}

void TunnelGenerator::Update(const glm::vec3& center, const glm::quat& orientation, float dt) {
	if (chunks_.empty())
		return;

	if (dt < 0.0f)
		dt = 0.0f;
	elapsedTime_ += dt;

	const float segmentLength = std::max(settings_.segmentLength, 0.001f);
	float advance = settings_.flowSpeed * dt / segmentLength;

	if (hasLastCenter_ && settings_.followSpeed > 0.0f) {
		const float distance = glm::length(center - lastCenter_);
		advance += distance * settings_.followSpeed / segmentLength;
	}

	pathIndex_ += advance;

	// The path only grows forward, so never let the anchor fall behind the
	// oldest chunk that still exists.
	const float minIndex = static_cast<float>(windowStart_) / static_cast<float>(settings_.shift);
	if (pathIndex_ < minIndex)
		pathIndex_ = minIndex;

	while (pathIndex_ > static_cast<float>(windowStart_) / static_cast<float>(settings_.shift) + 1.0f)
		SlideChunks();

	TrimPath();
	ApplyTransform(center, orientation);

	lastCenter_ = center;
	lastOrientation_ = orientation;
	hasLastCenter_ = true;
}

void TunnelGenerator::SetActiveSegments(int count) {
	count = std::clamp(count, 2, settings_.maxSegments);
	if (count == static_cast<int>(chunks_.size())) {
		settings_.activeSegments = count;
		return;
	}

	if (chunks_.empty()) {
		settings_.activeSegments = count;
		return;
	}

	if (count > static_cast<int>(chunks_.size())) {
		while (static_cast<int>(chunks_.size()) < count) {
			const int pointIndex = windowStart_ + static_cast<int>(chunks_.size()) * settings_.shift;
			if (pointIndex + 3 >= static_cast<int>(path_.size()))
				GrowPath(pointIndex + settings_.pointsPerChunk - static_cast<int>(path_.size()));

			ChunkState chunk;
			chunk.object = MakeChunkObject(static_cast<int>(chunks_.size()));
			chunk.start = tailFrame_;
			chunk.end = BuildChunk(chunk.object, pointIndex, tailFrame_);
			tailFrame_ = chunk.end;

			scene_->AddObject(chunk.object);
			chunks_.push_back(std::move(chunk));
		}
	} else {
		for (int i = count; i < static_cast<int>(chunks_.size()); ++i) {
			if (chunks_[i].object)
				scene_->RemoveObject(chunks_[i].object);
		}
		chunks_.resize(count);
		tailFrame_ = chunks_.back().end;
	}

	settings_.activeSegments = count;
	ApplyTransform(lastCenter_, lastOrientation_);
}

std::shared_ptr<Object> TunnelGenerator::GetChunkObject(int index) const {
	if (index < 0 || index >= static_cast<int>(chunks_.size()))
		return nullptr;
	return chunks_[index].object;
}

glm::vec3 TunnelGenerator::GetCenterPosition() const {
	return SamplePosition(pathIndex_);
}

glm::vec3 TunnelGenerator::GetCenterTangent() const {
	return SampleTangent(pathIndex_);
}

std::shared_ptr<Object> TunnelGenerator::MakeChunkObject(int index) {
	auto object = std::make_shared<Object>();
	object->name = "TunnelChunk_" + std::to_string(index);
	object->isStatic = true;
	object->color = settings_.color;
	object->visible = settings_.visible;
	// Every chunk shares the same world position (the tunnel anchor) while its
	// geometry lives in path space, so the renderer's per-object frustum test
	// would reject chunks whose mesh is still on screen. Effectively disable
	// culling for tunnel chunks; the inbound walls always surround the camera.
	object->boundingRadius = 1.0e9f;
	return object;
}

TunnelGenerator::FrameState TunnelGenerator::BuildChunk(
	const std::shared_ptr<Object>& object,
	int pointIndex,
	const FrameState& start) {
	if (!object)
		return start;

	const int points = std::max(settings_.pointsPerChunk, 4);
	const int available = static_cast<int>(path_.size()) - pointIndex;
	if (available < points)
		return start;

	const std::vector<glm::vec3> pts(path_.begin() + pointIndex, path_.begin() + pointIndex + points);

	glm::vec3 endForward(0.0f);
	const glm::vec3* endForwardPtr = nullptr;
	{
		const glm::vec3 diff = pts[3] - pts[2];
		const float length = glm::length(diff);
		if (length > kEpsilon) {
			endForward = diff / length;
			endForwardPtr = &endForward;
		}
	}

	glm::vec3 inUp = start.up;
	glm::vec3 inRight = start.right;
	glm::vec3 outUp(0.0f, 1.0f, 0.0f);
	glm::vec3 outRight(1.0f, 0.0f, 0.0f);
	const glm::vec3* firstForward = start.hasPreviousEnd ? &start.previousEndForward : nullptr;

	const float vOffset = static_cast<float>(pathOriginPoints_ + pointIndex) / static_cast<float>(settings_.shift);

	object->meshes.clear();
	object->PushMesh(
		Primitives::GenerateBentTunnel(
			pts,
			settings_.radius,
			settings_.tunnelSegments,
			settings_.subdivisionsPerSegment,
			settings_.insideOut,
			&inUp,
			&inRight,
			&outUp,
			&outRight,
			firstForward,
			endForwardPtr,
			vOffset));

	object->color = settings_.color;
	object->visible = settings_.visible;
	object->modelMatrixDirty = true;

	FrameState end = start;
	end.up = outUp;
	end.right = outRight;
	if (endForwardPtr) {
		end.previousEndForward = endForward;
		end.hasPreviousEnd = true;
	}
	return end;
}

void TunnelGenerator::GrowPath(int count) {
	if (count <= 0)
		return;
	if (path_.size() < 4)
		return;

	const float t = elapsedTime_;
	const int shift = std::max(settings_.shift, 1);
	const float segmentLength = std::max(settings_.segmentLength, 0.001f);
	int freeSegment = (static_cast<int>(path_.size()) - 4) / shift;

	for (int i = 0; i < count; ++i) {
		const int n = static_cast<int>(path_.size());
		const float segment = static_cast<float>(freeSegment);
		const float amplitude = 0.05f + 0.95f * std::pow(std::abs(std::sin(segment * 1.5f + t * 0.1f)), 0.5f);

		if (n % shift == 1) {
			path_.push_back(2.0f * path_[n - 1] - path_[n - 2]);
		} else if (n % shift == 2) {
			glm::vec3 direction = path_[n - 1] - path_[n - 2];
			const float directionLength = glm::length(direction);
			const glm::vec3 step = directionLength > kEpsilon
				? direction * (segmentLength / directionLength)
				: glm::vec3(0.0f, 0.0f, segmentLength);

			const float swirlAngle = segment * 2.0f + t * 0.3f;
			const glm::vec3 wobble(
				(std::sin(t * 1.5f + segment * 4.0f) * 6.0f * settings_.turnStrength
					+ std::sin(swirlAngle) * 8.0f * settings_.swirlStrength) * amplitude,
				(std::cos(t * 1.0f + segment * 3.5f) * 4.0f * settings_.twistStrength) * amplitude,
				(std::sin(t * 0.8f + segment * 3.0f) * 4.0f
					+ std::cos(swirlAngle) * 8.0f * settings_.swirlStrength) * amplitude);
			path_.push_back(path_[n - 1] + step + wobble);
		} else {
			glm::vec3 direction = path_[n - 1] - path_[n - 2];
			const float directionLength = glm::length(direction);
			const glm::vec3 step = directionLength > kEpsilon
				? direction * (segmentLength / directionLength)
				: glm::vec3(0.0f, 0.0f, segmentLength);

			const float swirlAngle = segment * 2.0f + t * 0.3f;
			const glm::vec3 wobble(
				(std::sin(t * 1.2f + segment * 3.5f) * 7.0f * settings_.turnStrength
					+ std::sin(swirlAngle + 1.0f) * 9.0f * settings_.swirlStrength) * amplitude,
				(std::cos(t * 0.8f + segment * 3.0f) * 5.0f * settings_.twistStrength) * amplitude,
				(std::sin(t * 0.6f + segment * 2.5f) * 4.5f
					+ std::cos(swirlAngle + 1.0f) * 9.0f * settings_.swirlStrength) * amplitude);
			path_.push_back(path_[n - 1] + step + wobble);
			++freeSegment;
		}
	}
}

void TunnelGenerator::SlideChunks() {
	if (chunks_.empty())
		return;

	const int newPointIndex = windowStart_ + static_cast<int>(chunks_.size()) * settings_.shift;
	if (newPointIndex + settings_.pointsPerChunk > static_cast<int>(path_.size()))
		GrowPath(newPointIndex + settings_.pointsPerChunk - static_cast<int>(path_.size()));

	// Re-use the oldest chunk as the new far chunk, keeping the frame state
	// continuous so the path does not visibly kink at chunk borders.
	ChunkState& recycled = chunks_.front();
	recycled.start = tailFrame_;
	recycled.end = BuildChunk(recycled.object, newPointIndex, tailFrame_);
	tailFrame_ = recycled.end;

	std::rotate(chunks_.begin(), chunks_.begin() + 1, chunks_.end());
	windowStart_ += settings_.shift;
}

void TunnelGenerator::TrimPath() {
	const int trimThreshold = 8 * std::max(settings_.shift, 1);
	if (windowStart_ < trimThreshold)
		return;

	const int eraseCount = windowStart_;
	if (eraseCount <= 0 || eraseCount >= static_cast<int>(path_.size()))
		return;

	path_.erase(path_.begin(), path_.begin() + eraseCount);
	pathOriginPoints_ += eraseCount;
	windowStart_ = 0;
	pathIndex_ -= static_cast<float>(eraseCount) / static_cast<float>(settings_.shift);
}

void TunnelGenerator::ApplyTransform(const glm::vec3& center, const glm::quat& orientation) {
	const glm::vec3 anchor = SamplePosition(pathIndex_);
	const glm::vec3 offset = center - orientation * anchor;

	for (auto& chunk : chunks_) {
		if (!chunk.object)
			continue;
		chunk.object->SetOrientation(orientation);
		chunk.object->SetPosition(offset);
		chunk.object->color = settings_.color;
		chunk.object->visible = settings_.visible;
	}
}

glm::vec3 TunnelGenerator::SamplePosition(float index) const {
	if (path_.size() < 4)
		return glm::vec3(0.0f);

	int segment = static_cast<int>(index);
	float t = index - static_cast<float>(segment);
	if (segment < 0) {
		segment = 0;
		t = 0.0f;
	}

	int base = segment * std::max(settings_.shift, 1);
	if (base + 3 >= static_cast<int>(path_.size())) {
		base = static_cast<int>(path_.size()) - 4;
		t = 0.0f;
	}
	return Primitives::CubicBezier(path_[base], path_[base + 1], path_[base + 2], path_[base + 3], t);
}

glm::vec3 TunnelGenerator::SampleTangent(float index) const {
	if (path_.size() < 4)
		return glm::vec3(0.0f, 0.0f, 1.0f);

	int segment = static_cast<int>(index);
	float t = index - static_cast<float>(segment);
	if (segment < 0) {
		segment = 0;
		t = 0.0f;
	}

	int base = segment * std::max(settings_.shift, 1);
	if (base + 3 >= static_cast<int>(path_.size())) {
		base = static_cast<int>(path_.size()) - 4;
		t = 0.0f;
	}
	return Primitives::CubicBezierTangent(path_[base], path_[base + 1], path_[base + 2], path_[base + 3], t);
}

} // namespace fe
