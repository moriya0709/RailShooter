#include "SoundComponent.h"
#include "GameObject.h"
#include "SoundManager.h"

SoundComponent::SoundComponent(const SoundComponentData& settings) {
	Configure(settings);
}

void SoundComponent::Configure(const SoundComponentData& settings) {
	const bool changedClip = settings_.file != settings.file;
	const bool restart = !changedClip && IsPlaying() &&
		(settings_.type != settings.type || settings_.UsesContinuousLoop() != settings.UsesContinuousLoop());
	if (!settings.loop) loopWaitStart_.reset();
	if (changedClip) {
		Stop();
		playbackError_ = false;
	}
	settings_ = settings;
	settings_.volume = std::clamp(settings_.volume, 0.0f, 1.0f);
	settings_.loopIntervalSeconds = (std::max)(0.0f, settings_.loopIntervalSeconds);
	SetPitch(settings.pitchSemitones);
	SetPan(settings.pan);
	if (restart) Play();
	else if (playback_) playback_->SetVolume(settings_.volume);
}

void SoundComponent::SetPan(float pan) {
	settings_.pan = std::clamp(pan, -1.0f, 1.0f);
	if (playback_) playback_->SetPan(settings_.pan);
}

void SoundComponent::SetPitch(int semitones) {
	constexpr int limit = SoundComponentData::kPitchLimit;
	settings_.pitchSemitones = std::clamp(semitones, -limit, limit);
	if (playback_) playback_->SetPitch(settings_.pitchSemitones);
}

void SoundComponent::Start() {
	if (settings_.playOnStart && !IsPlaying() && !IsWaitingForLoop()) Play();
}

void SoundComponent::OnEnable() {
	if (started_) Start();
}

void SoundComponent::SetEnabled(bool enabled) {
	if (enabled == IsEnabled()) return;
	Component::SetEnabled(enabled);
	if (enabled) OnEnable();
	else OnDisable();
}

bool SoundComponent::Play() {
	if (!IsEnabled() || (owner_ && !owner_->IsActive()) || settings_.file.empty()) return false;
	Stop();
	playback_ = SoundManager::GetInstance()->PlayFile(settings_);
	playbackError_ = !playback_;
	return !playbackError_;
}

void SoundComponent::Stop() {
	playback_.reset();
	loopWaitStart_.reset();
}

bool SoundComponent::IsPlaying() const {
	return playback_ && playback_->IsPlaying();
}

void SoundComponent::Update() {
	// 実際の再生終了を基準にするため、途中で Pitch を変えても待ち時間は変わらない。
	using Clock = std::chrono::steady_clock;
	if (playback_ && !playback_->IsPlaying()) {
		playback_.reset();
		if (settings_.loop && settings_.loopIntervalSeconds > 0.0f) {
			loopWaitStart_ = Clock::now();
		}
	}
	if (loopWaitStart_ && Clock::now() - *loopWaitStart_ >= std::chrono::duration<float>(settings_.loopIntervalSeconds)) {
		Play();
	}
}
