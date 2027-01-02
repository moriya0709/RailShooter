#pragma once
#include <chrono>
#include <memory>
#include <optional>
#include "Component.h"
#include "SoundSettings.h"

class SoundPlayback;

class SoundComponent final : public Component {
public:
	explicit SoundComponent(const SoundComponentData& settings = {});
	void Start() override;
	void Update() override;
	void OnEnable() override;
	void OnDisable() override { Stop(); }
	void SetEnabled(bool enabled) override;

	void Configure(const SoundComponentData& settings);
	void SetPitch(int semitones);
	void SetPan(float pan);
	const SoundComponentData& GetSettings() const { return settings_; }
	bool Play();
	void Stop();
	bool IsPlaying() const;
	bool IsWaitingForLoop() const { return loopWaitStart_.has_value(); }
	bool HasPlaybackError() const { return playbackError_; }

private:
	SoundComponentData settings_;
	std::shared_ptr<SoundPlayback> playback_;
	std::optional<std::chrono::steady_clock::time_point> loopWaitStart_;
	bool playbackError_ = false;
};
