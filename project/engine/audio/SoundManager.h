#pragma once
#include <windows.h>
#include <xaudio2.h>
#include <wrl.h>
#include <memory>
#include <unordered_map>
#include <vector>
#include "SoundSettings.h"

struct SoundData {
	WAVEFORMATEXTENSIBLE format{};
	std::vector<BYTE> pBuffer;
};

// 1 回の再生に対して 1 つのボイスを所有する。PCM はマネージャー側で共有する。
class SoundPlayback {
public:
	SoundPlayback() = default;
	~SoundPlayback() { Stop(); }
	SoundPlayback(const SoundPlayback&) = delete;
	SoundPlayback& operator=(const SoundPlayback&) = delete;

	void Stop();
	bool IsPlaying() const;
	void SetVolume(float volume);
	void SetPan(float pan);
	void SetPitch(int semitones);

private:
	friend class SoundManager;
	IXAudio2SourceVoice* voice_ = nullptr;
	IXAudio2Voice* destination_ = nullptr; // SoundManager が所有する BGM / SE 出力先
	float pan_ = 0.0f;
	std::vector<float> originalMatrix_;
	std::vector<float> panMatrix_;
};

class SoundManager {
public:
	void Initialize();
	void Finalize();
	static SoundManager* GetInstance();

	SoundData SoundLoadFile(const std::string& filename);
	std::shared_ptr<SoundPlayback> PlayFile(const SoundComponentData& settings);

	// 既存のシーン向け名前指定 API
	void Load(const std::string& name, const std::string& filename, SoundType type);
	void Play(const std::string& name, bool loop = false);
	void Stop(const std::string& name);

	void SetVolume(SoundType type, float volume);
	float GetVolume(SoundType type) const;
	void SetMasterVolume(float volume);

	SoundManager() = default;
	~SoundManager() { Finalize(); }
	SoundManager(const SoundManager&) = delete;
	SoundManager& operator=(const SoundManager&) = delete;

private:
	const SoundData* GetOrLoad(const std::string& filename);
	struct NamedSound {
		SoundComponentData settings;
		std::shared_ptr<SoundPlayback> playback;
	};
	std::unordered_map<std::string, NamedSound> sounds_;
	std::unordered_map<std::string, SoundData> clips_;
	std::vector<std::weak_ptr<SoundPlayback>> playbacks_;
	Microsoft::WRL::ComPtr<IXAudio2> xAudio2;
	IXAudio2MasteringVoice* masterVoice_ = nullptr;
	IXAudio2SubmixVoice* bgmSubmixVoice_ = nullptr;
	IXAudio2SubmixVoice* seSubmixVoice_ = nullptr;
	bool mediaStarted_ = false;

	float bgmVolume_ = 1.0f;
	float seVolume_ = 1.0f;
	static std::unique_ptr<SoundManager> instance;
};
