#pragma once
#include <string>

enum class SoundType { BGM, SE };

struct SoundComponentData {
	static constexpr int kPitchLimit = 12; // 上下 1 オクターブ
	// Resource/Sounds からの相対パス (UTF-8)
	std::string file;
	SoundType type = SoundType::SE;
	float volume = 1.0f;
	bool loop = false;
	bool playOnStart = false;
	int pitchSemitones = 0;
	// 再生が終了してから次の再生までの秒数。0 は連続ループ。
	float loopIntervalSeconds = 0.0f;
	// -1 は左のみ、0 は音源本来の定位、+1 は右のみ。
	float pan = 0.0f;
	bool UsesContinuousLoop() const { return loop && loopIntervalSeconds <= 0.0f; }
};
